/* InitAll v2.8.40-T1.1 | Hilo residente. Iniciar antes de HomeAll.
 * T1.1 pide confirmacion de ejes solo si hubo alarma previa de husillo.
 * El paro fisico debe actuar independientemente de este software.
 * La inicializacion original establece ceros locales, no certifica HOME.
 * No reiniciar con ejes en movimiento ni mientras se ejecuta HomeAll.
 */
#include "KMotionDef.h"
#include "MySpindleDefs.h"
/* T1 solo observa el enlace. El calculo de marcha se ejecuta en M109,
 * fuera del HOME XYZ. No enlazar en T1 el algoritmo de identificacion. */
#define GEAR_LINK persist.UserData[198]

/* Control de soluble compatible con HomeAll y MySpindleDefs de 2.5.
 * 0 = el CNC controla directamente la salida 49 durante un trabajo.
 * 1 = el CNC publica su demanda en 1100 y este hilo controla la bomba.
 * Usar 1 solo despues de adaptar TODOS los emisores M8/M9 y comprobar
 * que el bit virtual esta libre. El modo 0 no lee ni escribe ese bit. */
#define SOLUBLE_SEPARADO 0
#define SOLUBLE_PEDIDO_CNC 1100

int EncoderOK30(void) { return ENCODER7_CONFIG_OK; }
void StartMotors(void);
int Debounce(int n, int *cnt, int *last, int *lastsolid);
void DoDither(CHAN *ch, float p, float low, float integral, double *since, double now);

/* Cada entrada mantiene su propio historial para producir un solo flanco. */
int flast=0,flastsolid=-1,fcount=0;
int clast=0,clastsolid=-1,ccount=0;
int hlast=1,hlastsolid=1,hcount=0;
/* Descartar el flanco y exigir soltar 1035 de forma estable antes
 * de otra pulsacion. El nivel alto mantenido no es una orden. */
void ResetBoton26(void)
{
    hlast=hlastsolid=1;
    hcount=0;
}
int Pulso26(void)
{
    return Debounce(ReadBit(TOOL_CHANGE_BTN),&hcount,&hlast,&hlastsolid);
}
/* Estado privado del aceite. El arranque no solicita aceite.
 * oilAuto registra si el ciclo anterior exigia lubricacion automatica.
 * oilRestore conserva el nivel previo solo para un HOME sin trabajo. */
int oilAuto=0, oilRestore=0;
/* El 56 se observa como inhibicion activa en alto. Nunca se escribe.
 * La ausencia de inhibicion no acredita potencia en los drivers. */
#define INH56 ReadBit(56)
int manualCoolant=0, pendingHalt=0, pcCommand=0, warned=0;
double pcStart=0;
int pcEmergency=0, driveNotice=0, homeDialog=0;
int rpmPrevious=0, rpmWatching=0;
/* Lista positiva de errores operativos. No degradar una perdida de
 * supervision en marcha, la liberacion de herramienta, un fallo de
 * variador o una alarma desconocida. 4 rechaza invertir sin reposo.
 * La rama operativa nunca rehabilita canales por su cuenta. */
int Operativa24(int n)
{
    /* Bits 1,2,4,5,6,7,10,14,16,24. Los demas exigen proteccion. */
    if(n<1 || n>24) return 0;
    return (0x010144f6 & (1<<n))!=0;
}

/* T1 solamente. Esperar HALT y aviso sin deshabilitar canales ni
 * volver a poner RUN. Un ESTOP o fallo real sigue teniendo prioridad. */
int paroOperativo=0;
/* 4 pregunta solicitada, 5 publicada, 6 cerrada, 7 SI consumido.
 * El consentimiento solo vale en el mismo barrido que recibe el acuse. */
int aviso20,modal20,permiso20,firstEnable34;
#ifndef MB_YESNO
#define MB_YESNO 4
#endif
#ifndef IDYES
#define IDYES 6
#endif
/* Filtro del pulsador local, sin efecto sobre los M directos del PC.
 * Exigir muestras nuevas y ausencia de cambios de posicion durante 0.5 s.
 * Un encoder inmovil o averiado no certifica parada mecanica. */
int quietPulse=0, quietReady=0, quietTracking=0;
double quietSince=0, quietPosition=0, quietSample=0;
int SinReposo30(void)
{
    return !RPM_TAGGED(HQ_RPM_TICK) || ReadBit(BIT_SPINDLE_RUN) || ReadBit(SPINDLE_FAIL) ||
       !chan[SPINDLE_AXIS].Enable || RPM_FUERA_REPOSO;
}
void TrackDrawbarStop(double stamp)
{
    double pos=chan[SPINDLE_AXIS].Position;
    if(SinReposo30() ||
       pos!=quietPosition || stamp-quietSample>HQ_RPM_S)
    {
        quietTracking=quietReady=0;
        quietPosition=pos;
    }
    if(quietPulse==HQ_RPM_TICK) return;
    quietPulse=HQ_RPM_TICK;
    quietSample=stamp;
    if(SinReposo30()) return;
    if(!quietTracking) { quietSince=stamp; quietTracking=1; }
    quietReady=(stamp-quietSince>=DRAWBAR_QUIET_S);
}
double rpmTime=0;

/* 2.8.40. Solo T1 escribe el origen del bloqueo. [157] se publica
 * al final. [159] es la linea de la llamada que detecto el problema.
 * Se conserva como historial aun despues de un nuevo arranque.
 * Estos datos nunca autorizan movimientos ni modifican el rearme. */
#define ORIGEN27(n) (*(volatile int *)&persist.UserData[n])
#define firstCause ORIGEN27(157)
#define firstDetail ORIGEN27(158)
#define firstLine ORIGEN27(159)
void SinOrigen27(void)
{
    firstCause=0;
    firstDetail=0;
    firstLine=0;
}

/* El detalle textual se imprime en T4 tras detener. T1 conserva
 * la propiedad del buzon y comprueba el bloqueo antes del aviso. */
void PrepareNotice(void)
{
    char *msg=(char *)gather_buffer+4*HQ_MSG_WORD;
    int r=HQ_RESULT,icon=MB_ICONEXCLAMATION,t=HQ_ELAPSED;
    if(r==HOME_OK && !HQ_LOCK && !ReadBit(ESTOP))
    {
        icon=MB_ICONASTERISK;
        sprintf(msg,"REFERENCIA COMPLETADA\nXYZ en posicion final. Sin giro.\nRevise base M109. Tiempo %d.%d s.",t/10,t%10);
    }
    else
    {
        if(r==HOME_OK) r=HOME_ESTOP;
        sprintf(msg,"REFERENCIA NO VALIDA\nCodigo %d. Eje %d (0 X, 1 Y, 2 Z, -1 general).\nFase %d. Tiempo %d.%d s.\nRevise la consola antes del rearme.",r,HQ_AXIS,HQ_PHASE,t/10,t%10);
    }
    persist.UserData[101]=HQ_MSG_WORD;
    persist.UserData[102]=MB_OK|icon;
    HQ_NOTICE=2;
}

/* Mensajes del husillo por codigo. */
char *alarm217[25]={
    /*  0 */ 0,
    /*  1 */ "S fuera de rango.",
    /*  2 */ "Orden rechazada. Ver A2 en consola.",
    /*  3 */ "Sin RPM nuevas en 0.5 s. Revise T3 [192].",
    /*  4 */ "Inversion denegada. Revise reposo.",
    /*  5 */ "Sin permiso antes de RUN.",
    /*  6 */ "RUN retirado en espera.",
    /*  7 */ "Velocidad sin confirmar en 10 s.\nRUN retirado. HALT solicitado. Verifique parada y revise VFD y encoder.",
    /*  8 */ 0,
    /*  9 */ "Sin lector RPM [192].",
    /* 10 */ "HOME o aviso [182,186].",
    /* 11 */ "Liberacion 54. Verifique parada y sujecion antes del rearme.",
    /* 12 */ "Verifique versiones de INIT, T3 y macros.",
    /* 13 */ "Revise canal 7, RPM y macros.",
    /* 14 */ "Revise INIT, pausa y paro.",
    /* 15 */ "Falla VFD 1039.",
    /* 16 */ "Base M109 invalida [99].",
    /* 17 */ "Canal 7 inactivo al inicio.",
    /* 18 */ "RPM inicial invalida [199].",
    /* 19 */ "Canal 7 inactivo en espera.",
    /* 20 */ "RPM invalida en marcha [199].",
    /* 21 */ "Sin pulso INIT [180,181].",
    /* 22 */ "RUN al iniciar. Orden retirada.",
    /* 23 */ "Revise encoder 7 sin salida.",
    /* 24 */ "S fuera de rango. Revise marcha y base M109."
};

