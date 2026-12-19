/* Adaptador exclusivo de HomeAll.c para el protocolo de T1 2.8.40.
 * checkAxis sustituye la rutina que antes residia en MySpindleDefs.h.
 * Mantiene la secuencia de original.zip y gestiona cancelacion, limites,
 * estados y vigilancia. No incluir en otros programas. */
#ifndef HQ_HOME_XYZ24
#define HQ_HOME_XYZ24
/* Traducir los estados tecnicos a una etapa que reconozca el operador. */
char *phaseTxt[]={
    /* ST_IDLE */ "Comprobacion inicial",
    /* ST_LIMIT */ "Busqueda del sensor",
    /* ST_BRAKE */ "Frenado en el sensor",
    /* ST_RELEASE */ "Liberacion del sensor",
    /* ST_SETTLE */ "Parada tras liberar",
    /* ST_INDEX */ "Busqueda del indice",
    /* ST_INDEX_STOP */ "Frenado en el indice",
    /* ST_END */ "Referencia terminada",
    /* HQ_PARK */ "Posicionamiento final",

};
char *PhaseName(int phase)
{
    if(phase>=0 && phase<=8) return phaseTxt[phase];
    return "Supervision general";
}

/* Un solo aviso por ejecucion. La causa es la detectada por software,
 * no un diagnostico electrico. No afirmar que se detuvo un eje averiado. */
char *homeErr[]={
    /* HOME_ABORT */ "Pausa solicitada. Repita la referencia completa.",
    /* HOME_ESTOP */ "Paro o bloqueo. Revise la consola antes del rearme.",
    /* HOME_DISABLED */ "Eje inactivo. Revise el driver.",
    /* HOME_TIMEOUT */ "Tiempo agotado. Revise movimiento y sensores.",
    /* HOME_TRAVEL */ "Recorrido agotado. Revise sensor y sentido.",
    /* HOME_LIMIT */ "Revise los finales de carrera.",
    /* HOME_CONFIG */ "Revise ajustes y limites en HomeAll.c.",
    /* HOME_SERVICE */ "INIT sin respuesta. Solicite revision.",
    /* HOME_BUSY */ "Equipo ocupado. Revise ejes y husillo.",
    /* HOME_STATE */ "Estado interno no valido. Avise a mantenimiento.",
    /* HOME_STOP_FAIL */ "Parada sin confirmar. No reinicie. Avise a mantenimiento.",
};
char *configTxt[]={
    /* 19 */ "Revise LimitSwitchOptions (0x123).",
    /* 20 */ "Revise LimitSwitchNegBit.",
    /* 21 */ "Revise LimitSwitchPosBit."
};
char *HomeReason(int result)
{
    int phase=HQ_PHASE;
    if(result==HOME_CONFIG && phase>=19 && phase<=21)
        return configTxt[phase-19];
    if(result<=-1 && result>=-11) return homeErr[-1-result];
    return homeErr[-1-HOME_STATE];
}

/* Una sola solicitud en curso. Los otros ejes siguen siendo atendidos
 * en cada vuelta. Ninguna espera por el cero suspende su vigilancia.
 * T4 observa ambos extremos de la operacion. T1 comprueba el canal
 * tambien dentro de su turno antes y despues de la llamada. */
int pendiente38,pre38[3],post38[3],ok38[3],ack38[3];
/* Datos de diagnostico de T4, nunca permisos de movimiento. */
int muestras39[3],transitorio39[3];
double marca39[3];
double pedido38,antes38[3],dest38[3],pos38[3],fin38[3];
void informe38(void)
{
    int j;
    for(j=0;j<3;j++) if(pre38[j])
    {
        printf("Z39 eje=%d Enable=%d/%d respuesta=%d valido=%d\n",
            j,pre38[j],post38[j],ack38[j],ok38[j]);
        printf("Z39 enZero=%d sinEnable=%d\n",muestras39[j],transitorio39[j]);
        printf("Z39 pos=%f/%f dest=%f/%f\n",antes38[j],pos38[j],dest38[j],fin38[j]);
    }
}

