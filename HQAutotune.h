/* Autotune PID del husillo. T6, VAR 0. Ensayo de escalon con el PID actual.
 * Propone KP, KI y KD. No escribe MySpindleDefs.h ni recarga T3.
 * Reserva [194]=400+T. No usa HOME ni la prueba de marcha a 30 Hz. */
#ifndef HQ_AUTOTUNE_H
#define HQ_AUTOTUNE_H

#define TUNE_AUX 400
#define TUNE_STEP_RPM 180.0
#define TUNE_STEP_MIN 80.0
#define TUNE_MARGIN 15.0
#define TUNE_SETTLE_S 20.0
#define TUNE_HOLD_S 1.0
#define TUNE_BASE_S 0.50
#define TUNE_RECORD_S 8.0
#define TUNE_SETTLE_TOL 30.0
#define TUNE_HOLD_TOL 40.0
#define TUNE_REST_S 20.0
#define TUNE_IDLE_S 0.50
#define TUNE_PRINT_S 0.25

char *reasonTune;
int pcErrorTune;
float tuneBase,tuneS1,tuneS2,tuneMaxRpm;
float kpNow,kiNow,kdNow,kpNew,kiNew,kdNew;
float tuneT10,tuneT63,tuneT90,tunePeak,tuneMean,tuneEss,tuneOver;
int tuneCross,tuneSamples,tuneReady;

int DialogTune(char *msg,int flags)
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
        pcErrorTune=rc;
        reasonTune="Buzon PC no disponible. Revise consola, [100] y [190].";
        printf("Autotune PC=%d cmd=%d buzon=%d\n",rc,persist.UserData[100],HQ_MAIL);
        return -1;
    }
    if(answer==IDCANCEL || answer==IDNO) reasonTune="Cancelado por el operador.";
    return answer;
}

int DialogLibreTune(void)
{
    return !ReadBit(BIT_SPINDLE_RUN) && !HQ_LOCK && !ReadBit(ESTOP) && !HQ_BUSY &&
        !HQ_NOTICE && !HQ_AUX && HQ_READY==HQ_VERSION &&
        persist.UserData[100]==0 && !HQ_MAIL;
}

char *BlockTune(void)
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
    if(!GearPermit()) return "Sin permiso de giro. Sujete herramienta y revise 54.";
    if(!ENCODER7_CONFIG_OK) return "Configuracion del canal 7 incompatible.";
    if(!chan[SPINDLE_AXIS].Enable) return "Canal 7 deshabilitado.";
    if(persist.UserData[TOOL_STATE_VAR]!=T_IDLE) return "Cambio de herramienta ocupado. Revise UserData[8].";
    if(CheckDoneXYZABC()!=1) return "Revise ejes en movimiento o deshabilitados.";
    if(ReadBit(TOOL_CHANGE_BTN)) return "Pulsador de herramienta activo.";
    if(ReadBit(CYCLESTARTBIT)) return "Pulsador Cycle Start activo.";
    if(HQ_AUX && !Own215(TUNE_AUX)) return "Macro ocupada. Revise UserData[194].";
    if(Cancelled()) return "Cancelacion o falta de pulso de INIT [181].";
    if(!BASE_RPM_OK(HQ_FLOAT(SETTED_SPEEDVAR))) return "Base M109 invalida. Identifique la marcha primero.";
    return 0;
}