/* Canal de comandos al PC. No pisar un comando pendiente ni encolar
 * arranques tardios. HALT se conserva hasta encontrar el buzon libre. */
void Datos20(void);
void PublishPC(int request, double now)
{
    int value=persist.UserData[PC_COMM_PERSIST];
    if(request==PC_COMM_HALT) pendingHalt=1;
    if(value>0)
    {
        if(pcCommand && pcCommand!=PC_COMM_MSG && !warned && now-pcStart>HQ_PC_WAIT)
        {
            warned=1;
            printf("PC sin respuesta cmd=%d\n",pcCommand);
        }
        return;
    }
    /* 2.8.16: un error no confirma HALT. No ocultarlo con un aviso
     * pendiente ni reiterar el comando fallido. Una nueva solicitud
     * de parada conserva prioridad. Solo la PC confirma con [100]=0. */
    if(value<0)
    {
        if(warned!=2) printf("PC error=%d cmd=%d\n",value,pcCommand);
        warned=2;
        return; /* Nunca pisar errores de la PC. */
    }
    /* Un dialogo puede permanecer abierto. Su respuesta libera la ranura.
     * No cancelar a la fuerza un comando del PC. HALT tiene prioridad sobre
     * avisos pendientes. El paro local actua antes de consultar este buzon. */
    if(modal20)
    {
        /* Una respuesta pertenece solo a su pregunta. Cualquier otra
         * respuesta, error o nuevo paro conserva la inhibicion. */
        if(modal20==5 && aviso20==5)
        {
            permiso20=value==0 && persist.UserData[103]==IDYES &&
                persist.UserData[101]==HQ_MSG_WORD &&
                persist.UserData[102]==(MB_YESNO|MB_ICONEXCLAMATION|0x100) &&
                now-pcStart<30.0 && !ReadBit(ESTOP);
            aviso20=6;
        }
        modal20=0;
    }
    if(pcCommand==PC_COMM_MSG && homeDialog && value==0) HQ_NOTICE=0;
    homeDialog=0;
    pcCommand=0;
    /* Conservar la peticion de ESTOP del husillo incluso si el buzon
     * esta ocupado. No sustituye la accion fisica independiente. */
    if(pcEmergency) { request=PC_COMM_ESTOP; pcEmergency=0; }
    else if(pendingHalt) request=PC_COMM_HALT;
    else if(driveNotice && !request && !HQ_BUSY)
    {
        char *text=(char *)gather_buffer+4*HQ_MSG_WORD;
        char *alarmText=0;
        if(driveNotice>0 && driveNotice<25) alarmText=alarm217[driveNotice];
        if(alarmText) sprintf(text,"ALARMA %d. %s",driveNotice,alarmText);
        else sprintf(text,"ALARMA DEL HUSILLO %d\nRevise variador, encoder y consigna antes de rearmar.",driveNotice);
        persist.UserData[PC_COMM_PERSIST+1]=HQ_MSG_WORD;
        persist.UserData[PC_COMM_PERSIST+2]=MB_OK | MB_ICONEXCLAMATION;
        driveNotice=0;
        request=PC_COMM_MSG;
    }
    else if(!request && (!HQ_LOCK || !firstEnable34) && !HQ_BUSY && HQ_NOTICE==1)
    {
        homeDialog=1;
        PrepareNotice();
        request=PC_COMM_MSG;
    }
    else if(!request && HQ_LOCK && aviso20==4 && !(HQ_NOTICE | HQ_BUSY) &&
            !ReadBit(ESTOP) && !JOB_ACTIVE && !(HQ_HALT | HQ_VFD_ERROR | value))
    {
        char *msg=(char *)gather_buffer+4*HQ_MSG_WORD;
        sprintf(msg,"HABILITAR EJES?\nConfirme zona despejada y condiciones seguras.\nSI habilita motores. NO mantiene bloqueo.\nEs necesario volver a realizar HOME.");
        persist.UserData[102]=MB_YESNO|MB_ICONEXCLAMATION|0x100;
        persist.UserData[101]=HQ_MSG_WORD;
        persist.UserData[103]=0;
        modal20=++aviso20;
        Datos20(); /* [164]=5 al publicar la pregunta. */
        request=PC_COMM_MSG;
    }
    if(!request) return;
    pendingHalt=0;
    pcCommand=request;
    pcStart=now;
    warned=0;
    persist.UserData[PC_COMM_PERSIST]=request;
}

/* El supervisor nunca espera un cerrojo de otro hilo. Conservar HALT
 * aunque otro emisor este consultando al PC. El paro local es inmediato. */
/* El informe T6 ya muestra las reservas de [190]. */
void ServicePC(int request, double now)
{
    /* No ocupar [190] en cada barrido. Conservar [195] mientras
     * otra accion ocupe la ranura. Solo consumirlo al poder publicar. */
    if(request==PC_COMM_HALT) pendingHalt=1;
    if(!(request | HQ_HALT | pendingHalt | pcEmergency | driveNotice | pcCommand |
       (aviso20==4 || (HQ_NOTICE==1 && (!HQ_LOCK || !firstEnable34))))) return;
    if(TestAndSet(&HQ_MAIL,1)) return;
    if(HQ_HALT && !persist.UserData[100] && !pcEmergency)
    { pendingHalt=1; HQ_HALT=0; }
    PublishPC(request,now);
    HQ_MAIL=0;
}

/* La lampara de trabajo usa el mando 1033 y las salidas 57 y 58
 * del proyecto original. Es independiente de la habilitacion de ejes.
 * No confundir con LED_RUNNING. No forzar energia si el paro fisico
 * corta la alimentacion de la iluminacion o del modulo Konnect. */
void ServiceLamp(void)
{
    if(ReadBit(LAMP_ON)) { SetBit(BIT_LAMPARA); SetBit(BIT_LAMPARA+1); }
    else { ClearBit(BIT_LAMPARA); ClearBit(BIT_LAMPARA+1); }
}

/* Solo los auxiliares que deben quedar sin orden al bloquear.
 * Se invoca tambien al entrar a INIT, antes de esperar por Konnect. */
void PumpsOff(void)
{
    ClearBit(BIT_SOLUBLE_ON);
    ClearBit(BIT_ACEITE_ON);
    ClearBit(BIT_VALVULA_SOLUBLE_ON);
#if SOLUBLE_SEPARADO
    ClearBit(SOLUBLE_PEDIDO_CNC);
#endif
    manualCoolant=0;
    oilAuto=0;
    oilRestore=0;
}

/* Mismo orden en las tres rutas de parada, sin esperas ni mensajes. */
void RunOff37(void)
{
    ClearBit(BIT_SPINDLE_RUN);
    ClearBit(BIT_SPINDLE_FWD);
}

/* Bloqueo local prioritario. No liberar la herramienta ni cambiar la
 * polaridad de salidas desconocidas. El canal 7 es solo de lectura. */
void LockReason(int cause,int detail,int linea)
{
    int k,first=!HQ_LOCK;
    CHAN *q;
    double pos30[3],dest30[3],err30[3];
    /* Muestreo antes de la inhibicion. El codigo nunca excluye un
     * canal por estar en Zero. Guardar solo durante el primer bloqueo. */
    int phaseAtLock=HQ_PHASE;
    /* Solo al detectar perdida de Enable. Copiar antes de DisableAxis.
     * No imprimir ni esperar hasta tener las salidas inhibidas. */
    if(first && cause==4) for(k=0;k<3;k++)
    {
        q=&chan[k];
        pos30[k]=q->Position;
        dest30[k]=q->Dest;
        err30[k]=q->LastFollowingError;
    }
    HQ_READY=0;
    if(!HQ_LOCK) { pendingHalt=1; HQ_CANCEL=HQ_NEXT(HQ_CANCEL); }
    HQ_REFERENCED=0;
    HQ_FLOAT(SPEEDVAR)=0;
    persist.UserData[STATEVAR]=0;
    HQ_LOCK=1;
    for(k=0;k<=5;k++) DisableAxis(k);
    RunOff37();
    ClearBit(BIT_CONVEYOR_ON);
    PumpsOff();
    ClearBit(LED_RUNNING);
    ClearBit(44); /* Indicacion de MPG bloqueado. */
    ServiceLamp();
    /* Imprimir despues de inhibir salidas. No repetir en cada barrido. */
    if(first)
    {
        ResetBoton26();
        quietTracking=quietReady=0;
        firstDetail=detail;
        firstLine=linea;
        firstCause=cause;
        printf("INIT bloqueo inicial causa=%d detalle=%d linea=%d HOME=%d [185]=%d faseZero=%d\n",
            cause,detail,linea,HQ_BUSY,HQ_HOME_TICK,phaseAtLock);
        if(cause==4) for(k=0;k<3;k++)
            printf("PRE eje=%d pos=%f dest=%f err=%f\n",k,pos30[k],dest30[k],err30[k]);
    }
}