/* Direcciones y bits de la maquina. Comprobar el mapa antes de Jog. */
int negativo[3]={1024,1028,1029};
int positivo[3]={1027,1025,1026};
int axisStatus[3],saveLimits[3],saved[3];
int homeGeneration,lastTick,badAxis,parking;
double tickTime,begin,desde[3],origen[3];
/* Protecciones de recorrido de la entrega anterior. Cuentas de canal.
 * X/Y a 320 cuentas/mm, Z a 160. Indice a 50 cuentas/s como en el
 * original con factor 1. Los topes de seguridad no cambian al ajustar
 * la velocidad. Tres vueltas de 1600 cuentas requieren hasta 96 s a 50. */
double carrera[3]={420*320,160*320,320*160};
double salida[3]={30*320,30*320,25*160};

/* DY: observacion local de T4, sin nuevas palabras compartidas.
 * El maximo de Y es de las muestras vistas por T4, no de cada servo.
 * No esperar turnos adicionales ni imprimir durante la secuencia. */
int nivel40[3]; /* Ultima muestra compartida con DY en T4. */
int dyZero,dyBefore,dyAfter,dyLockB,dyLockA,dyPhase,dyEnable,dyLock,dyStop;
int dyMinus,dyPlus,dyIndex,dyOptions;
double dyPeak,dyLast,dyPos,dyDest;
void verY37(void)
{
    double e=fast_fabs(ch1->LastFollowingError);
    if(e>dyPeak) dyPeak=e;
}
/* Tomar la foto antes de detener() y de restaurar los limites.
 * T1 pudo haber inhibido ya todos los canales. La mascara de origen
 * procede de INIT y debe cotejarse con su mensaje de primer bloqueo. */
void falloY37(void)
{
    dyPhase=HQ_PHASE;
    dyEnable=ch1->Enable; dyLock=HQ_LOCK; dyStop=ReadBit(ESTOP);
    dyMinus=ReadBit(1028); dyPlus=ReadBit(1025); dyIndex=nivel40[Y];
    dyOptions=ch1->LimitSwitchOptions;
    dyLast=ch1->LastFollowingError;
    dyPos=ch1->Position; dyDest=ch1->Dest;
    verY37();
}
void imprimirY37(int original)
{
    printf("DY T4 rc_inicial=%d fases X=%d Y=%d Z=%d estacionando=%d marca188=%d\n",
        original,axisStatus[X],axisStatus[Y],axisStatus[Z],parking,dyPhase);
    printf("DY Y Enable=%d bloqueo=%d paro=%d Y-1028=%d Y+1025=%d I18=%d opciones=%x\n",
        dyEnable,dyLock,dyStop,dyMinus,dyPlus,dyIndex,dyOptions);
    printf("DY Y pos=%f dest=%f error=%f maxAbsT4=%f limite=%f\n",
        dyPos,dyDest,dyLast,dyPeak,ch1->MaxFollowingError);
    if(dyZero) printf("DY ZeroY Enable=%d/%d bloqueo=%d/%d\n",dyBefore,dyAfter,dyLockB,dyLockA);
    else printf("DY ZeroY no completado en este intento.\n");
}

/* Leer la respuesta sin ordenar movimiento. El destino debe ser
 * cero y la posicion quedar dentro de SMALL_ERR cuentas, umbral
 * conservador de reposo ya usado por INIT. Rechazar datos no finitos. */