int GuardTune(int running)
{
    float rpm;
    if(Cancelled() || CurrentThread!=6 || (ThreadActive&254)!=78) return 0;
    if(ReadBit(56) || CS0_StoppingState || ReadBit(ESTOP) || HQ_LOCK) return 0;
    if(HQ_READY!=HQ_VERSION || HQ_BUSY || HQ_NOTICE || HQ_HALT || HQ_VFD_ERROR) return 0;
    if(ReadBit(FEEDHOLDBIT) || ReadBit(SPINDLE_FAIL) || ReadBit(TOOL_CHANGE_BTN)) return 0;
    if(!Own215(TUNE_AUX) || !GearPermit() || DrawbarReleaseRequested()) return 0;
    if(!chan[SPINDLE_AXIS].Enable || !ENCODER7_CONFIG_OK) return 0;
    if(CheckDoneXYZABC()!=1) return 0;
    if(persist.UserData[TOOL_STATE_VAR]!=T_IDLE) return 0;
    if(running)
    {
        if(!ReadBit(BIT_SPINDLE_RUN) || ReadBit(BIT_SPINDLE_FWD)) return 0;
        if(RPM_WORD_INVALID(RPM_RAW)) return 0;
        rpm=fast_fabs((double)RPM_VALUE);
        if(rpm>tuneMaxRpm) return 0;
    }
    return 1;
}

void StopTune(void)
{
    ClearBit(SPINDLECW_BIT);
    ClearBit(SPINDLECCW_BIT);
    persist.UserData[STATEVAR]=0;
    HQ_FLOAT(SPEEDVAR)=0;
}

int RestTune(void)
{
    double start=Time_sec(),quiet=start,pos=chan[SPINDLE_AXIS].Position;
    while(Time_sec()-start<TUNE_REST_S)
    {
        if(ReadBit(BIT_SPINDLE_RUN) || ReadBit(ESTOP) || HQ_LOCK || HQ_HALT || HQ_VFD_ERROR || ReadBit(SPINDLE_FAIL))
        {
            reasonTune="Paro, bloqueo o alarma durante la espera de reposo.";
            return 0;
        }
        if(!FreshRPM())
        {
            if(rpmFault==RPM_OLD) reasonTune="Lector incompatible. Revise DisplaySpindleRPMEncoder.";
            else if(rpmFault==RPM_CH_OFF) reasonTune="Canal 7 deshabilitado al leer RPM.";
            else if(rpmFault==RPM_INVALID) reasonTune="Muestra RPM invalida en [199].";
            else if(rpmFault==RPM_STALE) reasonTune="Sin pulso nuevo en [192]. Revise T3.";
            else reasonTune="Lectura cancelada. Revise INIT y variador.";
            return 0;
        }
        if(RPM_FUERA_REPOSO || pos!=chan[SPINDLE_AXIS].Position)
        {
            pos=chan[SPINDLE_AXIS].Position;
            quiet=Time_sec();
        }
        else if(Time_sec()-quiet>=TUNE_IDLE_S) return 1;
        WaitNextTimeSlice();
    }
    reasonTune="Sin reposo estable en 20 s. Revise el encoder y la parada.";
    return 0;
}

int PlanTune(void)
{
    double smin,smax,avail,step,s1,s2;
    tuneBase=HQ_FLOAT(SETTED_SPEEDVAR);
    if(!BASE_RPM_OK(tuneBase))
    {
        reasonTune="Base M109 invalida. Identifique la marcha primero.";
        return 0;
    }
    smin=MinS32(tuneBase);
    smax=MaxS32(tuneBase);
    avail=smax-smin-2.0*TUNE_MARGIN;
    if(avail<TUNE_STEP_MIN)
    {
        reasonTune="Ventana de S demasiado estrecha para el escalon.";
        return 0;
    }
    step=TUNE_STEP_RPM;
    if(step>avail*0.5) step=avail*0.5;
    if(step<TUNE_STEP_MIN) step=TUNE_STEP_MIN;
    s1=smin+TUNE_MARGIN+(avail-step)*0.40;
    s2=s1+step;
    tuneS1=(float)((int)(s1+0.5));
    tuneS2=(float)((int)(s2+0.5));
    if(!AcceptS32(tuneS1,tuneBase) || !AcceptS32(tuneS2,tuneBase) || tuneS2<=tuneS1)
    {
        reasonTune="No se pudo elegir S dentro de la ventana de la marcha.";
        return 0;
    }
    tuneMaxRpm=(float)(smax+50.0);
    if(tuneMaxRpm>MAX_RPM+50) tuneMaxRpm=MAX_RPM+50;
    return 1;
}