/* El bit 1032 sigue el selector del panel. El bit 49 acciona la bomba.
 * Nunca usar el estado del trabajo como orden de encendido. El bloqueo
 * local tiene prioridad y el cambio de herramienta conserva su control.
 * La valvula 53 no interviene en el mando manual de la bomba. */
void ServiceCoolant(int state)
{
    int manual=ReadBit(RUN_SOLUBLE);
    if(HQ_LOCK || ReadBit(ESTOP)) { LockReason(1,1034,__LINE__); return; }
#if SOLUBLE_SEPARADO
    /* Las peticiones independientes permiten distinguir un M8 que llega
     * mientras el selector ya mantiene encendida la salida. Un M9 retira
     * solo la peticion CNC. Durante el cambio se inhiben ambas peticiones. */
    if(state!=T_IDLE)
    {
        ClearBit(BIT_SOLUBLE_ON);
        return;
    }
    if(manual || ReadBit(SOLUBLE_PEDIDO_CNC))
        SetBit(BIT_SOLUBLE_ON);
    else
        ClearBit(BIT_SOLUBLE_ON);
#else
    /* Salida compartida: si ya estaba a 1, no podemos detectar otro SetBit
     * sobre ella. Durante el trabajo no escribir 49 desde el selector.
     * Si fue manual antes del ciclo, diferir su apagado hasta el final.
     * Si el CNC ya la apago, descartar la propiedad manual anterior. */
    if(!ReadBit(BIT_SOLUBLE_ON)) manualCoolant=0;
    if(JOB_ACTIVE || state!=T_IDLE) return;
    if(manual && !ReadBit(BIT_SOLUBLE_ON))
    {
        SetBit(BIT_SOLUBLE_ON);
        manualCoolant=1;
    }
    else if(!manual && manualCoolant)
    {
        if(JOB_ACTIVE) return;
        ClearBit(BIT_SOLUBLE_ON);
        manualCoolant=0;
    }
#endif
}

/* Bit 50 segun Tool Setup. M100/M113 ponen 1 y M101/M114 ponen 0.
 * Un SetBit queda enclavado hasta recibir ClearBit: no es un pulso.
 * En reposo no reescribir la salida para respetar las ordenes directas.
 * Durante un trabajo o HOME prevalece la lubricacion automatica.
 * No deducir el estado de la bomba fisica del LED o del bit de salida. */
void ServiceOil(int job, int home)
{
    if(HQ_LOCK || ReadBit(ESTOP))
    {
        LockReason(1,1034,__LINE__);
        return;
    }
    if(job || home)
    {
        /* Un trabajo termina con aceite apagado. HOME aislado devuelve
         * el estado anterior, incluso si coincidio con el arranque. */
        if(!oilAuto) oilRestore=ReadBit(BIT_ACEITE_ON);
        if(job) oilRestore=0;
        oilAuto=1;
        if(!ReadBit(BIT_ACEITE_ON)) SetBit(BIT_ACEITE_ON);
    }
    else if(oilAuto)
    {
        if(oilRestore) SetBit(BIT_ACEITE_ON);
        else ClearBit(BIT_ACEITE_ON);
        oilAuto=0;
        oilRestore=0;
    }
}

/* Indicacion de ciclo y mandos manuales. */
void Panel(double now)
{
    static double blink=0;
    int state=persist.UserData[TOOL_STATE_VAR];
    int edge=Pulso26();
    int job=JOB_ACTIVE;
    ServiceOil(job,HQ_BUSY);
    if(HQ_LOCK) return;
    if(job)
    {
        if(now-blink>=1.2) blink=now;
        if(!CS0_StoppingState || now-blink<0.8) SetBit(LED_RUNNING);
        else ClearBit(LED_RUNNING);
    }
    else ClearBit(LED_RUNNING);
    ServiceLamp();
    if(HQ_BUSY) return;
    if(ReadBit(RUN_CONVEYOR)) SetBit(BIT_CONVEYOR_ON);
    else ClearBit(BIT_CONVEYOR_ON);
    ServiceCoolant(state);
    if(HQ_LOCK) return;
    /* Conservar el protocolo del cambiador. RUN apagado no prueba rpm cero. */
    if(edge==1 && !HQ_AUX && !ReadBit(BIT_SPINDLE_RUN) &&
       (state==T_WAIT_ON || (!JOB_ACTIVE && state==T_IDLE)))
    {
        if(ReadBit(DRAWBAR_BIT_ON)) ClearBit(DRAWBAR_BIT_ON);
        else if(quietReady && !paroOperativo && !HQ_BUSY && !HQ_HALT) SetBit(DRAWBAR_BIT_ON);
        else printf("Liberacion inhibida. Revisar reposo y servicio RPM.\n");
    }
}

/* No aceptar una velocidad antigua como evidencia de servicio vivo.
 * Al perder el muestreo durante RUN quitar la orden de giro localmente. */
void CheckRPMService(double now)
{
    int release=DrawbarReleaseRequested();
    TrackDrawbarStop(now);
    if(!ReadBit(BIT_SPINDLE_RUN)) { rpmWatching=0; return; }
    if(!rpmWatching || HQ_RPM_TICK!=rpmPrevious)
    {
        rpmPrevious=HQ_RPM_TICK;
        rpmTime=now;
        rpmWatching=1;
    }
    if(release || !chan[7].Enable || !EncoderOK30() || !RPM_TAGGED(HQ_RPM_TICK) || ReadBit(SPINDLE_FAIL) || now-rpmTime>HQ_RPM_S)
    {
        RunOff37();
        StopCoordinatedMotion();
        HQ_VFD_ERROR=release ? DRAWBAR_ALARM : (ReadBit(SPINDLE_FAIL) ? RPM_DRIVE : 9);
        rpmWatching=0;
    }
}

/* El paro por PC puede retirar Enable sin cambiar el contacto de campo.
 * La mascara contiene solo los canales esperados 0,1,2,3,5 y 7.
 * No inferir el estado fisico de un accionamiento por esta mascara. */
int MissingChannels(void)
{
    int k,mask=0;
    for(k=0;k<8;k++)
    {
        if(k==AXIS_ATC || k==6) continue;
        if(!chan[k].Enable) mask=mask|(1<<k);
    }
    return mask;
}

/* 2.8.16: el mismo requisito de comunicacion para el arranque y el rearme.
 * [100] positivo = orden pendiente, negativo = error, cero = libre.
 * No borrar resultados, reservas ni solicitudes para habilitar ejes. */
int PCBlocksEnable(void)
{
    return (pendingHalt | pcEmergency | driveNotice | pcCommand | HQ_HALT |
            HQ_MAIL | persist.UserData[PC_COMM_PERSIST])!=0;
}

/* Diagnostico de rearme. Se evalua sin escribir mandos de movimiento.
 * Una peticion prematura se descarta: al desaparecer la causa no se
 * debe habilitar nada por una solicitud anterior. */
int OtherRearmBlock(void)
{
    if(persist.UserData[TOOL_STATE_VAR]!=T_IDLE) return 3;
    if(ReadBit(FEEDHOLDBIT) || ReadBit(CYCLESTARTBIT)) return 4;
    if(ReadBit(TOOL_CHANGE_BTN) || DrawbarReleaseRequested()) return 5;
    if(ReadBit(RUN_CONVEYOR) || ReadBit(RUN_SOLUBLE)) return 6;
    if(ReadBit(SPINDLE_FAIL) || ReadBit(BIT_SPINDLE_RUN) || HQ_VFD_ERROR) return 7;
    if(JOB_ACTIVE) return 8;
    if(INH56) return 16;
    if(!ReadBit(1051)) return 10; /* Paro local MPG activo en bajo. 1 = libre. */
    if(PCBlocksEnable()) return 9;
    return 0;
}

/* Perfil cerrado de la maquina: T1 INIT, T2 MPG, T3 RPM. Solo las
 * macros temporales usan PCRequest y el valor 2. Si se modifica el
 * perfil, no utilizar esta recuperacion hasta revisar los propietarios.
 * No se deduce la identidad de un programa a partir de su numero. */