int recibir38(void)
{
    int a=pendiente38,estado;
    if(a<0) return 0;
    badAxis=a;
    estado=Z38_PHASE;
    if(Time_sec()-pedido38>=HQ_WATCH) return HOME_SERVICE;
    if(muestras39[a] && Time_sec()-marca39[a]>=ZERO_VENTANA39) return HOME_SERVICE;
    if(estado==ZERO_ACTIVO39(a)) return 0;
    if(estado== -(Z38_X+a) && !muestras39[a]) return 0;
    ack38[a]=estado;
    post38[a]=chan[a].Enable;
    pos38[a]=chan[a].Position;
    fin38[a]=chan[a].Dest;
    if(a==Y){dyAfter=post38[a];dyLockA=HQ_LOCK;if(estado==Z38_X+a) dyZero=1;}
    if(estado!=Z38_X+a || axisStatus[a]!=ST_INDEX_STOP) return HOME_STATE;
    if(!post38[a] || CheckDone(a)!=1) return HOME_DISABLED;
    if(fin38[a]==0 && fast_fabs(pos38[a])<=SMALL_ERR &&
       fast_fabs(chan[a].LastFollowingError)<=chan[a].MaxFollowingError)
    {
        ok38[a]=1;
        axisStatus[a]=ST_END;
        pendiente38=-1;
        Z38_PHASE=0;
        return 0;
    }
    return HOME_STATE;
}

/* I40. Solo T4, sin registros persistentes ni E/S adicionales.
 * La captura es por software. Un pulso completo entre lecturas puede
 * perderse. Se retiene la primera subida observada durante la busqueda.
 * Una entrada alta antes del inicio debe bajar antes de ser aceptada. */
int pin40[3]={INDX_X,INDX_Y,INDX_Z};
int bajo40[3],captura40[3],n40[3];
double reloj40,ultima40[3],max40[3],dist40[3],tiempo40[3];

void muestrear40(void)
{
    int i;
    double t,dt;
    /* Leer entradas consecutivas antes de atender cualquier eje. */
    t=Time_sec();
    reloj40=t;
    nivel40[X]=ReadBit(INDX_X);
    nivel40[Y]=ReadBit(INDX_Y);
    nivel40[Z]=ReadBit(INDX_Z);
    for(i=X;i<=Z;i++) if(axisStatus[i]==ST_INDEX && !captura40[i])
    {
        dt=t-ultima40[i];
        if(dt>max40[i]) max40[i]=dt;
        ultima40[i]=t;
        n40[i]++;
        tiempo40[i]=t-desde[i];
        dist40[i]=fast_fabs(chan[i].Position-origen[i]);
        if(!nivel40[i]) bajo40[i]=1;
        else if(bajo40[i]) captura40[i]=1;
    }
}

/* La captura por si sola no valida HOME. La parada y el intercambio
 * Z39 con T1 siguen siendo obligatorios. Informar tras salir del ciclo. */
void informe40(void)
{
    int i;
    for(i=X;i<=Z;i++) if(n40[i])
    {
        printf("I40 eje=%d bit=%d muestras=%d bajo=%d captura=%d\n",
               i,pin40[i],n40[i],bajo40[i],captura40[i]);
        printf("I40 eje=%d max_us=%f segundos=%f cuentas=%f vueltas=%f\n",
               i,max40[i]*1000000.0,tiempo40[i],dist40[i],dist40[i]/1600.0);
    }
}

/* Inspeccion sin cesion ni movimiento. Las comprobaciones generales
 * y de limites conservan prioridad sobre cualquier captura. */
