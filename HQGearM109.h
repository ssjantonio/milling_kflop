/* M109 y el boton de marcha. T6, VAR 0. P0 identifica; P positivo fija la base.
 * M109_BOTON=0: G-code silencioso. M109_BOTON=1: confirma y muestra el resultado. */
#ifndef HQ_GEAR_M109_H
#define HQ_GEAR_M109_H

char *reason109;
int pcError109,withoutPermit32,gearConfirm;

char *Block109(void)
{
    if(CurrentThread!=6) return "Use T6 Exec/Wait, VAR 0.";
    if((ThreadActive&254)!=78) return "Requiere T1, T2, T3 y T6 solamente.";
    if(ReadBit(56) || CS0_StoppingState) return "Inhibicion 56 o parada en curso.";
    if(ReadBit(ESTOP)) return "Paro de emergencia activo.";
    if(HQ_LOCK) return "INIT bloqueado. Verifique el supervisor.";
    if(HQ_READY!=HQ_VERSION) return "INIT ausente o version incompatible. Revise UserData[180].";
    if(HQ_BUSY) return "HOME ocupado.";
    if(HQ_NOTICE) return "Aviso HOME pendiente.";
    if(HQ_HALT) return "Solicitud de Halt pendiente.";
    if(HQ_VFD_ERROR) return "Alarma de husillo pendiente.";
    if(ReadBit(FEEDHOLDBIT)) return "Feedhold activo.";
    if(ReadBit(BIT_SPINDLE_RUN)) return "RUN activo (62).";
    if(ReadBit(SPINDLE_FAIL)) return "Falla de variador (1039).";
    if(DrawbarReleaseRequested()) return "Orden de liberar activa (54).";
    if(!ENCODER7_CONFIG_OK) return "Configuracion del canal 7 incompatible.";
    if(!chan[SPINDLE_AXIS].Enable) return "Canal 7 deshabilitado.";
    if(persist.UserData[TOOL_STATE_VAR]!=T_IDLE) return "Cambio de herramienta ocupado. Revise UserData[8].";
    if(CheckDoneXYZABC()!=1) return "Revise ejes en movimiento o deshabilitados.";
    if(ReadBit(TOOL_CHANGE_BTN)) return "Pulsador de herramienta activo.";
    if(ReadBit(CYCLESTARTBIT)) return "Pulsador Cycle Start activo.";
    if(Cancelled()) return "Cancelacion o falta de pulso de INIT [181].";
    return 0;
}

int BaseReady(void)
{
    char *why=Block109();
    if(why) reason109=why;
    return !why;
}

int Dialog109(char *msg,int flags)
{
    int answer=0,rc;
    double start=Time_sec();
    do
    {
        rc=PCRequest(PC_COMM_MSG,0,flags,0,msg,&answer);
        if(rc!=-2) break;
        WaitNextTimeSlice();
    } while(Time_sec()-start<0.2 && !Cancelled());
    if(rc)
    {
        pcError109=rc;
        reason109="Buzon PC no disponible. Revise consola, [100] y [190].";
        printf("M109 PC=%d cmd=%d buzon=%d\n",rc,persist.UserData[100],HQ_MAIL);
        return -1;
    }
    if(answer==2) reason109="Cancelado por el operador.";
    return answer;
}

int homeGeneration,gearStage;
int GuardHome(void)
{
    if(Cancelled() || !GearWindow32() || CurrentThread!=6 || HQ_NOTICE || HQ_AUX ||
       !GearPermit() || persist.UserData[TOOL_STATE_VAR]!=T_IDLE ||
       (ReadBit(BIT_SPINDLE_RUN) && GEAR_LINK!=GEAR_TEST && GEAR_LINK!=GEAR_APPLIED))
        return GEAR_INHIBIT;
    return 0;
}
#include "HQGearHome.h"