#ifdef HQ_SIMULADOR_PC
int simThreads289=0;
#define MASK289 simThreads289
#define TID289 1
#else
#ifdef CABECERA_433
extern int ThreadActive;
#endif
#define MASK289 ThreadActive
#define TID289 CurrentThread
#endif
/* Exclusivo del bloqueo logico, tras inhibir los canales. No pasar
 * por Panel: esa rutina tambien puede liberar herramienta. El permiso
 * requiere reposo observado por T3 y ausencia de maniobras en curso.
 * No guardar pulsaciones si falta alguna condicion. El mando 54 en
 * cero retira la orden de soltar. No mide la fuerza del resorte. */
void SujetarEnBloqueo26(void)
{
    if(!DrawbarReleaseRequested() || !quietReady || !EncoderOK30() ||
       JOB_ACTIVE || (HQ_BUSY | HQ_AUX | HQ_HALT | HQ_VFD_ERROR) ||
       persist.UserData[TOOL_STATE_VAR]!=T_IDLE || (MASK289&254)!=14 ||
       ReadBit(ESTOP) || ReadBit(BIT_SPINDLE_RUN) || ReadBit(SPINDLE_FAIL))
    {
        ResetBoton26();
        return;
    }
    if(Pulso26()==1 && HQ_LOCK && !ReadBit(ESTOP) && ReadBit(TOOL_CHANGE_BTN))
    {
        ClearBit(DRAWBAR_BIT_ON);
        ResetBoton26();
        printf("54=0. Sujecion solicitada. Ejes inhibidos.\n");
    }
}

/* Sesion 34. 0 cancelada, 1 espera, 2 paro, 3 estabilidad,
 * 4 confirmacion manual. Nunca iniciar un movimiento desde una reserva. */
int paso20,causa20,alto20,ultimo20,cuenta20,validos20;
int sesion20,reten20,hist20;
double bajo20=-1,sube20,libre20=-1,antes20,marca20;
#define D20(n) (*(volatile int *)&persist.UserData[n])

/* Registro de diagnostico. Una secuencia impar indica copia incompleta. */
void Datos20(void)
{
    int n;
    hist20|=reten20;
    if(D20(160)==28301034 && D20(162)==paso20 && D20(163)==causa20 &&
       D20(164)==aviso20 && D20(165)==cuenta20 && D20(166)==ultimo20 &&
       D20(167)==reten20 && D20(168)==hist20 && D20(169)==validos20) return;
    n=D20(161)&0x3ffffffe;
    D20(161)=n+1;
    D20(162)=paso20; D20(163)=causa20; D20(164)=aviso20;
    D20(165)=cuenta20; D20(166)=ultimo20;
    D20(167)=reten20; D20(168)=hist20; D20(169)=validos20;
    D20(161)=n+2;
    D20(160)=28301034;
}

/* Una misma barrera sirve al inicio y tras una emergencia. La reserva
 * 1 del buzon pertenece a T1, 2 a macros y 3 al dialogo de P0.
 * No se deduce abandono de una sola lectura de ThreadActive. */
int configured34,edge34;
int snapBusy,snapMail,snapAux,snapNotice,snapLink,snapHome,snapAtc;

void Snapshot34(void)
{
    snapBusy=HQ_BUSY; snapMail=HQ_MAIL; snapAux=HQ_AUX;
    snapNotice=HQ_NOTICE; snapLink=GEAR_LINK;
    snapHome=HQ_HOME_TICK; snapAtc=HQ_ATC_TICK;
    sesion20=HQ_CANCEL;
}

int Changed34(void)
{
    return snapBusy!=HQ_BUSY || snapMail!=HQ_MAIL || snapAux!=HQ_AUX ||
        snapNotice!=HQ_NOTICE || snapLink!=GEAR_LINK ||
        snapHome!=HQ_HOME_TICK || snapAtc!=HQ_ATC_TICK || sesion20!=HQ_CANCEL;
}

/* Solo estados documentados. Un codigo ajeno requiere diagnostico.
 * El valor 106 en [182] identifica la prueba, en [194] la base manual. */
int Known34(void)
{
    int a=HQ_AUX,b=HQ_BUSY,m=HQ_MAIL,n=HQ_NOTICE;
    return (!a || a==1 || M109_RESERVED(a) || a==205 || a==304 || a==305)
        && (!b || b==1 || b==M109_T6) && m>=0 && m<=3 && n>=0 && n<=2
        && GEAR_LINK>=-5;
}

/* Repetir antes de comprometer la limpieza y antes de cada Enable.
 * La ranura del dialogo propio se reconoce aun si la PC acaba de
 * cerrarla. Solo PublishPC puede convertir la respuesta en permiso. */
/* 2.8.40. T6 no identifica el programa cargado. Observar permite
 * mantener la pregunta, nunca limpiar reservas ni habilitar con T6.
 * Solo se tolera la mascara exacta 78 al vigilar el dialogo. */
int CheckSession37(double now,int observar)
{
    int v,mask=MASK289&254;
    if(ReadBit(ESTOP)) return 1;
    if(TID289!=1 || !configured34) return 11;
    if(mask!=14 && !(observar && mask==78)) return 11;
    if(JOB_ACTIVE || CS0_StoppingState) return 8;
    /* Un HOME interrumpido puede dejar enmascarado un final. No
     * rehabilitar con el mapa incompleto. INIT lo carga con ejes inhibidos. */
    if(ch0->LimitSwitchOptions!=0x123 || ch1->LimitSwitchOptions!=0x123 ||
       ch2->LimitSwitchOptions!=0x123 || ch0->LimitSwitchNegBit!=1024 ||
       ch0->LimitSwitchPosBit!=1027 || ch1->LimitSwitchNegBit!=1028 ||
       ch1->LimitSwitchPosBit!=1025 || ch2->LimitSwitchNegBit!=1029 ||
       ch2->LimitSwitchPosBit!=1026) return 18;
    if(!RPM_TAGGED(HQ_RPM_TICK) || RPM_WORD_INVALID(RPM_RAW) ||
       !EncoderOK30() || !quietReady || SinReposo30() ||
       now<quietSample || now-quietSample>=HQ_RPM_S) return 12;
    if(ReadBit(48)||ReadBit(49)||ReadBit(50)||ReadBit(53)||ReadBit(63)) return 13;
    v=OtherRearmBlock();
    /* Una reserva abandonada puede impedir atender el pulsador 1035.
     * Solo permitir limpiar con 54 alto si hay marcas que retirar.
     * Volver a validar todos los mandos antes de formular la pregunta. */
    if(v==5 && paso20!=4 && DrawbarReleaseRequested() &&
       !ReadBit(TOOL_CHANGE_BTN) && (HQ_BUSY || HQ_AUX || HQ_MAIL || HQ_NOTICE))
    {
        if(INH56 || !ReadBit(1051) || ReadBit(RUN_CONVEYOR) ||
           ReadBit(RUN_SOLUBLE) || HQ_VFD_ERROR) return 5;
    }
    else if(v && v!=9) return v;
    if(Changed34()) return 118;
    if(!Known34()) return 120;
    if(HQ_LOCK!=1 || HQ_READY || HQ_REFERENCED) return 15;
    if(paso20==4)
    {
        if(HQ_BUSY || HQ_NOTICE || HQ_AUX || HQ_MAIL || GEAR_LINK) return 2;
        if(pendingHalt || pcEmergency || driveNotice || HQ_HALT || paroOperativo) return 9;
        if(v==9 && !(modal20==5 && pcCommand==PC_COMM_MSG &&
           (D20(100)==PC_COMM_MSG || D20(100)==0))) return 9;
    }
    else if(D20(100) || pcCommand) return 9;
    return 0;
}

/* La limpieza y cada paso de EnableGroup34 exigen solo T1, T2 y T3. */
#define Check34(t) CheckSession37((t),0)

void Cancel34(int cause)
{
    permiso20=modal20=0; aviso20=6; paso20=0; causa20=cause;
    Datos20();
    printf("INIT sin habilitar. Motivo=%d. Ver DIAG.\n",cause);
}

/* Quitar marcas exclusivamente administrativas, nunca una orden de PC.
 * Se conserva [183] como resultado historico, no como referencia.
 * Si hay HALT, alarma o aviso por publicar, esperar al interlocutor.
 * No se borra [8], [100], [195], [197] ni se escribe el bit 56. */