int vigilar40(int registrar)
{
    int i;
    badAxis=-1;
    if(ReadBit(ESTOP)||HQ_LOCK||ReadBit(56)) return HOME_ESTOP;
    if(ReadBit(FEEDHOLDBIT)||HQ_CANCEL!=homeGeneration) return HOME_ABORT;
    if(HQ_TICK!=lastTick) {lastTick=HQ_TICK;tickTime=Time_sec();}
    if(HQ_READY!=HQ_VERSION || Time_sec()-tickTime>=HQ_WATCH) return HOME_SERVICE;
    if(JOB_ACTIVE || HQ_AUX || ReadBit(BIT_SPINDLE_RUN) || HQ_HALT ||
       HQ_VFD_ERROR || persist.UserData[TOOL_STATE_VAR]!=T_IDLE) return HOME_BUSY;
    for(i=X;i<=Z;i++)
    {
        badAxis=i;
        /* Una solicitud pendiente por si sola no es una excepcion.
         * Solo aplazar la lectura de Enable/CheckDone del eje que T1
         * esta poniendo a cero, en la misma sesion y tras frenar.
         * Seguir comprobando los limites de los tres ejes en cada turno.
         * recibir38 verifica el plazo y exige una respuesta final valida. */
        if(i==pendiente38 && Z38_PHASE==ZERO_ACTIVO39(i))
        {
            if(axisStatus[i]!=ST_INDEX_STOP || Z38_EPOCH!=homeGeneration ||
               HQ_BUSY!=1 || HQ_RESULT!=HOME_RUNNING || ReadBit(SPINDLE_FAIL) ||
               !ReadBit(1051) || DrawbarReleaseRequested()) return HOME_STATE;
            /* Solo la lectura inicial del turno cuenta como muestra Z39. */
            if(registrar)
            {
                if(!muestras39[i]) marca39[i]=Time_sec();
                muestras39[i]++;
                if(!chan[i].Enable) transitorio39[i]++;
            }
        }
        else if(!chan[i].Enable || CheckDone(i)<0) return HOME_DISABLED;
        if(ReadBit(i==Z?negativo[i]:positivo[i])) return HOME_LIMIT;
        if(axisStatus[i]>=ST_INDEX && ReadBit(i==Z?positivo[i]:negativo[i])) return HOME_LIMIT;
    }
    badAxis=-1;
    return 0;
}

/* Un pulso de HOME por turno, incluso con los tres ejes activos.
 * No llamar desde checkAxis: asi no se salta ningun turno entre ejes. */
int revisar(void)
{
    int rc;
    WaitNextTimeSlice();
    muestrear40();
    HQ_HOME_TICK=HQ_NEXT(HQ_HOME_TICK);
    verY37();
    rc=vigilar40(1);
    if(rc) return rc;
    rc=recibir38();
    if(!rc) badAxis=-1;
    return rc;
}

void restoreLimits(int a)
{
    if(saved[a]) {chan[a].LimitSwitchOptions=saveLimits[a];saved[a]=0;}
}

void fase(int a,int estado)
{
    axisStatus[a]=estado;
    desde[a]=Time_sec();
    origen[a]=chan[a].Position;
}

/* Contacto, frenado, salida al doble de la velocidad del indice,
 * frenado, captura del indice y cero tras la parada.
 * Mantener el limite contrario activo. No deshabilitar y rehabilitar
 * el canal para cambiar opciones o hacer Zero bajo el supervisor. */