int NextTuneRPM(double fin,float *rpm)
{
    if(!FreshRPMUntil(fin))
    {
        if(rpmFault==7) reasonTune="Plazo de lectura RPM vencido.";
        else if(rpmFault==RPM_DRIVE) reasonTune="Falla de variador durante el ensayo.";
        else if(rpmFault==RPM_STALE) reasonTune="Sin pulso nuevo en [192].";
        else if(rpmFault==RPM_INVALID) reasonTune="Muestra RPM invalida.";
        else reasonTune="Lectura RPM interrumpida.";
        return 0;
    }
    *rpm=fast_fabs((double)HQ_FLOAT(VAR_RPM));
    return 1;
}

int WaitSettleTune(void)
{
    double start=Time_sec(),hold=0,fin=start+TUNE_SETTLE_S;
    float rpm;
    int good=0;
    printf("Autotune espera S1=%f RPM.\n",tuneS1);
    while(Time_sec()<fin)
    {
        if(!GuardTune(1))
        {
            reasonTune="Ensayo inhibido durante la estabilizacion.";
            return 0;
        }
        if(!NextTuneRPM(fin,&rpm)) return 0;
        if(fast_fabs(rpm-tuneS1)<=TUNE_SETTLE_TOL) good++;
        else good=0;
        if(good>=3)
        {
            if(hold<=0) hold=Time_sec();
            if(Time_sec()-hold>=TUNE_HOLD_S && fast_fabs(rpm-tuneS1)<=TUNE_HOLD_TOL)
            {
                printf("Autotune S1 estable RPM=%f\n",rpm);
                return 1;
            }
        }
        else hold=0;
    }
    reasonTune="No estabilizo en S1. Revise marcha, PID y consola T3.";
    return 0;
}

int RecordStepTune(void)
{
    double start,now,printed=0,sum=0,fin;
    float rpm,step,thr10,thr63,thr90;
    int nHold=0,above=0,seenHigh=0;
    step=tuneS2-tuneS1;
    thr10=tuneS1+0.10*step;
    thr63=tuneS1+0.63*step;
    thr90=tuneS1+0.90*step;
    tuneT10=tuneT63=tuneT90=-1;
    tunePeak=0;
    tuneMean=tuneEss=tuneOver=0;
    tuneCross=tuneSamples=0;
    HQ_FLOAT(SPEEDVAR)=tuneS2;
    start=Time_sec();
    fin=start+TUNE_RECORD_S;
    printf("Autotune escalon S=%f a %f\n",tuneS1,tuneS2);
    while(Time_sec()<fin)
    {
        if(!GuardTune(1))
        {
            reasonTune="Ensayo inhibido durante el escalon.";
            return 0;
        }
        if(!NextTuneRPM(fin+0.20,&rpm)) return 0;
        now=Time_sec();
        tuneSamples++;
        if(rpm>tunePeak) tunePeak=rpm;
        if(tuneT10<0 && rpm>=thr10) tuneT10=now-start;
        if(tuneT63<0 && rpm>=thr63) tuneT63=now-start;
        if(tuneT90<0 && rpm>=thr90) tuneT90=now-start;
        if(rpm>=tuneS2) seenHigh=1;
        if(seenHigh)
        {
            if(rpm>tuneS2+5.0) above=1;
            else if(above && rpm<tuneS2-5.0)
            {
                tuneCross++;
                above=0;
            }
            else if(!above && rpm>tuneS2+5.0) above=1;
        }
        if(now-start>=TUNE_RECORD_S-1.5)
        {
            sum+=rpm;
            nHold++;
        }
        if(printed==0 || now-printed>=TUNE_PRINT_S)
        {
            printf("AT t=%f S=%f RPM=%f Vref_mV=%d\n",now-start,tuneS2,rpm,PWM_DIAG_WORD(175));
            printed=now;
        }
    }
    if(nHold<5 || tuneSamples<50)
    {
        reasonTune="Muestras insuficientes en el escalon.";
        return 0;
    }
    tuneMean=sum/nHold;
    tuneEss=tuneS2-tuneMean;
    tuneOver=tunePeak-tuneS2;
    if(tuneOver<0) tuneOver=0;
    printf("Autotune t10=%f t63=%f t90=%f pico=%f media=%f error=%f sobre=%f cruces=%d\n",
        tuneT10,tuneT63,tuneT90,tunePeak,tuneMean,tuneEss,tuneOver,tuneCross);
    if(tuneT10<0)
    {
        reasonTune="El husillo no siguio el escalon de S.";
        return 0;
    }
    return 1;
}