int IdentifyBase(void)
{
    int rc;
    char notice[170];
    int i;
    d8why=gearStage=0;
    muestras109=estables109=0; vueltas109=0;
    printf("P0 D8/D14: %f V sin PID. II-H nominal=%f RPM, limite prueba=%f RPM.\n",GEAR_TEST_V,GearBase(5)*M109_TEST_HZ/120.0,GEAR_MAX_TEST_RPM);
    if(!GearPermit())
    {
        withoutPermit32=1;
        reason109="P0 inhibido. Sin permiso fisico de giro. Use M109 P manual.";
        return 1;
    }
    if(!BaseReady() || !GearPermit() ||
       HQ_AUX || GEAR_LINK<0 || TestAndSet(&HQ_BUSY,M109_T6)) return 1;
    homeGeneration=generation;
    gearSelected=0;
    gearAverage=0;
    HQ_HOME_TICK=HQ_NEXT(HQ_HOME_TICK);
    rc=GuardHome();
    if(!rc) rc=GearIdentify();
    if(!rc) rc=GuardHome();
    if(!rc && gearSelected && persist.UserData[0]==0 && !ReadBit(BIT_SPINDLE_RUN) && !HQ_HALT &&
       !HQ_VFD_ERROR && !ReadBit(SPINDLE_FAIL) && CheckDoneXYZABC()==1 &&
       chan[SPINDLE_AXIS].Enable && GearPermit())
    {
        HQ_FLOAT(SETTED_SPEEDVAR)=(float)GearBase(gearSelected);
        GEAR_LINK=(int)(gearAverage*10.0+0.5);
        sprintf(notice,"M109 - Marcha medida %s. Base guardada %d RPM.",GearName(gearSelected),GearBase(gearSelected));
    }
    else
    {
        if(!rc) rc=GEAR_INHIBIT;
        GEAR_LINK=0;
        sprintf(notice,"M109 - Prueba interrumpida (%d). Base sin cambios.",rc);
    }
    if(HQ_BUSY==M109_T6) HQ_BUSY=0;
    if(rc==HOME_SERVICE)
    {
        PrintD8();
        reason109="Error -8 de comunicacion T3/T6. Ver D8 en consola.";
    }
    if(rc==GEAR_UNSTABLE)
    {
        printf("D14.%d ventana=%d dt_s=%f retraso_s=%f\n",d14,d14n,d14dt,d14late);
        printf("D14 delta7=%f RPM=%f\n",d14delta,d14rpm);
        reason109="Medicion rechazada. Ver D14 en consola.";
    }
    for(i=0;i<muestras109;i++)
        printf("M109 ventana %d RPM=%f\n",i+1,rpm109[i]);
    printf("M109 estables=%d vueltas=%f\n",estables109,vueltas109);
    printf("%s\n",notice);
    return rc!=0;
}

int Rest109(void)
{
    double start=Time_sec(),quiet=start,pos=chan[SPINDLE_AXIS].Position;
    while(Time_sec()-start<GEAR_STOP_S)
    {
        if(!BaseReady()) return 0;
        if(!FreshRPM())
        {
            if(!BaseReady()) return 0;
            if(rpmFault==RPM_OLD) reason109="Lector incompatible. Revise DisplaySpindleRPMEncoder " HQ_RELEASE ".";
            else if(rpmFault==RPM_CH_OFF) reason109="Canal 7 deshabilitado al leer RPM.";
            else if(rpmFault==RPM_INVALID) reason109="Muestra RPM invalida en [199] con pulso nuevo.";
            else if(rpmFault==RPM_STALE) reason109="Sin pulso nuevo en [192]. Revise hilo RPM y version.";
            else reason109="Lectura cancelada. Revise INIT y variador.";
            return 0;
        }
        if(!BaseReady()) return 0;
        if(Time_sec()-start>=GEAR_STOP_S) break;
        if(RPM_FUERA_REPOSO || pos!=chan[SPINDLE_AXIS].Position)
        {
            pos=chan[SPINDLE_AXIS].Position;
            quiet=Time_sec();
        }
        else if(Time_sec()-quiet>=GEAR_IDLE_S) return 1;
    }
    reason109="Sin reposo estable en 20 s. Revise el encoder y la parada.";
    return 0;
}