int Clean34(double now)
{
    if(Check34(now) || Time_sec()-now>=HQ_WATCH || Changed34() ||
       D20(100) || (MASK289&254)!=14 || ReadBit(ESTOP)) return 0;
    /* Con [184]=1 y [180]=0 las macros del perfil no pueden iniciar.
     * El buzon se libera al final, sin suspender la ejecucion entre marcas. */
    HQ_BUSY=0; HQ_NOTICE=0; HQ_AUX=0; GEAR_LINK=0;
    HQ_MAIL=0;
    if(snapBusy || snapMail || snapAux || snapNotice || snapLink)
        printf("INIT retirados [182]=%d [186]=%d [190]=%d [194]=%d [198]=%d\n",
            snapBusy,snapNotice,snapMail,snapAux,snapLink);
    Snapshot34();
    if(Time_sec()-now>=HQ_WATCH || OtherRearmBlock() || Check34(Time_sec())) return 0;
    if(snapBusy || snapNotice || snapAux || snapMail || snapLink) return 0;
    if(PCBlocksEnable() || paroOperativo) return 0;
    return 1;
}

/* 1034 conserva prioridad. Inhibir en la primera lectura alta.
 * Una respuesta previa, un rebote o una pulsacion breve no habilitan. */
void Press34(double now)
{
    if(!alto20)
    {
        alto20=1; cuenta20++; sube20=now;
        edge34=(bajo20>=0 && now-bajo20<0.10)?116:0;
        paso20=2; aviso20=modal20=permiso20=0;
    }
    if(libre20>=0) edge34=121;
    bajo20=libre20=-1;
    causa20=1; reten20|=1; Datos20();
}

/* La pregunta SI/NO solo aplica si esta sesion ya vio una alarma de
 * husillo o variador. [166] y el bit 2 de [167] se conservan hasta
 * habilitar. Un arranque sin esa alarma habilita tras el reposo. */
int AlarmaPrevia34(void)
{
    return (reten20&2) || ultimo20;
}

/* Esperar la llegada de T2 y T3 sin dejar ninguna orden de movimiento.
 * El tiempo acumulado se reinicia al cambiar cualquier propietario. */
int Session34(double now)
{
    int v,si=permiso20,t6;
    permiso20=0;
    if(bajo20<0) bajo20=now;
    if(alto20)
    {
        if(libre20<0)
        {
            libre20=now;
            if(now-sube20<0.10) edge34=124;
        }
        if(now-libre20<0.10) return 0;
        /* No perder la oportunidad unica de recuperar el lector 7
         * si el informe ocupa T6 justo al liberar el paro. */
        if(!edge34 && !chan[7].Enable && (MASK289&254)==78) return 0;
        alto20=0; libre20=-1; antes20=now;
        printf("1034 libre. HOME necesario.\n");
        if(edge34) { Cancel34(edge34); return 0; }
        /* Recuperar la lectura sin salida solo tras el paro confirmado.
         * Una perdida espontanea del canal 7 no se rearma en cada ciclo. */
        if(configured34 && !chan[7].Enable && EncoderOK30() &&
           !(MASK289&240) && !JOB_ACTIVE && !ReadBit(ESTOP)) EnableAxis(7);
        paso20=1;
    }
    if(!paso20) return 0;
    if(paso20==1) Snapshot34();
    t6=(MASK289&254)==78;
    v=CheckSession37(now,paso20==4 && t6);
    if(now<antes20 || now-antes20>=HQ_WATCH) v=117;
    antes20=now;
    if(paso20==4)
    {
        if(now-marca20>=30.0) v=14;
        if(v || (aviso20==6 && !si))
        {
            Cancel34(v?v:17); return 0;
        }
        /* El plazo de 30 s sigue corriendo. Si el operador responde
         * durante T6, consumir el SI sin autorizar nada. Volver a
         * comprobar 3 s de reposo y pedir una nueva decision. */
        if(si && t6)
        {
            aviso20=0; paso20=1; causa20=11;
            Datos20();
            printf("T6 activo. SI descartado. Espere nueva pregunta.\n");
            return 0;
        }
        return si && aviso20==6 && !pcCommand && !D20(100);
    }
    if(v)
    {
        if(v!=causa20) printf("INIT espera=%d [100]=%d [182]=%d [190]=%d [194]=%d\n",
            v,D20(100),HQ_BUSY,HQ_MAIL,HQ_AUX);
        paso20=1; causa20=v;
    }
    else if(paso20==1)
    {
        paso20=3; marca20=now; causa20=0;
    }
    else if(now-marca20>=3.0)
    {
        if(Clean34(now))
        {
            paso20=4; validos20++; marca20=now;
            if(AlarmaPrevia34())
            {
                aviso20=4;
                printf("INIT verificado. Confirme habilitacion. HOME necesario.\n");
            }
            else
            {
                aviso20=7;
                Datos20();
                printf("INIT verificado. Sin alarma previa. Habilitando ejes. HOME necesario.\n");
                return 1;
            }
        }
        else paso20=1;
    }
    Datos20();
    return 0;
}

/* Evaluar de nuevo en cada llamada, incluso despues de Zero. */
int VetoEnable37(void)
{
    return Check34(Time_sec()) || PCBlocksEnable();
}

/* Confirmacion consumida. Los sensores y el propietario se validan
 * durante toda la secuencia. El carrusel permanece deshabilitado.
 * El cero local de la primera habilitacion no sustituye al HOME. */
int EnableGroup34(void)
{
    int i;
    for(i=0;i<=5;i++)
    {
        if(i==AXIS_ATC) continue;
        if(VetoEnable37()) return 0;
        if(firstEnable34)
        {
            Zero(i);
            if(VetoEnable37()) return 0;
            EnableAxisDest(i,0);
        }
        else EnableAxis(i);
        if(!chan[i].Enable) return 0;
    }
    if(VetoEnable37() || MissingChannels()) return 0;
    firstEnable34=0;
    return 1;
}

/* Relevo sin ninguna llamada de movimiento. [196] nunca se escribe
 * a 1 aqui. El permiso de las macros se retira durante la consulta.
 * Requiere dos respuestas nuevas, latido de T3 y T2 sin discontinuidad. */
int Valid35(int epoch,int mail,int aux)
{
    return !ReadBit(ESTOP) && !INH56 && W_STATE==W_VERSION &&
        (MASK289&254)==14 && HQ_REFERENCED==1 && HQ_CANCEL==epoch &&
        !(HQ_LOCK | HQ_BUSY | HQ_NOTICE | JOB_ACTIVE | HQ_HALT |
          HQ_VFD_ERROR | CS0_StoppingState | D20(100)) && !ReadBit(62) &&
        HQ_MAIL==mail && HQ_AUX==aux;
}

int TryWarm35(double *since)
{
    int k,prev=W_REPLY,pulse=HQ_RPM_TICK,count=0;
    int epoch=HQ_CANCEL,mail=HQ_MAIL,aux=HQ_AUX;
    double start=Time_sec(),t=start;
    if(TID289!=1 || W_BUILD!=W_VERSION || W_REQUEST || W_STATE!=W_VERSION ||
       HQ_READY!=HQ_VERSION || HQ_LOCK || HQ_REFERENCED!=1) return 0;
    W_RESULT=-2;
    W_REQUEST=W_VERSION;
    HQ_READY=0;
    for(;;)
    {
        if(!Valid35(epoch,mail,aux) || t<start || t-start>0.15) return 0;
        if(W_REPLY!=prev)
        {
            prev=W_REPLY; count++;
            if(t-start>=0.05 && count>=2 && HQ_RPM_TICK!=pulse) break;
        }
        t=WaitNextTimeSlice();
    }
    /* Las ganancias momentaneas de reposo pueden ser P/10 e I=0.
     * No tomarlas como las nominales del proximo movimiento. */
    for(k=0;k<4;k++)
    {
        since[k]=t; if(chan[k].I==0) since[k]=t-LONG_TIME-1;
    }
    if(MissingChannels() || !Valid35(epoch,mail,aux)) return 0;
    /* Solo reservas administrativas calificadas por T2. Nunca borrar
     * un HOME, HALT, aviso, orden PC ni un permiso fisico. */
    if(mail) HQ_MAIL=0;
    if(aux) HQ_AUX=0;
    HQ_CANCEL=HQ_NEXT(epoch);
    persist.UserData[STATEVAR]=0;
    HQ_FLOAT(SPEEDVAR)=0;
    pendingHalt=paso20=firstEnable34=0;
    configured34=1;
    bajo20=t; libre20=-1;
    W_RESULT=1;
    W_REQUEST=0;
    HQ_TICK=HQ_NEXT(HQ_TICK);
    HQ_READY=HQ_VERSION;
    printf("INIT 2.8.40-T1.1 logico. HOME conservado. Sin movimiento.\n");
    return 1;
}



/* T1 es el unico ejecutor de Zero de XYZ. Nunca ceder el turno,
 * esperar a T4 ni enviar mensajes dentro de este servicio. El control
 * de canales sigue activo antes y despues de cada peticion. */
