/* DiagnosticoKFLOP 2.8.40. Informe de SOLO LECTURA para T6 temporal.
 * Compilar en KMotion con el KMotionDef.h del equipo. Sin otros includes.
 * Capturar en reposo, con T6 libre. INIT espera antes de habilitar. La
 * presencia de T6 altera la mascara de hilos mientras dure el informe.
 * Nunca se manda una orden al PC o a la maquina. No usar como residente.
 * Los nombres interpretan el perfil 2.8.15 a 2.8.40.
 * Si se usa otro perfil, prevalece el volcado hexadecimal de las palabras.
 * No hay captura atomica entre hilos. Primero leer, despues imprimir. */
#include "KMotionDef.h"
#ifdef CABECERA_433
/* Solo para la prueba de enlace antigua. KMotion 5.3.5 ya lo declara. */
extern int ThreadActive;
#endif

#define PALABRA(n) (*(volatile int *)&persist.UserData[n])
#define FIRMA_LOG 28301034
#define VENTANA_S 0.60
/* Imagen local del hilo. No se reservan palabras en la tarjeta. */
static int u[200],entrada[32],salida[16],indice[3],habilitado[8];
static int neg[3],pos[3],opciones[3],motor7,perfil,activo,parando;
static int t0,t1,t2,pc0,err0,errVisto,paroVisto,vfdVisto,estable,logEstable;
static int origenEstable,pwmEstable,rpmEstable,lecturas,enableMask,modificado;
static double inicio,fin,x[8],d[8],error[8],posInicial;
#define EN(n) entrada[(n)-1024]
#define SA(n) salida[(n)-48]

/* Mostrar codigo y significado. Un numero de husillo y uno de bloqueo
 * INIT pertenecen a tablas diferentes. Ningun cero acredita seguridad. */
static char *alarma[]={
 "sin codigo pendiente","S fuera de rango","orden rechazada, revisar traza A2",
 "sin muestra nueva","inversion sin reposo","permiso perdido al arrancar",
 "RUN retirado durante espera","no alcanzo RPM en 20 s (perfil 2.8.17+)",
 "ver version","perdida del servicio RPM","HOME o aviso ocupado",
 "liberacion de herramienta","firma de lector incompatible","encoder o muestra",
 "cancelacion","falla VFD","base M109 invalida","canal 7 deshabilitado",
 "RPM inicial invalida","canal 7 deshabilitado en espera","RPM invalida en espera",
 "sin pulso INIT","RUN al cargar servicio","configuracion del canal 7","S fuera de rango"
};
static char *resultado[]={
 "sin resultado","cancelado","paro o bloqueo","canal deshabilitado","tiempo",
 "recorrido","limite inesperado","configuracion","INIT sin respuesta",
 "ocupado","estado inesperado","parada sin confirmar","prueba cancelada",
 "giro inhibido","marcha inestable","husillo sin parada confirmada","error PC"
};
static char *nombreAlarma(int a)
{
    if(a>=0 && a<=24) return alarma[a];
    return "codigo fuera de tabla";
}
static char *nombreHome(int a)
{
    if(a==2) return "completado en su momento";
    if(a==1) return "iniciado";
    if(a>=-16 && a<=0) return resultado[-a];
    return "ver version";
}

/* Evitar interpretar un NaN o un entero arbitrario como RPM.
 * Conservar siempre los bits originales en el bloque final. */
static void imprimirRPM(int n,char *nombre)
{
    union { int i; float f; } dato;
    dato.i=u[n];
    if((dato.i&0x7fffffff)>0x47c35000)
        printf("[%d] %s invalido o fuera de rango hex=%x\n",n,nombre,dato.i);
    else printf("[%d] %s=%f hex=%x\n",n,nombre,(double)dato.f,dato.i);
}

/* Muestras de inicio y fin. El pulso de T1 suele detenerse bajo bloqueo.
 * ErrVisto intenta retener avisos transitorios, sin garantizar verlos todos. */