int SetBase(void)
{
    int raw=persist.UserData[0],code=0,ok=0;
    float value=HQ_FLOAT(0);
    if(raw!=0 && value==0) {reason109="Parametro P incorrecto."; return 1;}
    if(raw==109 || !(value==0 || (BASE_RPM_OK(value))))
    {
        reason109="Use M109 P0 o P entre 190 y 3000 RPM. Revise VAR 0.";
        return 1;
    }
    if(!BeginTask())
    {
        reason109=Block109();
        if(!reason109) reason109="INIT sin pulso. Revise UserData[181].";
        return 1;
    }
    if(!BaseReady()) return 1;
    if(value==0) return IdentifyBase();
    if(TestAndSet(&HQ_AUX,AuxCode215(100))) { reason109="Macro ocupada. Revise UserData[194]."; return 1; }
    TraceAux214("toma","M109");
    reason109="Sin muestras RPM nuevas. Revise DisplaySpindleRPMEncoder.c y [192].";
    if(Rest109())
    {
        if(value>0) reason109="Reposo sin confirmar o parametro modificado.";
        if(value>0 && BaseReady() &&
           Own215(100) && persist.UserData[0]==raw)
        {
            HQ_FLOAT(SETTED_SPEEDVAR)=value;
            ok=1;
            printf("Escala nominal a 10 V: %f RPM. Sin orden RUN.\n",value);
            printf("M109 base guardada=%f RPM. Seleccion=%d\n",value,code);
        }
    }
    if(!Release215(100)) { reason109="Reserva M109 alterada. Revisar [194]."; return 1; }
    TraceAux214(ok ? "fin" : "fin cancelado","M109");
    return !ok;
}

int DialogLibre109(void)
{
    return !ReadBit(BIT_SPINDLE_RUN) && !HQ_LOCK && !ReadBit(ESTOP) && !HQ_BUSY &&
        !HQ_NOTICE && !HQ_AUX && HQ_READY==HQ_VERSION &&
        persist.UserData[100]==0 && !HQ_MAIL;
}

int M109Main(int boton)
{
    char msg[180];
    float base;
    reason109="Identificacion inhibida o cancelada.";
    pcError109=withoutPermit32=0;
    gearConfirm=boton;
    gearSelected=0;
    if(boton)
    {
        persist.UserData[0]=0;
        printf("Marcha boton " HQ_RELEASE "-S3 T6. Confirma giro y muestra resultado.\n");
        if(JOB_ACTIVE)
        {
            reason109="Detenga el programa antes de identificar la marcha.";
            printf("%s\n",reason109);
            if(DialogLibre109()) Dialog109(reason109,MB_OK|MB_ICONEXCLAMATION);
            return 1;
        }
    }
    else
        printf("M109 v" HQ_RELEASE "-S3 inicio VAR0=%d INIT=%d tick=%d RPMtick=%d\n",
            persist.UserData[0],HQ_READY,HQ_TICK,HQ_RPM_TICK);
    if(!SetBase())
    {
        base=HQ_FLOAT(SETTED_SPEEDVAR);
        if(HQ_FLOAT(SPEEDVAR)!=0 && !AcceptS32(HQ_FLOAT(SPEEDVAR),base))
        {
            HQ_FLOAT(SPEEDVAR)=0;
            printf("M109: S anterior incompatible descartada. Indique una S nueva.\n");
        }
        printf("M109 base=%f. S permitida %f a %f RPM.\n",base,MinS32(base),MaxS32(base));
        if(boton)
        {
            if(gearSelected)
                sprintf(msg,"Marcha identificada.\n%s\nBase %d RPM.\nS permitida %d a %d RPM.",
                    GearName(gearSelected),GearBase(gearSelected),(int)MinS32(base),(int)MaxS32(base));
            else
                sprintf(msg,"Base guardada.\n%d RPM.\nS permitida %d a %d RPM.",
                    (int)(base+0.5),(int)MinS32(base),(int)MaxS32(base));
            printf("%s\n",msg);
            if(DialogLibre109() && !HQ_HALT) Dialog109(msg,MB_OK|MB_ICONEXCLAMATION);
        }
        return 0;
    }
    sprintf(msg,"M109 v" HQ_RELEASE " - Base sin cambios.\n%s",reason109);
    printf("%s\n",msg);
    /* G-code P0: avisar solo si no hubo relacion, y detener el programa.
     * El boton muestra el fallo y no pide Halt por si mismo. */
    if(!boton && (JOB_ACTIVE || persist.UserData[0]==0))
    {
        StopCoordinatedMotion();
        HQ_HALT=1;
        if(persist.UserData[0]==0 && !pcError109 && DialogLibre109())
            Dialog109(msg,MB_OK|MB_ICONEXCLAMATION);
    }
    if(boton && !pcError109 && DialogLibre109())
        Dialog109(msg,MB_OK|MB_ICONEXCLAMATION);
    if(!boton && persist.UserData[0]!=0 && !pcError109 && DialogLibre109() && !HQ_HALT)
        Dialog109(msg,MB_OK|MB_ICONEXCLAMATION);
    return 1;
}
#endif