float ClampTune(float value,float lo,float hi)
{
    if(value<lo) return lo;
    if(value>hi) return hi;
    return value;
}

void ProposeTune(void)
{
    float kp,ki,kd,ess;
    kp=KP_SP;
    ki=KI_SP;
    kd=KD_SP;
    kpNow=kp;
    kiNow=ki;
    kdNow=kd;
    ess=tuneEss;
    if(ess<0) ess=-ess;
    /* Respuesta ya cercana: conservar ganancias. */
    if(ess<=10.0 && tuneOver<=15.0 && tuneT63>0 && tuneT63<=2.5 && tuneCross<3)
    {
        kpNew=kp;
        kiNew=ki;
        kdNew=kd;
        tuneReady=1;
        printf("Autotune: respuesta aceptable. Ganancias sin cambio.\n");
        return;
    }
    if((tuneT63<0 || tuneT63>3.0) && tuneOver<10.0)
    {
        kp*=1.25;
        ki*=1.15;
    }
    if(tuneEss>12.0 && tuneOver<15.0)
    {
        ki*=1.0+tuneEss/40.0;
        if(ki>KI_SP*2.0) ki=KI_SP*2.0;
        if(tuneEss>25.0) kp*=1.10;
    }
    if(tuneOver>20.0 || tuneOver>0.12*(tuneS2-tuneS1))
    {
        kp*=0.85;
        kd*=1.25;
        ki*=0.90;
    }
    if(tuneCross>=4)
    {
        kp*=0.80;
        kd*=1.20;
    }
    kpNew=ClampTune(kp,0.5,4.0);
    kiNew=ClampTune(ki,0.01,1.00);
    kdNew=ClampTune(kd,0.20,1.20);
    tuneReady=1;
    printf("Autotune actual KP=%f KI=%f KD=%f\n",kpNow,kiNow,kdNow);
    printf("Autotune propuesto KP=%f KI=%f KD=%f\n",kpNew,kiNew,kdNew);
}