static void capturar(void)
{
    int i,valor,marca,marcaPWM,marcaRPM,sec;
    inicio=Time_sec();
    t0=PALABRA(181); t1=PALABRA(192); t2=PALABRA(185);
    pc0=PALABRA(100); err0=errVisto=PALABRA(197);
    posInicial=chan[7].Position;
    paroVisto=ReadBit(1034); vfdVisto=ReadBit(1039);
    lecturas=0; enableMask=0; modificado=0;
    do
    {
        WaitNextTimeSlice();
        valor=PALABRA(197);
        if(valor) errVisto=valor;
        if(ReadBit(1034)) paroVisto=1;
        if(ReadBit(1039)) vfdVisto=1;
        if(pc0!=PALABRA(100)) modificado=1;
        fin=Time_sec();
        lecturas++;
    } while(fin>=inicio && fin-inicio<VENTANA_S && lecturas<20000);

    /* Comprobar los dos extremos de la copia. Un cambio durante la
     * lectura no se presenta al operador como un origen confirmado. */
    int fc=PALABRA(157),fd=PALABRA(158),fl=PALABRA(159),lock=PALABRA(184);
    marca=PALABRA(160); sec=PALABRA(161);
    marcaPWM=PALABRA(170); marcaRPM=PALABRA(192);
    for(i=0;i<200;i++) u[i]=PALABRA(i);
    if(u[197]) errVisto=u[197];
    origenEstable=fc==u[157] && fd==u[158] && fl==u[159] && lock==u[184] &&
        fc==PALABRA(157) && fd==PALABRA(158) && fl==PALABRA(159) &&
        lock==PALABRA(184) && marca==u[160] && marca==PALABRA(160);
    logEstable=marca==FIRMA_LOG && u[160]==marca && u[161]==sec &&
                PALABRA(160)==marca && PALABRA(161)==sec && !(sec&1);
    pwmEstable=marcaPWM!=0 && u[170]==marcaPWM && PALABRA(170)==marcaPWM;
    rpmEstable=marcaRPM==u[192] && PALABRA(192)==marcaRPM;
    perfil=ThreadActive&254;
    activo=JOB_ACTIVE?1:0;
    parando=CS0_StoppingState;
    for(i=0;i<32;i++) entrada[i]=ReadBit(1024+i);
    for(i=0;i<16;i++) salida[i]=ReadBit(48+i);
    for(i=0;i<3;i++)
    {
        indice[i]=ReadBit(16+i);
        neg[i]=chan[i].LimitSwitchNegBit;
        pos[i]=chan[i].LimitSwitchPosBit;
        opciones[i]=chan[i].LimitSwitchOptions;
    }
    for(i=0;i<8;i++)
    {
        habilitado[i]=chan[i].Enable;
        if(habilitado[i]) enableMask|=1<<i;
        x[i]=chan[i].Position;
        d[i]=chan[i].Dest;
        error[i]=chan[i].LastFollowingError;
    }
    motor7=chan[7].InputMode==ENCODER_MODE && chan[7].InputChan0==7 &&
           chan[7].OutputMode==NO_OUTPUT_MODE && chan[7].InputGain0==1.0;
    estable= u[100]==PALABRA(100) && u[180]==PALABRA(180) &&
        u[182]==PALABRA(182) && u[184]==PALABRA(184) && u[190]==PALABRA(190) &&
        u[194]==PALABRA(194) && u[197]==PALABRA(197) &&
        EN(1034)==ReadBit(1034) && EN(1039)==ReadBit(1039);
}

/* Diferenciar la entrada en bloqueo del veto posterior de rearme.
 * El valor de la mascara es el anterior a deshabilitar los canales. */