int checkAxis(int axis,float speed,float speedIndex,int dir,int limitBit,float offset)
{
    int rc=vigilar40(0),st=axisStatus[axis],done;
    double maximo,plazo;
    if(rc) return rc;
    if(st==ST_END || pendiente38==axis) return 0;
    badAxis=axis;
    if(offset!=0) return HOME_CONFIG;
    if(st==ST_IDLE)
    {
        saveLimits[axis]=chan[axis].LimitSwitchOptions;
        saved[axis]=1;
        chan[axis].LimitSwitchOptions=saveLimits[axis] & (dir<0?~1:~2);
        fase(axis,ST_LIMIT);
        if(!ReadBit(limitBit)) Jog(axis,speed*dir);
        return 0;
    }
    if(st<=ST_BRAKE) {maximo=carrera[axis];plazo=1.2*maximo/speed;}
    else if(st<=ST_SETTLE) {maximo=salida[axis];plazo=60.0;}
    else {maximo=4800;plazo=1.2*maximo/50.0;}
    if(Time_sec()-desde[axis]>=plazo) return HOME_TIMEOUT;
    if(fast_fabs(chan[axis].Position-origen[axis])>=maximo) return HOME_TRAVEL;
    done=CheckDone(axis);
    if(done<0) return HOME_DISABLED;
    switch(st)
    {
    case ST_LIMIT:
        if(ReadBit(limitBit)) {Jog(axis,0);axisStatus[axis]=ST_BRAKE;}
        break;
    case ST_BRAKE:
        if(done==1) {fase(axis,ST_RELEASE);Jog(axis,2*-dir*speedIndex);}
        break;
    case ST_RELEASE:
        if(!ReadBit(limitBit)) {Jog(axis,0);axisStatus[axis]=ST_SETTLE;}
        break;
    case ST_SETTLE:
        if(done==1)
        {
            if(ReadBit(limitBit)) return HOME_LIMIT;
            restoreLimits(axis);
            /* Tomar la referencia logica al armar el eje. No heredar
             * pulsos de la retirada ni de una ejecucion anterior. */
            bajo40[axis]=!nivel40[axis];
            captura40[axis]=0;
            ultima40[axis]=reloj40;
            fase(axis,ST_INDEX);
            Jog(axis,-dir*speedIndex);
        }
        break;
    case ST_INDEX:
        if(captura40[axis]) {Jog(axis,0);axisStatus[axis]=ST_INDEX_STOP;}
        break;
    case ST_INDEX_STOP:
        if(done==1)
        {
            if(ReadBit(ESTOP)||HQ_LOCK||!chan[axis].Enable) return HOME_ESTOP;
            if(pendiente38>=0) break;
            if(Z38_PHASE!=0 || Z38_EPOCH!=homeGeneration) return HOME_STATE;
            if(axis==Y) {dyBefore=ch1->Enable;dyLockB=HQ_LOCK;}
            pre38[axis]=chan[axis].Enable;
            antes38[axis]=chan[axis].Position;
            dest38[axis]=chan[axis].Dest;
            pendiente38=axis;
            pedido38=Time_sec();
            /* Publicar al final. T4 nunca llama a Zero ni a Enable. */
            Z38_PHASE= -(Z38_X+axis);
        }
        break;
    default: return HOME_STATE;
    }
    return 0;
}

/* Cancelacion operativa: frenar y comprobar antes de devolver el control.
 * Paro, perdida del supervisor o frenado fallido conservan la proteccion. */
int detener(int rc)
{
    double t=Time_sec();
    int i,moviendo;
    if(rc!=HOME_ESTOP && rc!=HOME_SERVICE)
    {
        for(i=X;i<=Z;i++) if(chan[i].Enable) Jog(i,0);
        do
        {
            if(ReadBit(ESTOP)||HQ_LOCK) {rc=HOME_ESTOP;break;}
            moviendo=0;
            for(i=X;i<=Z;i++) if(CheckDone(i)==0) moviendo=1;
            if(!moviendo)return rc;
            if(Time_sec()-t>=HQ_STOP_WAIT) {rc=HOME_STOP_FAIL;break;}
            HQ_HOME_TICK=HQ_NEXT(HQ_HOME_TICK);
            WaitNextTimeSlice();
        }while(moviendo);
    }
    for(i=X;i<=Z;i++)DisableAxis(i);
    return rc;
}

