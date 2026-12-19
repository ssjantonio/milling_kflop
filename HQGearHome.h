/* 2.8.40. Solo M109 P0 en T6. Mantener latido y supervision
 * mientras se comparte la exclusion de movimiento con HOME. */
#ifndef HQ_GEAR_HOME_H
#define HQ_GEAR_HOME_H
int lastSample;
double sampleTime;
int gearSelected;
double gearAverage;

/* D8. Solo RAM privada de T6. Guardar antes de que se retiren RUN y
 * [198]. Sin printf, esperas ni escritura en UserData desde la traza.
 * No se evalua la seguridad ni se confirma voltaje con estos datos. */
int d8why,d8line,d8link,d8rpm,d8prev,d8mask,d8run,d8init,d8home;
double d8start,d8last,d8gap,d8age,d8elapsed;
char *d8phase[]={"inicio","reposo inicial","dialogo","reposo tras confirmar",
 "espera ACK","espera PWM","estabilizacion","medicion","reposo final"};
char *d8reason[]={"","[192] fuera de rango","edad de muestra >= plazo",
 "sin ACK a tiempo (esperado -2)","sin PWM a tiempo (esperado -5)"};

/* onTick es el valor que se examino en GearStep. El intervalo T6
 * incluye las otras tareas y cualquier demora entre dos observaciones.
 * Los campos son lecturas consecutivas, sin congelar el controlador. */
int FailD8(int why,int line,int onTick,double stamp)
{
    d8why=why;
    d8line=line;
    d8link=GEAR_LINK;
    d8rpm=onTick;
    d8prev=lastSample;
    d8mask=ThreadActive&254;
    d8run=ReadBit(BIT_SPINDLE_RUN);
    d8init=HQ_TICK;
    d8home=HQ_HOME_TICK;
    d8age=stamp-sampleTime;
    d8elapsed=stamp-d8start;
    return HOME_SERVICE;
}

/* Llamar al terminar, tras retirar la orden propia de marcha y soltar
 * la reserva. RUN es la lectura al fallar, no el estado al imprimir. */
void PrintD8(void)
{
    if(d8why<1 || d8why>4) return;
    printf("M109 -8 D8.%d HQGearHome.h L%d: %s\n",d8why,d8line,d8reason[d8why]);
    printf("D8 fase=%s ms_fase=%f limite_ms=%f\n",d8phase[gearStage],1000.0*d8elapsed,1000.0*HQ_RPM_S);
    printf("D8 [192] previo=%d visto=%d edad_ms=%f intervalo_T6_ms=%f\n",d8prev,d8rpm,1000.0*d8age,1000.0*d8gap);
    printf("D8 al fallo [198]=%d RUN=%d T3=%d mascara=%d [181]=%d [185]=%d\n",
           d8link,d8run,(d8mask>>3)&1,d8mask,d8init,d8home);
}

/* Comprobacion en todos los estados. La unica excepcion al bloqueo de
 * RUN de GuardHome se aplica durante la medicion explicitamente armada. */
int GearStep(int running)
{
    int rc,pulse;
    double stamp;
    WaitNextTimeSlice();
    HQ_HOME_TICK=HQ_NEXT(HQ_HOME_TICK);
    rc=GuardHome();
    if(rc) return rc;
    if(DrawbarReleaseRequested()) return GEAR_INHIBIT;
    if(!ENCODER7_CONFIG_OK || RPM_WORD_INVALID(RPM_RAW) || !GearPermit() || ReadBit(SPINDLE_FAIL) || !chan[SPINDLE_AXIS].Enable ||
       ReadBit(TOOL_CHANGE_BTN) || ReadBit(CYCLESTARTBIT) ||
       HQ_AUX || HQ_HALT || HQ_VFD_ERROR || CheckDoneXYZABC()!=1 ||
       GEAR_LINK==GEAR_FAULT) return GEAR_INHIBIT;
    if(running && (!ReadBit(BIT_SPINDLE_RUN) || ReadBit(BIT_SPINDLE_FWD) ||
       (GEAR_LINK!=GEAR_TEST && GEAR_LINK!=GEAR_APPLIED) || GearRPMInvalid(HQ_FLOAT(VAR_RPM),GEAR_MAX_TEST_RPM)))
        return GEAR_INHIBIT;
    /* Leer [192] una vez. Mantener la prioridad del plazo incluso si
     * hay un pulso distinto al volver de una pausa larga de T6. */
    pulse=HQ_RPM_TICK;
    stamp=Time_sec();
    d8gap=stamp-d8last;
    d8last=stamp;
    if(!RPM_TAGGED(pulse)) return FailD8(1,__LINE__,pulse,stamp);
    if(stamp-sampleTime>=HQ_RPM_S) return FailD8(2,__LINE__,pulse,stamp);
    if(pulse!=lastSample)
    {
        lastSample=pulse;
        sampleTime=stamp;
    }
    return 0;
}