static void informeOrigen(void)
{
    int causa=u[157],detalle=u[158],linea=u[159];
    printf("ORIGEN [157]=%d [158]=%d [159]=%d\n",causa,detalle,linea);
    if(!origenEstable)
    {
        printf("Origen en transicion. No interpretar la captura.\n");
        return;
    }
    if(!u[184]) printf("Sin bloqueo actual.\n");
    if(u[160]!=FIRMA_LOG || causa<1 || causa>5 || linea<1)
    {
        printf("Sin origen historico verificable.\n");
        return;
    }
    printf("Historico INIT linea %d, puede ser de otra sesion. Ver [163] actual.\n",linea);
    if(causa==1) printf("Paro de emergencia observado en la entrada %d.\n",detalle);
    if(causa==2) printf("HOME sin pulso. Ultimo [185]=%d\n",detalle);
    if(causa==3) printf("Husillo %d / %s\n",detalle,nombreAlarma(detalle));
    if(causa==4)
    {
        printf("Canales sin Enable antes de bloquear. Mascara=%d\n",detalle);
        if(detalle&1) printf(" X (0)\n");
        if(detalle&2) printf(" Y (1)\n");
        if(detalle&4) printf(" Z (2)\n");
        if(detalle&8) printf(" A (3)\n");
        if(detalle&32) printf(" MPG (5)\n");
        if(detalle&128) printf(" Encoder de husillo (7)\n");
    }
    if(causa==5)
    {
        if(detalle==56) printf("Inhibicion de motores observada en 56.\n");
        else if(detalle==186) printf("Aviso de HOME heredado [186].\n");
        else if(detalle==100) printf("INIT con comando o error de PC [100].\n");
        else if(detalle==190) printf("INIT con buzon reservado [190].\n");
        else if(detalle==195) printf("INIT con HALT pendiente [195].\n");
        else if(detalle==182) printf("INIT con HOME ocupado [182].\n");
        else if(detalle==194) printf("INIT con macro reservada [194].\n");
        else if(detalle==8) printf("INIT con cambio de herramienta [8].\n");
        else printf("Validacion general. Revisar linea de INIT.\n");
    }
}

/* Resumen de causas concurrentes. La mascara de hilos no identifica
 * el archivo de cada programa. Los avisos [197] se consumen en INIT. */