int secuencia(void);
int ejecutarXYZ(void)
{
    int i,rc=0,antes,iniciado=0,detalle=0,original;
    if(CurrentThread!=4) {printf("HOME requiere T4.\n");return HOME_BUSY;}
    if(HQ_NOTICE||HQ_BUSY||HQ_AUX||JOB_ACTIVE||HQ_LOCK||ReadBit(ESTOP)||
       HQ_READY!=HQ_VERSION||ReadBit(BIT_SPINDLE_RUN)||TestAndSet(&HQ_BUSY,1))return HOME_BUSY;
    if(HQ_AUX){HQ_BUSY=0;return HOME_BUSY;}
    HQ_REFERENCED=0;HQ_RESULT=HOME_RUNNING;HQ_PHASE=-1;persist.UserData[198]=0;
    pendiente38=-1;
    for(i=0;i<3;i++){pre38[i]=0;post38[i]=0;ok38[i]=0;ack38[i]=0;}
    for(i=0;i<3;i++){muestras39[i]=0;transitorio39[i]=0;}
    for(i=X;i<=Z;i++)
    {
        bajo40[i]=0;captura40[i]=0;n40[i]=0;
        max40[i]=0;dist40[i]=0;tiempo40[i]=0;ultima40[i]=0;
    }
    dyPeak=0;dyZero=0;
    parking=0;badAxis=-1;homeGeneration=HQ_CANCEL;
    begin=tickTime=Time_sec();lastTick=HQ_TICK;
    for(i=X;i<=Z;i++){axisStatus[i]=ST_IDLE;saved[i]=0;}
    for(i=0;i<2 && !rc;i++)
    {
        antes=lastTick;
        do {rc=revisar();} while(!rc && antes==lastTick);
    }
    for(i=X;i<=Z && !rc;i++)
    {
        badAxis=i;
        if(chan[i].LimitSwitchOptions!=0x123) detalle=19;
        else if(chan[i].LimitSwitchNegBit!=negativo[i]) detalle=20;
        else if(chan[i].LimitSwitchPosBit!=positivo[i]) detalle=21;
        if(detalle) rc=HOME_CONFIG;
        else if(CheckDone(i)!=1)rc=HOME_BUSY;
    }
    /* Saludo antes del primer Jog. Un T1 anterior no contesta. */
    if(!rc)
    {
        badAxis=-1;
        Z38_EPOCH=homeGeneration;
        pedido38=Time_sec();
        Z38_PHASE= -Z38_HELLO;
        do
        {
            rc=revisar();
            if(!rc && Time_sec()-pedido38>=HQ_WATCH) rc=HOME_SERVICE;
        } while(!rc && Z38_PHASE== -Z38_HELLO);
        if(!rc && Z38_PHASE!=Z38_HELLO) rc=HOME_STATE;
        if(!rc) Z38_PHASE=0;
    }
    if(!rc){iniciado=1;rc=secuencia();}
    original=rc;
    if(rc)
    {
        /* Retirar la peticion antes de la parada y conservar la marca. */
        int marca=Z38_PHASE;
        Z38_PHASE=0;
        falloY37();
        dyPhase=marca;
        if(pendiente38>=0)
        {
            i=pendiente38;
            ack38[i]=marca;post38[i]=chan[i].Enable;
            pos38[i]=chan[i].Position;fin38[i]=chan[i].Dest;
        }
    }
    if(rc && iniciado)rc=detener(rc);
    for(i=X;i<=Z;i++)restoreLimits(i);
    if(!rc)rc=revisar();
    if(rc && !original){original=rc;falloY37();}
    Z38_EPOCH=-1;
    HQ_RESULT=rc?rc:HOME_OK;
    HQ_AXIS=badAxis;
    HQ_PHASE=badAxis<0?-1:axisStatus[badAxis];
    if(parking)HQ_PHASE=HQ_PARK;
    if(detalle)HQ_PHASE=detalle;
    HQ_ELAPSED=(int)((Time_sec()-begin)*10.0+0.5);
    if(!rc && ok38[X] && ok38[Y] && ok38[Z] && !HQ_LOCK && !ReadBit(56) &&
       !ReadBit(ESTOP) && HQ_CANCEL==homeGeneration)HQ_REFERENCED=1;
    HQ_NOTICE=1;HQ_BUSY=0;
    printf("HOME 2.8.40 XYZ T1/T4 resultado=%d eje=%d fase=%d tiempo=%f\n",
           HQ_RESULT,badAxis,HQ_PHASE,Time_sec()-begin);
    informe40();
    informe38();
    if(original)
    {
        imprimirY37(original);
        printf("HOME %s. %s\n",PhaseName(HQ_PHASE),HomeReason(rc));
    }
    return rc;
}

#endif