/* T1 arma una sola vez cada eje al recibir el saludo de T4. */
int zeroMask38;
int ServiceZero38(int *esperado)
{
    int req=*esperado,a;
    if((MASK289&254)!=30 || HQ_RESULT!=HOME_RUNNING || HQ_REFERENCED ||
       HQ_READY!=HQ_VERSION || Z38_EPOCH!=HQ_CANCEL || HQ_LOCK ||
       ReadBit(ESTOP) || OtherRearmBlock() || HQ_AUX || CS0_StoppingState)
        return Z38_FAIL;
    if(req== -Z38_HELLO)
    {
        if(zeroMask38) return Z38_FAIL;
        zeroMask38=15; /* bit 3 marca el ciclo, bits 0..2 pendientes */
        return Z38_HELLO;
    }
    /* El llamador solo pasa -391, -392 y -393 despues del saludo. */
    a= -req-Z38_X;
    if(!(zeroMask38 & (1<<a)) || !chan[a].Enable || CheckDone(a)!=1 ||
       chan[a].LimitSwitchOptions!=0x123 ||
       ReadBit(chan[a].LimitSwitchNegBit) || ReadBit(chan[a].LimitSwitchPosBit))
        return Z38_FAIL;
    zeroMask38 &= ~(1<<a);
    /* El cambio de hilo puede ocurrir dentro de Zero. Solo publicar
     * esta marca para el eje parado tras validar todos los permisos.
     * Si T4 cancela, no reponer [188] ni confirmar una orden vieja. */
    if(Z38_PHASE!=req) return Z38_FAIL;
    *esperado=ZERO_ACTIVO39(a);
    Z38_PHASE=*esperado;
    Zero(a);
    if(!chan[a].Enable || CheckDone(a)!=1 || Z38_PHASE!=*esperado || Z38_EPOCH!=HQ_CANCEL)
        return Z38_FAIL;
    return -req;
}

int main(void)
{
    int k,lastPulse=0,watching=0,feed,cycle,missing,req38;
    int inicio56=INH56,prev56,run34=ReadBit(BIT_SPINDLE_RUN);
    double now,lastTime=0,since[4];
    /* Ganancias nominales de los cuatro lazos tal como en StartMotors.
     * DoDither no debe heredar su propia reduccion temporal al recargar. */
    static float gains[4]={0.04,0.04,0.04,0.04};
    static float integrals[4]={0.015,0.015,0.015,0.01};

    zeroMask38=0;
    pcCommand=warned=pcEmergency=driveNotice=homeDialog=paroOperativo=0;
    ResetBoton26();
    quietTracking=quietReady=quietPulse=0;
    rpmWatching=rpmPrevious=0;
    flast=clast=flastsolid=clastsolid=fcount=ccount=0;
    aviso20=modal20=permiso20=0;
    causa20=alto20=ultimo20=cuenta20=validos20=0;
    /* No deshabilitar primero y tratar de reconstruir coordenadas
     * despues. El camino calificado conserva los lazos en servicio. */
    W_RESULT=-1;
    if(!inicio56 && !run34 && TryWarm35(since))
    {
        prev56=0; Datos20();
    }
    else
    {
        W_BUILD=W_REQUEST=0;
        /* Cancelar el trabajo logico anterior sin heredar permisos.
         * Mantener el ultimo origen registrado para el informe historico. */
        HQ_READY=0;
        HQ_LOCK=1;
        HQ_CANCEL=HQ_NEXT(HQ_CANCEL);
        pendingHalt=JOB_ACTIVE || run34 || CS0_StoppingState;
        for(k=0;k<6;k++) if(chan[k].Enable && CheckDone(k)==0) pendingHalt=1;
        LockReason(5,0,__LINE__);
        if(pendingHalt) StopCoordinatedMotion();
        if(run34 && !HQ_VFD_ERROR) HQ_VFD_ERROR=RPM_START_RUN;
        if(D20(160)!=28301034) SinOrigen27();
        D20(160)=0;
        reten20=hist20=0; configured34=0; firstEnable34=1;
        bajo20=libre20=-1;
        paso20=1; Datos20();
        printf("INIT 2.8.40-T1.1 protocolo %d. Nueva sesion. Ejes inhibidos.\n",HQ_VERSION);
        printf("Anterior causa=%d detalle=%d linea=%d. Reservas %d %d %d\n",
            firstCause,firstDetail,firstLine,HQ_BUSY,HQ_MAIL,HQ_AUX);
        FPGAW(ENC_NOISE_FILTER_ADD)=ENC_NOISE_FILTER_DEFAULT_VAL;
        FPGA(STEP_PULSE_LENGTH_ADD)=0x80+63;
        SetBitDirection(44,1);
        KLP=exp(-TIMEBASE/0.002);
        prev56=INH56;
        InitAux();
        AddKonnect(0,&VirtualBits,VirtualBitsEx);
        antes20=WaitNextTimeSlice();
        k=INH56;
        printf("56 inhibicion entrada=%d antesKonnect=%d despues=%d\n",inicio56,prev56,k);
        prev56=k;
    }
    for(;;)
    {
        now=WaitNextTimeSlice();
        if(ReadBit(ESTOP))
        {
            LockReason(1,1034,__LINE__);
            ResetBoton26();
            quietTracking=quietReady=0;
            Press34(now);
            ServicePC(0,now);
            continue;
        }
        k=INH56;
        if(k && !HQ_LOCK) LockReason(5,56,__LINE__);
        if(k!=prev56) {prev56=k;printf("56 inhibicion=%d\n",k);}

        /* Si muere HomeAll con un limite enmascarado, detener los canales.
         * No asumir que la rutina llego a restaurar sus opciones. */
        if(HQ_LOCK || HQ_BUSY!=1) zeroMask38=0;
        if(!HQ_LOCK && HQ_BUSY)
        {
            if(!watching || lastPulse!=HQ_HOME_TICK)
            {
                lastTime=now;
                lastPulse=HQ_HOME_TICK;
                watching=1;
            }
            if(now-lastTime>HQ_WATCH) LockReason(2,lastPulse,__LINE__);
        }
        else watching=0;
        CheckRPMService(now);
        /* Una falla fisica simultanea conserva prioridad. */
        if((Operativa24(HQ_VFD_ERROR) || (paroOperativo && !HQ_VFD_ERROR)) &&
           ReadBit(SPINDLE_FAIL)) HQ_VFD_ERROR=RPM_DRIVE;
        if(HQ_VFD_ERROR)
        {
            if(HQ_LOCK && paso20==4) Cancel34(7);
            driveNotice=HQ_VFD_ERROR;
            ultimo20=driveNotice; reten20|=2; Datos20();
            HQ_VFD_ERROR=0;
            HQ_CANCEL=HQ_NEXT(HQ_CANCEL);
            if(Operativa24(driveNotice))
            {
                /* T5 o T3 ya frenaron. Retirar RUN antes de la macro
                 * Halt para que esta no solicite una retirada de Z.
                 * Sin ESTOP de PC ni escritura en Enable o referencia. */
                RunOff37();
                HQ_FLOAT(SPEEDVAR)=0;
                persist.UserData[STATEVAR]=0;
                HQ_READY=0;
                paroOperativo=1;
                pendingHalt=1;
            }
            else
            {
                paroOperativo=0;
                pcEmergency=1;
                LockReason(3,driveNotice,__LINE__);
                printf("Bloqueo INIT. Alarma %d, pulso RPM=%d\n",driveNotice,HQ_RPM_TICK);
            }
        }
        if(!chan[X].Enable || !chan[Y].Enable || !chan[Z].Enable) HQ_REFERENCED=0;
        /* Nunca seguir publicando listo tras una perdida de Enable.
         * Capturar el estado antes de deshabilitar los demas canales.
         * Un fallo no se convierte en un reintento automatico. */
        if(!HQ_LOCK)
        {
            missing=MissingChannels();
            if(missing==128 && !ReadBit(BIT_SPINDLE_RUN)) missing=0;
            if(missing) LockReason(4,missing,__LINE__);
            else if(HQ_BUSY==1)
            {
                req38=Z38_PHASE;
                if(req38<= -Z38_HELLO && req38>= -(Z38_X+2))
                {
                    k=ServiceZero38(&req38);
                    /* No aprobar el cero si se perdio un canal o hubo
                     * un paro. Conservar la primera causa para T6. */
                    missing=MissingChannels();
                    if(ReadBit(ESTOP)) LockReason(1,1034,__LINE__);
                    else if(INH56) LockReason(5,56,__LINE__);
                    else if(missing) LockReason(4,missing,__LINE__);
                    else if(req38<=ZERO_ACTIVO39(X) && Z38_PHASE!=req38)
                        LockReason(5,188,__LINE__); /* T4 retiro el pedido en Zero */
                    if(!HQ_LOCK && Z38_PHASE==req38) Z38_PHASE=k;
                }
            }
        }
        /* Primero atender las salidas y la PC. Luego tomar una unica
         * decision sobre la respuesta. No trasladar un SI al futuro. */
        permiso20=0;
        ServicePC(0,now);
        /* El bloqueo general no debe conservar el plazo de la alarma 7
         * si el trabajo termino y la PC ya atendio la parada y el aviso. */
        if(paroOperativo && !JOB_ACTIVE && !PCBlocksEnable() && !ReadBit(SPINDLE_FAIL)) paroOperativo=0;
        if(HQ_LOCK)
        {
            LockReason(5,0,__LINE__);
            if(!configured34 && TID289==1 && !(MASK289&240) && !JOB_ACTIVE && !CS0_StoppingState)
            {
                StartMotors();
                for(k=0;k<4;k++)
                {
                    since[k]=now;
                }
                configured34=1;
                printf("INIT 2.8.40-T1.1 configurado. Inhibido hasta reposo. Confirmacion solo tras alarma.\n");
            }
            SujetarEnBloqueo26();
            if(!Session34(now)) continue;
            if(!EnableGroup34())
            {
                LockReason(5,0,__LINE__);
                Cancel34(15);
                continue;
            }
            paso20=0; aviso20=7; causa20=0; reten20=0;
            Datos20();
            W_BUILD=W_VERSION;
            HQ_LOCK=0;
            printf("INIT habilitacion confirmada. RUN=0. HOME necesario.\n");
            continue;
        }
        /* Mantener las ganancias originales durante todo el homing.
         * Publicar el pulso solo despues de actualizar los controladores. */
        for(k=0;k<4;k++)
            if(chan[k].Enable)
                DoDither(&chan[k],gains[k],0.1*gains[k],integrals[k],&since[k],now);
        /* T2 y T3 siguen vivos. No aceptar arranque desde el panel ni
         * permisos de macros mientras falte respuesta, aviso o fin del
         * trabajo anterior. Nunca reanudar el programa automaticamente. */
        HQ_READY=paroOperativo ? 0 : HQ_VERSION;
        HQ_TICK=(HQ_TICK & 0x3fffffff)+1;
        feed=Debounce(ReadBit(FEEDHOLDBIT),&fcount,&flast,&flastsolid);
        cycle=Debounce(ReadBit(CYCLESTARTBIT),&ccount,&clast,&clastsolid);
        if(feed==1)
        {
            if(!CS0_StoppingState) StopCoordinatedMotion();
            else ServicePC(PC_COMM_HALT,now);
        }
        if(cycle==1 && !paroOperativo && DrawbarClampCommanded() && !HQ_AUX && persist.UserData[TOOL_STATE_VAR]==T_IDLE && !HQ_NOTICE && !HQ_BUSY && !ReadBit(FEEDHOLDBIT) &&
           !ReadBit(ESTOP) && !pendingHalt && !pcCommand)
        {
            if(JOB_ACTIVE) ResumeCoordinatedMotion();
            else ServicePC(PC_COMM_EXECUTE,now);
        }
        if(!ReadBit(ESTOP)) Panel(now);
    }
}