static void resumen(void)
{
    int i;
    printf("=== INICIO DIAG KFLOP 2.8.40 T6 ===\n");
    printf("t=%f s ventana=%f s muestras=%d estable=%d\n",fin,fin-inicio,lecturas,estable);
    printf("Hilos mascara=%d (T6=informe) JOB=%d CS0_stop=%d\n",perfil,activo,parando);
    for(i=1;i<=7;i++) printf("T%d=%d ",i,(perfil>>i)&1);
    printf("\nACTUAL 1034=%d VFD1039=%d RUN62=%d [184]=%d [180]=%d\n",
           EN(1034),EN(1039),SA(62),u[184],u[180]);
    printf("En ventana paro=%d VFD=%d [197] inicio=%d visto=%d fin=%d\n",
           paroVisto,vfdVisto,err0,errVisto,u[197]);
    if(EN(1034)) printf("ACTIVO paro de emergencia (1034)\n");
    if(EN(1039)) printf("ACTIVA entrada de falla VFD (1039)\n");
    if(u[197]) printf("PENDIENTE husillo %d / %s\n",u[197],nombreAlarma(u[197]));
    else if(errVisto) printf("OBSERVADA transitoria %d / %s\n",errVisto,nombreAlarma(errVisto));
    else printf("[197] sin aviso observado. INIT puede haberlo consumido.\n");
    informeOrigen();
    printf("T1 arranque [154]=%d (1 logico, otros frio). T2 [151]=%d, peticion=%d, version=%d\n",u[154],u[151],u[150],u[153]);
    printf("Para confirmar la habilitacion o recargar INIT espere al fin de T6.\n");
    if(u[180]!=21804) printf("Sin permiso 21804 al tomar la muestra.\n");
    if(u[182] || u[194]) printf("Ocupacion [182]=%d [194]=%d. Ver T4, T5 y T6.\n",u[182],u[194]);
    if(u[182]==106) printf("P0 reservado en T6. Revise si se interrumpio M109.\n");
    if(u[194]==106) printf("M109 reservado T6. Este informe tambien usa T6. Revisar AUX194.\n");
    if(u[194]==105 && !(perfil&32)) printf("M109 reservado sin T5 activo. Revisar traza AUX194.\n");
    if(u[100]==15 && u[164]==5 && u[160]==FIRMA_LOG)
        printf("Pregunta pendiente. Espere el fin de T6 para responder SI.\n");
    if(u[194]==1) printf("[194] reserva heredada. No identifica al propietario.\n");
    if(u[194]==105) printf("[194] reserva anterior M109 en T5. Verificar ocupacion real.\n");
    if(u[194]==205) printf("[194] reserva de Halt en T5. Verificar ocupacion real.\n");
    if(u[194]==304 || u[194]==305) printf("[194] auxiliar T%d. Verificar ocupacion real.\n",u[194]-300);
    if(u[100]==1) printf("[100] PC_COMM_ESTOP pendiente.\n");
    if(u[100]==2) printf("[100] PC_COMM_HALT pendiente.\n");
    if(u[100]==15) printf("[100] PC_COMM_MSG pendiente.\n");
    if(u[190]==1) printf("[190]=1 reserva de T1. Revisar persistencia y [100].\n");
    if(u[190]==3) printf("[190]=3 dialogo de prueba. Verificar T6 y [100].\n");
    if(u[190]==2) printf("[190] reserva de macro. El 2 no identifica al hilo.\n");
    if(u[100]<0) printf("Error PC [100]=%d. No es confirmacion de HALT.\n",u[100]);
    if(u[100]>0 || u[190] || u[195]) printf("PC pendiente o reservado. Revisar [100,190,195].\n");
    printf("56=%d inhibicion de motores %s. No confirma potencia.\n",SA(56),SA(56)?"ACTIVA":"inactiva");
    if(logEstable && u[163]==16) printf("Rearme vetado con 56=1.\n");
    if(logEstable && u[163]==2) printf("Veto 2. Revisar reservas. [182] HOME, [186] aviso, [194] reserva.\n");
    printf("Paro local MPG 1051=%d %s\n",EN(1051)?1:0,EN(1051)?"LIBERADO":"PRESIONADO o circuito abierto");
    if(logEstable && u[163]==10) printf("Rearme rechazado por paro MPG activo al validar (1051=0).\n");
    if(SA(54)) printf("Orden de liberacion de herramienta (54)\n");
    if(u[8]) printf("Cambio de herramienta en estado %d\n",u[8]);
    if(!(perfil&2)) printf("No aparece T1 activo.\n");
    if(!(perfil&4)) printf("No aparece T2 activo.\n");
    if(!(perfil&8)) printf("No aparece T3 activo.\n");
    if(t1==u[192]) printf("Sin avance observado de [192] durante la ventana.\n");
    if(!estable || modificado) printf("Hubo cambios durante la captura. Datos no atomicos.\n");
    printf("PC [100] inicio=%d fin=%d cambio=%d [190]=%d [195]=%d\n",
            pc0,u[100],modificado,u[190],u[195]);
    printf("HOME [182]=%d [183]=%d (%s)\n",u[182],u[183],nombreHome(u[183]));
    if(u[182]==1 && u[183]==1)
        printf("HOME activo. [187] sesion=%d [188] enlace Zero=%d. Espere a que T4 termine.\n",u[187],u[188]);
    else printf("[186]aviso=%d [187]eje=%d [188]fase=%d [189]decimas=%d [196]ref=%d\n",
            u[186],u[187],u[188],u[189],u[196]);
    if(!u[196]) printf("Sin referencia XYZ valida. Sera necesario realizar HOME.\n");
    printf("Pulsos INIT[181] %d/%d HOME[185] %d/%d\n",t0,u[181],t2,u[185]);
    printf("T3[192] %d/%d [191]sesion=%d [193]ATC=%d\n",t1,u[192],u[191],u[193]);
    printf("Herramientas [6]=%d [7]=%d [8]=%d [9]=%d caja[198]=%d\n",
            u[6],u[7],u[8],u[9],u[198]);
    if(u[183]==2 && !u[196]) printf("El exito anterior de HOME ya no acredita referencia.\n");
    /* Puede haber mas de una pregunta por ciclo si se respondio
     * durante T6. No deducir el numero de preguntas de [165]. */
    if(logEstable && ((u[167]&~255) || (u[168]&~255) ||
       (u[167]&~u[168]) || u[165]<0 || u[169]<0))
    {
        printf("HISTORIAL INVALIDO [165..169]. No interpretar alarmas retenidas.\n");
        logEstable=0;
    }
    if(logEstable && u[163]>0 && u[163]<=18)
    {
        char *v[]={"","paro 1034","nueva reserva","cambio de herramienta","ciclo o pausa",
          "herramienta o pulsador","banda o soluble","VFD o RUN","trabajo o parada activa",
          "PC, aviso o HALT","paro MPG","requiere T1/T2/T3 solos y configuracion completa",
          "reposo o muestras de T3","salidas activas","pregunta vencida",
          "grupo sin validar","inhibicion 56","No o respuesta no valida","mapa de limites XYZ incompleto"};
        printf("INIT motivo %d: %s\n",u[163],v[u[163]]);
    }
    if(logEstable && u[163]>=100 && u[163]<=124)
    {
        char *r[]={"-","paro","HOME o aviso","herramienta","ciclo o pausa",
         "tirante","auxiliares","VFD o RUN","trabajo activo","PC o HALT",
         "paro MPG activo (1051=0)","-","-","-","-","-","reposo previo menor a 100 ms",
         "discontinuidad de tiempo","reserva cambiada o PC ocupada","sin bloqueo previo",
         "reserva no recuperable en este ciclo","1034 volvio a 1 sin confirmar 100 ms libres en ese ciclo",
         "hilos distintos de T1 T2 T3","cambio de sesion o actividad",
         "pulsacion menor a 100 ms","estado de caja","paro operativo retenido","firma T3"};
        printf("Estado [163]=%d / %s\n",u[163],r[u[163]-100]);
    }
    if(logEstable)
    {
        printf("INIT fase 0 cerrado, 1 espera, 2 paro, 3 validando, 4 confirmar. sec=%d\n",u[161]);
        printf("rearme=%d veto=%d dialogo=%d pulsaciones=%d\n",u[162],u[163],u[164],u[165]);
        printf("Ultimo husillo observado=%d / %s\n",u[166],nombreAlarma(u[166]));
        printf("avisos retenidos hex=%x historial hex=%x preguntas preparadas=%d\n",
               u[167],u[168],u[169]);
        if(u[167]&1) printf("RETENIDO paro 1034\n");
        if(u[167]&2) printf("RETENIDO VFD o husillo\n");
        if(u[167]&4) printf("RETENIDO buzon, PC o HALT\n");
        if(u[167]&8) printf("RETENIDO HOME, aviso o reserva\n");
        if(u[167]&16) printf("RETENIDO MPG o mando\n");
        if(u[167]&32) printf("RETENIDO trabajo o maniobra\n");
        if(u[167]&64) printf("RETENIDO hilos o lector\n");
        if(u[167]&128) printf("RETENIDO secuencia o perfil incompatible\n");
    }
    else printf("Sin historial de INIT verificable. [183] es resultado, no permiso.\n");
}