/* Reposo observado en el encoder. Tambien exigir datos nuevos del
 * servicio. No constituye un dispositivo de seguridad certificado. */
int GearOutsideRest(double speed)
{
    if(fast_fabs(speed)<2.0) return 0;
    return 1;
}
int GearStill(void)
{
    int rc,initial=HQ_RPM_TICK;
    double begin=Time_sec(),quiet=begin,position=chan[SPINDLE_AXIS].Position;
    while(Time_sec()-begin<GEAR_STOP_S)
    {
        rc=GearStep(0);
        if(rc) return rc;
        if(position!=chan[SPINDLE_AXIS].Position ||
           GearOutsideRest(HQ_FLOAT(VAR_RPM)))
        {
            position=chan[SPINDLE_AXIS].Position;
            quiet=Time_sec();
        }
        if(initial!=HQ_RPM_TICK && Time_sec()-quiet>=GEAR_IDLE_S) return 0;
    }
    return GEAR_NO_STOP;
}

/* Usar el buzon compartido. Cancelar es el segundo boton y el
 * predeterminado (MB_DEFBUTTON2 de Windows). Invalidar respuestas viejas.
 * Al cancelar o vencer el plazo, nunca arrancar por una respuesta tardia. */
int GearAsk(void)
{
    char *msg=(char *)gather_buffer;
    double start=Time_sec();
    int rc=0;
    if(TestAndSet(&HQ_MAIL,3)) return GEAR_PC_ERROR;
    if(persist.UserData[PC_COMM_PERSIST]!=0 || HQ_NOTICE)
    {
        HQ_MAIL=0;
        return GEAR_PC_ERROR;
    }
    sprintf(msg,"PRUEBA DE GIRO A 30 Hz\nEsta instalada y sujeta la herramienta?\nConfirme marcha fija, resguardos cerrados y zona libre.\nAceptar autoriza el giro. En caso de duda, cancele.");
    persist.UserData[PC_COMM_PERSIST+1]=0;
    persist.UserData[PC_COMM_PERSIST+2]=MB_OKCANCEL|MB_ICONEXCLAMATION|0x100;
    persist.UserData[PC_COMM_PERSIST+3]=0;
    persist.UserData[PC_COMM_PERSIST]=PC_COMM_MSG;
    do
    {
        rc=GearStep(0);
        if(rc) break;
        if(Time_sec()-start>=GEAR_CONFIRM_S) { rc=GEAR_CANCEL; break; }
    } while(persist.UserData[PC_COMM_PERSIST]>0);
    if(!rc && persist.UserData[PC_COMM_PERSIST]!=0) rc=GEAR_PC_ERROR;
    if(!rc && (persist.UserData[101]!=0 || persist.UserData[102]!=(MB_OKCANCEL|MB_ICONEXCLAMATION|0x100))) rc=GEAR_PC_ERROR;
    if(!rc && persist.UserData[PC_COMM_PERSIST+3]!=IDOK) rc=GEAR_CANCEL;
    HQ_MAIL=0;
    return rc;
}

/* Ventanas contiguas con plazos absolutos para no acumular el retardo
 * del planificador. Solo se cuentan vueltas del tramo estable actual.
 * No imprimir durante RUN. La traza se entrega despues de detener. */
/* D14. Solo RAM de T6. Capturar incluso la ventana que no se
 * pudo almacenar en rpm109. No imprimir hasta retirar RUN.
 * RPM=-1 significa que esa ventana no llego al calculo. */