/* Devuelve 1 al subir, 0 al bajar o -1 sin cambio estable.
 * cnt cuenta muestras consecutivas. lastsolid conserva el nivel aceptado. */
int Debounce(int n, int *cnt, int *last, int *lastsolid)
{
	int v = -1;
	
	if (n == *last)  // Misma muestra que en la vuelta anterior
	{
		if (*cnt == DBTIME-1)
		{
			if (n != *lastsolid)
			{
				v = *lastsolid = n;  // Comunicar un solo cambio estable
			}
		}
		if (*cnt < DBTIME)	(*cnt)++;
	}
	else
	{
		*cnt = 0;  // Reiniciar al cambiar la entrada
	}
	*last = n;
	return v;
}

/* Etapa de paso directo, sin filtrado. */
void UnityIIR(CHAN *ch, int stage)
{
    ch->iir[stage].B0=1;
    ch->iir[stage].B1=0;
    ch->iir[stage].B2=0;
    ch->iir[stage].A1=0;
    ch->iir[stage].A2=0;
}

/* Segunda etapa identica para X e Y. */
void XYFilter(CHAN *ch)
{
    ch->iir[1].B0=0.000125;
    ch->iir[1].B1=0.00025;
    ch->iir[1].B2=0.000125;
    ch->iir[1].A1=1.95527;
    ch->iir[1].A2=-0.955765;
}

/* Tercera etapa compartida por los tres ejes lineales. */
void XYZFilter(CHAN *ch)
{
    ch->iir[2].B0=0.000769;
    ch->iir[2].B1=0.001538;
    ch->iir[2].B2=0.000769;
    ch->iir[2].A1=1.92081;
    ch->iir[2].A2=-0.923885;
}

/* Parametros comunes de XYZ. Cada eje conserva signos, escalas y limites individuales. */
void Lineales38(CHAN *ch)
{
    ch->InputMode=ENCODER_MODE;
    ch->OutputMode=CL_STEP_DIR_MODE;
    ch->P=0.04;
    ch->I=0.015;
    ch->FFAccel=0;
    ch->FFVel=0;
    ch->MaxI=800;
    ch->MaxErr=2000;
    ch->MaxOutput=800;
    ch->DeadBandGain=1;
    ch->DeadBandRange=0;
    ch->SoftLimitPos=1e+08;
    ch->SoftLimitNeg=-1e+08;
    ch->InputGain1=1;
    ch->InputOffset0=0;
    ch->InputOffset1=0;
    ch->SlaveGain=1;
    ch->BacklashMode=BACKLASH_LINEAR;
    ch->BacklashRate=300;
    ch->invDistPerCycle=1;
}

/* Valores identicos en X e Y. El canal y sus limites se asignan por separado. */
void ReguladorXY(CHAN *ch)
{
    ch->Vel=12000;
    ch->Accel=28500;
    ch->Jerk=250000;
    /* Regulador, anticipacion y saturaciones. */
    ch->D=0.2;
}

/* Escalas y juego de X e Y. El error maximo sigue siendo individual. */
void EscalasXY(CHAN *ch)
{
    /* Escalas, compensacion de juego y tolerancia de seguimiento. */
    ch->InputGain0=-0.390625;
    ch->OutputGain=-1;
    ch->OutputOffset=0;
    ch->BacklashAmount=10;
    ch->Lead=10;
}

/* Canales 5 y 7 de solo lectura. Conservar sus entradas independientes. */
void LecturaMPGHusillo(CHAN *ch)
{
    ch->InputMode=ENCODER_MODE;
    ch->OutputMode=NO_OUTPUT_MODE;
    ch->Vel=3000;
    ch->Accel=40000;
    ch->Jerk=400000;
    /* Regulador, anticipacion y saturaciones. */
    ch->P=0;
    ch->I=0.005;
    ch->D=0;
    ch->FFAccel=0;
    ch->FFVel=0;
    ch->MaxI=200;
    ch->MaxErr=200;
    ch->MaxOutput=200;
    ch->DeadBandGain=1;
    ch->DeadBandRange=2;
}

/* Selectores comunes de los dos canales sin salida. */
void SalidasLectura(CHAN *ch)
{
    ch->InputChan1=0;
    ch->OutputChan0=13;
    ch->OutputChan1=5;
}

/* Limites originales de A, ATC y lectores. No se aplican a XYZ. */
void LimitesAuxiliares(CHAN *ch)
{
    ch->MasterAxis=-1;
    ch->LimitSwitchOptions=0x100;
    ch->LimitSwitchNegBit=0;
    ch->LimitSwitchPosBit=0;
    ch->SoftLimitPos=1e+09;
    ch->SoftLimitNeg=-1e+09;
}

/* Compensacion original de A, ATC y lectores. */
void EscalaAuxiliar(CHAN *ch)
{
    ch->InputOffset0=0;
    ch->InputOffset1=0;
    ch->OutputGain=1;
    ch->OutputOffset=0;
    ch->SlaveGain=1;
    ch->BacklashMode=BACKLASH_OFF;
    ch->BacklashAmount=0;
    ch->BacklashRate=0;
    ch->invDistPerCycle=1;
    ch->Lead=0;
}

/* Datos originales de InitAll.c. No cambiar escalas, filtros ni ganancias
 * al ajustar la secuencia de referencia. InputGain0 escala el encoder,
 * OutputGain define el signo de mando. Los limites fisicos usan bits
 * Konnect. Los limites software amplios no definen el recorrido util.
 * Solo configurar, sin habilitar motores. Ver EnableGroup34. */