int RunTune(void)
{
    char ask[200];
    int answer;
    reasonTune="Autotune inhibido o cancelado.";
    pcErrorTune=tuneReady=0;
    kpNow=KP_SP;
    kiNow=KI_SP;
    kdNow=KD_SP;
    kpNew=kpNow;
    kiNew=kiNow;
    kdNew=kdNow;
    printf("Autotune PID " HQ_RELEASE "-A1 T6. Propone ganancias. No las aplica.\n");
    if(JOB_ACTIVE)
    {
        reasonTune="Detenga el programa antes del autotune.";
        return 1;
    }
    if(!BeginTask())
    {
        reasonTune=BlockTune();
        if(!reasonTune) reasonTune="INIT sin pulso. Revise UserData[181].";
        return 1;
    }
    if(BlockTune())
    {
        reasonTune=BlockTune();
        return 1;
    }
    if(!PlanTune()) return 1;
    if(!RestTune()) return 1;
    sprintf(ask,"AUTOTUNE PID\nEl husillo girara a S%d y luego a S%d.\nHerramienta sujeta, marcha identificada y zona libre.\nAceptar autoriza el giro. En caso de duda, cancele.",
        (int)tuneS1,(int)tuneS2);
    answer=DialogTune(ask,MB_OKCANCEL|MB_ICONEXCLAMATION);
    if(answer!=IDOK) return 1;
    if(BlockTune())
    {
        reasonTune=BlockTune();
        return 1;
    }
    if(!RestTune()) return 1;
    if(TestAndSet(&HQ_AUX,AuxCode215(TUNE_AUX)))
    {
        reasonTune="Macro ocupada. Revise UserData[194].";
        return 1;
    }
    TraceAux214("toma","Autotune");
    if(!GuardTune(0) || BlockTune())
    {
        reasonTune="Condicion perdida antes del giro.";
        Release215(TUNE_AUX);
        TraceAux214("fin cancelado","Autotune");
        return 1;
    }
    ClearBit(SPINDLECCW_BIT);
    HQ_FLOAT(SPEEDVAR)=tuneS1;
    persist.UserData[STATEVAR]=1;
    SetBit(SPINDLECW_BIT);
    printf("Autotune RUN S1=%f base=%f\n",tuneS1,tuneBase);
    if(!WaitSettleTune() || !RecordStepTune())
    {
        StopTune();
        RestTune();
        Release215(TUNE_AUX);
        TraceAux214("fin cancelado","Autotune");
        return 1;
    }
    StopTune();
    ProposeTune();
    if(!RestTune())
    {
        Release215(TUNE_AUX);
        TraceAux214("fin cancelado","Autotune");
        return 1;
    }
    if(!Release215(TUNE_AUX))
    {
        reasonTune="Reserva Autotune alterada. Revisar [194].";
        return 1;
    }
    TraceAux214("fin","Autotune");
    return 0;
}

int AutotuneMain(void)
{
    char msg[200];
    int n;
    persist.UserData[0]=0;
    if(!RunTune())
    {
        sprintf(msg,"Autotune PID\nS %d a %d\n",(int)tuneS1,(int)tuneS2);
        n=0;
        while(msg[n]) n++;
        if(tuneReady && tuneEss<=10.0 && tuneOver<=15.0 && tuneT63>0 && tuneT63<=2.5 && tuneCross<3)
        {
            sprintf(msg+n,"t63 %d ms  error %d RPM\nGanancias actuales correctas.\n",
                (int)(tuneT63*1000.0+0.5),(int)(tuneEss+0.5));
            while(msg[n]) n++;
            sprintf(msg+n,"KP %d.%02d  KI 0.%03d",
                (int)kpNow,(int)(kpNow*100.0+0.5)%100,(int)(kiNow*1000.0+0.5));
            while(msg[n]) n++;
            sprintf(msg+n," KD %d.%02d",(int)kdNow,(int)(kdNow*100.0+0.5)%100);
        }
        else
        {
            sprintf(msg+n,"Propuesto KP %d.%02d  KI 0.%03d\n",
                (int)kpNew,(int)(kpNew*100.0+0.5)%100,(int)(kiNew*1000.0+0.5));
            while(msg[n]) n++;
            sprintf(msg+n,"KD %d.%02d\nNo aplicado. Copie a MySpindleDefs.h\ny recargue T3.",
                (int)kdNew,(int)(kdNew*100.0+0.5)%100);
        }
        printf("%s\n",msg);
        printf("Autotune detalle KP=%f KI=%f KD=%f -> KP=%f KI=%f KD=%f\n",
            kpNow,kiNow,kdNow,kpNew,kiNew,kdNew);
        if(DialogLibreTune() && !HQ_HALT) DialogTune(msg,MB_OK|MB_ICONEXCLAMATION);
        return 0;
    }
    StopTune();
    sprintf(msg,"Autotune PID - sin propuesta.\n%s",reasonTune);
    printf("%s\n",msg);
    if(!pcErrorTune && DialogLibreTune()) DialogTune(msg,MB_OK|MB_ICONEXCLAMATION);
    return 1;
}
#endif