int d14,d14n;
double d14dt,d14delta,d14rpm,d14late;
int muestras109,estables109;
double vueltas109,rpm109[7];
int GearMeasure(void)
{
    double t,origen,previo,fin,pos,nueva,delta,rpm,minimo=0,maximo=0;
    double sentido=0,segundos=0,media,tiempo;
    int i,rc,codigo=0,candidato;
    muestras109=estables109=0;
    vueltas109=0;
    /* T3 reconoce la primera aplicacion del objetivo PWM. Un lector de
     * una version anterior no puede completar esta negociacion. */
    gearStage=5;
    d8start=t=Time_sec();
    do
    {
        rc=GearStep(1);
        if(rc) return rc;
        if(Time_sec()-t>=HQ_RPM_S) return FailD8(4,__LINE__,HQ_RPM_TICK,Time_sec());
    } while(GEAR_LINK!=GEAR_APPLIED);
    gearStage=6;
    d8start=t=Time_sec();
    do
    {
        rc=GearStep(1);
        if(rc) return rc;
        if(GEAR_LINK!=GEAR_APPLIED) return GEAR_INHIBIT;
    } while(Time_sec()-t<M109_SETTLE_S);

    gearStage=7;
    d8start=origen=previo=Time_sec();
    pos=chan[SPINDLE_AXIS].Position;
    for(i=0;i<7;i++)
    {
        fin=origen+(i+1)*M109_SAMPLE_S;
        do
        {
            rc=GearStep(1);
            if(rc) return rc;
            if(GEAR_LINK!=GEAR_APPLIED) return GEAR_INHIBIT;
            t=Time_sec();
        } while(t<fin);
        /* Rechazar una pausa de muestreo. Usar tiempo real para RPM. */
        nueva=chan[SPINDLE_AXIS].Position;
        delta=nueva-pos; pos=nueva;
        tiempo=t-previo; previo=t;
        d14n=i+1; d14dt=tiempo; d14delta=delta;
        d14late=t-fin; d14rpm=-1;
        if(t-fin>0.05 || t-origen>M109_MAX_TIME_S+0.05) {d14=1;return GEAR_UNSTABLE;}
        if(tiempo<=0) {d14=2;return GEAR_UNSTABLE;}
        if(delta==0) {d14=3;return GEAR_UNSTABLE;}
        if(sentido!=0 && sentido*delta<=0) {d14=4;return GEAR_UNSTABLE;}
        sentido=delta;
        rpm=60.0*fast_fabs(delta)/(CNTS_PER_REV*tiempo);
        d14rpm=rpm;
        if(GearRPMInvalid(rpm,GEAR_MAX_TEST_RPM)) {d14=5;return GEAR_UNSTABLE;}
        rpm109[muestras109++]=rpm;
        candidato=GearCode(rpm);
        /* Una ventana fuera de las seis bandas invalida el intento.
         * La dispersion dentro de una misma marcha puede recuperarse. */
        if(!candidato) {d14=6;return GEAR_UNSTABLE;}
        if(codigo && candidato!=codigo) {d14=7;return GEAR_UNSTABLE;}
        codigo=candidato;
        if(!estables109) minimo=maximo=rpm;
        if(rpm<minimo) minimo=rpm;
        if(rpm>maximo) maximo=rpm;
        vueltas109+=fast_fabs(delta)/CNTS_PER_REV;
        segundos+=tiempo;
        estables109++;
        media=60.0*vueltas109/segundos;
        if(maximo-minimo>media*M109_STABILITY)
        {
            /* La muestra mas reciente comienza una serie nueva. */
            minimo=maximo=rpm;
            estables109=1;
            vueltas109=fast_fabs(delta)/CNTS_PER_REV;
            segundos=tiempo;
            continue;
        }
        if(estables109>=M109_MIN_SAMPLES && vueltas109>=M109_MIN_REVS &&
           GearCode(media)==codigo)
        {
            gearAverage=media;
            gearSelected=codigo;
            return 0;
        }
    }
    d14=8;return GEAR_UNSTABLE;
}


/* El servicio de RPM reconoce la solicitud con RUN todavia apagado.
 * M109 ordena un solo arranque, sin reinicios si se interrumpe.
 * El servicio residente es el unico que genera la tension de referencia. */
int GearIdentify(void)
{
    int rc;
    double start;
    gearStage=1;
    if(!GearPermit() || DrawbarReleaseRequested()) return GEAR_INHIBIT;
    lastSample=HQ_RPM_TICK;
    d8start=d8last=sampleTime=Time_sec();
    rc=GearStill();
    if(rc) return rc;
    /* M109 P0 en G-code gira sin dialogo. El boton pide confirmacion. */
    if(gearConfirm)
    {
        gearStage=2; d8start=Time_sec();
        rc=GearAsk();
        if(rc) return rc;
        gearStage=3; d8start=Time_sec();
        rc=GearStill();
        if(rc) return rc;
    }
    ClearBit(BIT_SPINDLE_FWD);
    gearStage=4;
    GEAR_LINK=GEAR_PREPARE;
    d8start=start=Time_sec();
    do
    {
        rc=GearStep(0);
        if(rc || Time_sec()-start>HQ_RPM_S)
        {
            if(!rc) rc=FailD8(3,__LINE__,HQ_RPM_TICK,Time_sec());
            GEAR_LINK=0;
            return rc;
        }
    } while(GEAR_LINK!=GEAR_ACK);
    if(ReadBit(BIT_SPINDLE_FWD) || ReadBit(ESTOP) || HQ_LOCK || !GearPermit() ||
       HQ_CANCEL!=homeGeneration || ReadBit(FEEDHOLDBIT) || ReadBit(SPINDLE_FAIL))
    {
        GEAR_LINK=0;
        return GEAR_INHIBIT;
    }
    if(GuardHome() || !GearWindow32()) {GEAR_LINK=0;return GEAR_INHIBIT;}
    GEAR_LINK=GEAR_TEST;
    SetBit(BIT_SPINDLE_RUN);
    rc=GearMeasure();
    ClearBit(BIT_SPINDLE_RUN);
    GEAR_LINK=0;
    if(rc) return rc;
    gearStage=8; d8start=Time_sec();
    return GearStill();
}
#endif