void StartMotors(void)
{
    DisableAxis(3);
    DisableAxis(4);
    DisableAxis(5);
    DisableAxis(6);
    DisableAxis(7);

    /* X | encoder 0, salida 0. Verificar MaxFollowingError=50000. */
    ReguladorXY(ch0);
    Lineales38(ch0);
    /* Asignacion de canales y limites. */
    ch0->InputChan0=0;
    ch0->InputChan1=0;
    ch0->OutputChan0=0;
    ch0->OutputChan1=0;
    ch0->MasterAxis=-1;
    ch0->LimitSwitchOptions=0x123;
    ch0->LimitSwitchNegBit=1024;
    ch0->LimitSwitchPosBit=1027;
    EscalasXY(ch0);
    ch0->MaxFollowingError=50000;
    ch0->StepperAmplitude=20;

    /* Tres etapas IIR. Conservar coeficientes y orden. */
    UnityIIR(ch0,0);

    XYFilter(ch0);

    XYZFilter(ch0);

    /* Y | encoder 1, salida 1. */
    ReguladorXY(ch1);
    Lineales38(ch1);
    /* Asignacion de canales y limites. */
    ch1->InputChan0=1;
    ch1->InputChan1=0;
    ch1->OutputChan0=1;
    ch1->OutputChan1=0;
    ch1->MasterAxis=-1;
    ch1->LimitSwitchOptions=0x123;
    ch1->LimitSwitchNegBit=1028;
    ch1->LimitSwitchPosBit=1025;
    EscalasXY(ch1);
    ch1->MaxFollowingError=50;
    ch1->StepperAmplitude=20;

    /* Tres etapas IIR. Conservar coeficientes y orden. */
    UnityIIR(ch1,0);

    XYFilter(ch1);

    XYZFilter(ch1);

    /* Z | encoder 2, salida 2. Home en el sentido positivo. */
    Lineales38(ch2);
    ch2->Vel=2900;
    ch2->Accel=5950;
    ch2->Jerk=295000;
    /* Regulador, anticipacion y saturaciones. */
    ch2->D=0.35;
    /* Asignacion de canales y limites. */
    ch2->InputChan0=2;
    ch2->InputChan1=0;
    ch2->OutputChan0=2;
    ch2->OutputChan1=0;
    ch2->MasterAxis=-1;
    ch2->LimitSwitchOptions=0x123;
    ch2->LimitSwitchNegBit=1029;
    ch2->LimitSwitchPosBit=1026;
    /* Escalas, compensacion de juego y tolerancia de seguimiento. */
    ch2->InputGain0=0.390625;
    ch2->OutputGain=1;
    ch2->OutputOffset=0;
    ch2->BacklashAmount=20;
    ch2->Lead=80;
    ch2->MaxFollowingError=100;
    ch2->StepperAmplitude=20;

    /* Tres etapas IIR. Conservar coeficientes y orden. */
    UnityIIR(ch2,0);

    ch2->iir[1].B0=0.043281;
    ch2->iir[1].B1=0.043281;
    ch2->iir[1].B2=0;
    ch2->iir[1].A1=0.913438;
    ch2->iir[1].A2=0;

    XYZFilter(ch2);


    /* Canal 4 | cambiador, salida 3 en paso y direccion. */
    ch4->InputMode=ENCODER_MODE;
    ch4->OutputMode=STEP_DIR_MODE;
    ch4->Vel=300;
    ch4->Accel=5000;
    ch4->Jerk=100000;
    /* Regulador, anticipacion y saturaciones. */
    ch4->P=0;
    ch4->I=0;
    ch4->D=0;
    ch4->FFAccel=0;
    ch4->FFVel=0;
    ch4->MaxI=200;
    ch4->MaxErr=2000;
    ch4->MaxOutput=200;
    ch4->DeadBandGain=1;
    ch4->DeadBandRange=2;
    /* Asignacion de canales y limites. */
    ch4->InputChan0=4;
    ch4->InputChan1=0;
    ch4->OutputChan0=3;
    ch4->OutputChan1=0;
    LimitesAuxiliares(ch4);
    /* Escalas, compensacion de juego y tolerancia de seguimiento. */
    ch4->InputGain0=0.244141;
    ch4->InputGain1=0.195313;
    EscalaAuxiliar(ch4);
    ch4->MaxFollowingError=1e+20;
    ch4->StepperAmplitude=20;

    /* Tres etapas IIR. Conservar coeficientes y orden. */
    UnityIIR(ch4,0);

    UnityIIR(ch4,1);

    UnityIIR(ch4,2);
    DisableAxis(AXIS_ATC); /* Mantener parametros, sin habilitar el carrusel. */

    /* Canal 5 | lectura de encoder sin salida de motor. */
    LecturaMPGHusillo(ch5);
    /* Asignacion de canales y limites. */
    ch5->InputChan0=5;
    SalidasLectura(ch5);
    LimitesAuxiliares(ch5);
    /* Escalas, compensacion de juego y tolerancia de seguimiento. */
    ch5->InputGain0=1;
    ch5->InputGain1=0.195313;
    EscalaAuxiliar(ch5);
    ch5->MaxFollowingError=1e+20;
    ch5->StepperAmplitude=20;

    /* Tres etapas IIR. Conservar coeficientes y orden. */
    UnityIIR(ch5,0);

    UnityIIR(ch5,1);

    UnityIIR(ch5,2);

    /* A | eje rotativo, encoder 3 y salida 4. */
    ch3->InputMode=ENCODER_MODE;
    ch3->OutputMode=CL_STEP_DIR_MODE;
    ch3->Vel=2500;
    ch3->Accel=30000;
    ch3->Jerk=40000;
    /* Regulador, anticipacion y saturaciones. */
    ch3->P=0.04;
    ch3->I=0.01;
    ch3->D=0;
    ch3->FFAccel=0;
    ch3->FFVel=0;
    ch3->MaxI=400;
    ch3->MaxErr=2000;
    ch3->MaxOutput=400;
    ch3->DeadBandGain=1;
    ch3->DeadBandRange=2;
    /* Asignacion de canales y limites. */
    ch3->InputChan0=3;
    ch3->InputChan1=0;
    ch3->OutputChan0=4;
    ch3->OutputChan1=0;
    LimitesAuxiliares(ch3);
    /* Escalas, compensacion de juego y tolerancia de seguimiento. */
    ch3->InputGain0=0.195312;
    ch3->InputGain1=0;
    EscalaAuxiliar(ch3);
    ch3->MaxFollowingError=50;
    ch3->StepperAmplitude=20;

    /* Tres etapas IIR. Conservar coeficientes y orden. */
    UnityIIR(ch3,0);

    UnityIIR(ch3,1);

    ch3->iir[2].B0=0.000773;
    ch3->iir[2].B1=0.001546;
    ch3->iir[2].B2=0.000773;
    ch3->iir[2].A1=1.93131;
    ch3->iir[2].A2=-0.934402;

    /* Canal 7 | lectura del husillo, sin salida de motor. */
    LecturaMPGHusillo(ch7);
    /* Asignacion de canales y limites. */
    ch7->InputChan0=7;
    SalidasLectura(ch7);
    LimitesAuxiliares(ch7);
    /* Escalas, compensacion de juego y tolerancia de seguimiento. */
    ch7->InputGain0=1;
    ch7->InputGain1=0.195313;
    EscalaAuxiliar(ch7);
    ch7->MaxFollowingError=1e+20;
    ch7->StepperAmplitude=20;

    /* Tres etapas IIR. Conservar coeficientes y orden. */
    UnityIIR(ch7,0);

    UnityIIR(ch7,1);

    UnityIIR(ch7,2);
    /* Entrada de medida sin salida. No poner a cero el encoder. */
    if(EncoderOK30()) EnableAxis(7);

    /* Sistema coordinado XYZA. El homing solo mueve XYZ. */
    DefineCoordSystem(0,1,2,3);

}

/* Anti-dither. Restaurar P e I durante movimiento, referencia o error alto.
 * El tiempo de reposo se mide por canal, sin modificar ajustes nominales. */
void DoDither(CHAN *ch, float p, float low, float integral, double *since, double now)
{
    if(HQ_BUSY || CheckDone((int)(ch-chan))!=1 ||
       fast_fabs(ch->LastFollowingError)>SMALL_ERR) *since=now;
    if(now-*since>LONG_TIME) { ch->P=low; ch->I=0.0; }
    else { ch->P=p; ch->I=integral; }
}