/* Bits crudos. El valor de una salida es el mando, no una medida
 * electrica. Del 56 solo se muestra el estado, sin accionarlo. */
static void equipo(void)
{
    int i;
    printf("CANALES EnableMask=%x 0=X 1=Y 2=Z 3=A 4=ATC 5=MPG 7=RPM\n",enableMask);
    for(i=0;i<8;i++)
    {
        printf("ch%d E=%d pos=%f dest=%f\n",i,habilitado[i],x[i],d[i]);
        if(i<3) printf(" err=%f Lneg=%d Lpos=%d opciones=%x\n",error[i],neg[i],pos[i],opciones[i]);
        else printf(" err=%f\n",error[i]);
        WaitNextTimeSlice();
    }
    printf("Limites X-1024=%d X+1027=%d Y-1028=%d Y+1025=%d Z-1029=%d Z+1026=%d\n",
           EN(1024),EN(1027),EN(1028),EN(1025),EN(1029),EN(1026));
    printf("Indices X16=%d Y18=%d Z17=%d\n",indice[0],indice[2],indice[1]);
    printf("Mandos soluble=%d luz=%d herramienta=%d banda=%d ciclo=%d pausa=%d\n",
           EN(1032),EN(1033),EN(1035),EN(1036),EN(1037),EN(1038));
    printf("Salidas banda48=%d soluble49=%d aceite50=%d valv53=%d 54=%d 56=%d\n",
           SA(48),SA(49),SA(50),SA(53),SA(54),SA(56));
    printf("Luz57=%d 58=%d PWM59=%d 60=%d RUN62=%d DIR63=%d\n",
           SA(57),SA(58),SA(59),SA(60),SA(62),SA(63));
    for(i=0;i<32;i+=4)
        printf("IN %d..%d %d %d %d %d\n",1024+i,1027+i,
               entrada[i],entrada[i+1],entrada[i+2],entrada[i+3]);
    for(i=0;i<16;i+=4)
        printf("OUT %d..%d %d %d %d %d\n",48+i,51+i,
               salida[i],salida[i+1],salida[i+2],salida[i+3]);
    printf("HUSILLO modo[98]=%d cfg7=%d delta7=%f tickEstable=%d\n",
           u[98],motor7,x[7]-posInicial,rpmEstable);
    imprimirRPM(97,"S guardada");
    imprimirRPM(99,"base M109");
    imprimirRPM(113,"VAR S");
    imprimirRPM(199,"RPM publicadas");
    if(!pwmEstable || u[170]<1640000000 || u[170]>1640999999)
        printf("PWM sin captura estable con firma reconocida.\n");
    else
    {
        printf("ULTIMO PWM guardado. Puede ser previo. No es medicion de voltaje.\n");
        printf("tick=%d Sx10=%d RPMx10=%d basex10=%d\n",u[170],u[171],u[172],u[173]);
        printf("mV nom=%d ref=%d estimado=%d\n",u[174],u[175],u[176]);
        printf("carga por mil=%d (-1 pendiente) flags=%x ventana_ms=%d\n",u[177],u[178],u[179]);
    }
}

/* Todas las palabras en hexadecimal sin signo, cinco por linea. Asi se
 * conservan enteros negativos, floats y palabras no interpretadas. */
int main(void)
{
    int i;
    if(CurrentThread!=6)
    {
        printf("DIAG requiere T6 temporal libre. Sin captura.\n");
        return 1;
    }
    capturar();
    resumen();
    WaitNextTimeSlice();
    equipo();
    printf("USERDATA HEX [0..199] 5 palabras por linea\n");
    for(i=0;i<200;i+=5)
    {
        printf("U[%d..%d] %x %x %x %x %x\n",i,i+4,(unsigned)u[i],(unsigned)u[i+1],
               (unsigned)u[i+2],(unsigned)u[i+3],(unsigned)u[i+4]);
        WaitNextTimeSlice();
    }
    printf("=== FIN DIAG KFLOP 2.8.40 ===\n");
    return 0;
}
