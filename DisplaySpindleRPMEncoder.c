/* v2.8.40-S9. Servicio residente del encoder 7. No reiniciar el contador durante HOME.
 * S9 sube MAX_RPM a 3000. El PID puede pedir 10 V con base 3000.
 * S8 calibra el PWM alto con 9.09 V internos = 8.64 V de borne y 12.15 V = 10 V.
 * S7 abre la escala PWM por encima de 7.50 V. S750-S2000 conservan 1.92/2.45.
 * S6 regula con PID desde el inicio de RUN. La consigna interna sube en rampa.
 * S5 filtra 10 muestras de DT_SP solo para el PID. [199], alarmas y M3 siguen crudos.
 * S4 arranca en Vnom y calibra el borne. El PID y 21804 se conservan.
 * S3 sostiene pwmCmd entre muestras del PID.
 * Se conserva el PID y la red RC del proyecto. La consigna y la base
 * son float en 97 y 99. La lectura firmada se publica por valor en 199. */
#include "KMotionDef.h"
#include "MySpindleDefs.h"
#include "HQGear.h"
#include "M5Recovery.h"
#include "RPMWindow.h"

/* Solo T3. Esta comprobacion no espera ni sustituye el lazo de PWM.
 * Limite total 2 s. Se descarta si aparece movimiento, otro hilo, una
 * nueva sesion o una falla. No se difiere al final de un trabajo largo. */
int m5Owner,m5Watching,m5Quiet,m5Session,m5Tick;
double m5Start,m5Since,m5Pos,m5Last;

void M5Observe31(double stamp,int live,int previousPulse)
{
    int request=M5_REQUEST;
    if(request)
    {
        m5Session=M5_SESSION;
        m5Owner=HQ_AUX;
        M5_REQUEST=0;
        m5Watching=0;
        if(!RPM_TAGGED(request) || (request!=previousPulse && request!=HQ_RPM_TICK))
        {
            printf("M5: solicitud caducada.\n");
            return;
        }
        m5Start=m5Last=stamp;
        m5Tick=HQ_TICK;
        m5Pos=chan[7].Position;
        m5Quiet=0;
        m5Watching=1;
    }
    if(!m5Watching) return;
    if(!live || CurrentThread!=3 || (ThreadActive&126)!=14 ||
       HQ_CANCEL!=m5Session || HQ_AUX!=m5Owner || !M5Idle31() || chan[7].Position!=m5Pos ||
       stamp<m5Last || stamp-m5Last>=0.1 || stamp-m5Start>=2.0)
    {
        m5Watching=0;
        printf("M5: sin recuperar. [194]=%d JOB=%d hilos=%d\n",HQ_AUX,JOB_ACTIVE,ThreadActive);
        return;
    }
    m5Last=stamp;
    /* Solo T1, T2 y T3. T7 debe haber finalizado y el interprete
     * debe permanecer inactivo durante toda la ventana de reposo. */
    if(JOB_ACTIVE || (ThreadActive&128)) { m5Quiet=0; return; }
    if(!m5Quiet) { m5Since=stamp; m5Quiet=1; m5Tick=HQ_TICK; return; }
    if(stamp-m5Since<0.6) return;
    m5Watching=0;
    /* Con 105 o 106 tomado los demas propietarios no pueden adquirir [194].
     * No ceder el turno entre la comprobacion final y la retirada. */
    if(HQ_TICK!=m5Tick && HQ_CANCEL==m5Session && M5Idle31() &&
       chan[7].Position==m5Pos && !JOB_ACTIVE && (ThreadActive&254)==14 &&
       !M5_REQUEST && HQ_AUX==m5Owner)
    {
        HQ_AUX=0;
        printf("M5: reserva M109 %d retirada. Sin orden de marcha.\n",m5Owner);
    }
    else printf("M5: validacion final rechazada. [194]=%d\n",HQ_AUX);
}

/* Servicio T3. El acumulador integra la diferencia entre el area
 * solicitada y la entregada (V*s) usando la duracion real del turno.
 * Cada pulso compensa el error anterior. El PID solo cambia la consigna
 * cada DT_SP. Sin demanda se descarga y se descarta el error residual. */
double lastPWM=0,pwmArea=0,pwmHighTime=0;
float capacitor=0,integral=0,previous=0,pwmTarget=0,pwmCmd=0;
int pwmState=0,lastDir=-1;
float speedRamp=0;
float rpmFilt[PWM_PID_N],rpmPid=0,rpmSum=0;
int rpmFiltN=0,rpmFiltI=0;

void ResetPidRPM(void)
{
    rpmPid=rpmSum=0;
    rpmFiltN=rpmFiltI=0;
}

void FilterPidRPM(float sample)
{
    if(rpmFiltN<PWM_PID_N)
    {
        rpmFilt[rpmFiltN]=sample;
        rpmSum+=sample;
        rpmFiltN++;
    }
    else
    {
        rpmSum-=rpmFilt[rpmFiltI];
        rpmFilt[rpmFiltI]=sample;
        rpmSum+=sample;
        rpmFiltI++;
        if(rpmFiltI>=PWM_PID_N) rpmFiltI=0;
    }
    rpmPid=rpmSum/rpmFiltN;
}

/* Convierte la tension de borne pedida a la escala interna del PWM.
 * Bajo el codo conserva la ganancia de S750. Encima pasa por el punto
 * medido 8.64 V de borne con 9.09 V internos, y a 10 V pide PWM_VCC. */
float PwmHwTarget(float terminal)
{
    float kneeHw;
    if(terminal<=PWM_CAL_KNEE)
        return terminal*PWM_CAL_VREF/PWM_CAL_METER;
    kneeHw=PWM_CAL_KNEE*PWM_CAL_VREF/PWM_CAL_METER;
    if(terminal<=PWM_CAL_MID_V)
        return kneeHw+(terminal-PWM_CAL_KNEE)*(PWM_CAL_MID_HW-kneeHw)/(PWM_CAL_MID_V-PWM_CAL_KNEE);
    if(terminal>=VFD_REFERENCE_MAX) return PWM_VCC;
    return PWM_CAL_MID_HW+(terminal-PWM_CAL_MID_V)*(PWM_VCC-PWM_CAL_MID_HW)/(VFD_REFERENCE_MAX-PWM_CAL_MID_V);
}

/* Estimacion de borne a partir del modelo RC interno. Invierte PwmHwTarget. */
float PwmMeterVolts(void)
{
    float kneeHw;
    kneeHw=PWM_CAL_KNEE*PWM_CAL_VREF/PWM_CAL_METER;
    if(capacitor<=kneeHw)
        return capacitor*PWM_CAL_METER/PWM_CAL_VREF;
    if(capacitor<=PWM_CAL_MID_HW)
        return PWM_CAL_KNEE+(capacitor-kneeHw)*(PWM_CAL_MID_V-PWM_CAL_KNEE)/(PWM_CAL_MID_HW-kneeHw);
    if(capacitor>=PWM_VCC) return VFD_REFERENCE_MAX;
    return PWM_CAL_MID_V+(capacitor-PWM_CAL_MID_HW)*(VFD_REFERENCE_MAX-PWM_CAL_MID_V)/(PWM_VCC-PWM_CAL_MID_HW);
}

float VnomS(float speed,float base)
{
    return speed*VFD_REFERENCE_MAX/base;
}

void PWM(double stamp,float target)
{
    double dt=stamp-lastPWM,drive=PWM_VCC*pwmState,k;
    if(lastPWM>0 && dt>0 && dt<HQ_RPM_S)
    {
        if(pwmState) pwmHighTime+=dt;
        pwmArea+=(pwmTarget-drive)*dt;
        /* Estimacion RC de diagnostico por aproximacion trapezoidal.
         * No interviene en el calculo de la salida. */
        k=dt/(PWM_R*PWM_C+0.5*dt);
        if(k>1) k=1;
        capacitor+=(drive-capacitor)*k;
    }
    else pwmArea=0;
    lastPWM=stamp;
    if(target>0 && target<=VFD_REFERENCE_MAX) pwmTarget=PwmHwTarget(target);
    else { pwmTarget=0; pwmArea=0; }
    if(pwmTarget>0 && pwmArea>=0)
    {
        ClearBit(LOW_BIT);
        SetBit(HIGH_BIT);
        pwmState=1;
    }
    else
    {
        ClearBit(HIGH_BIT);
        SetBit(LOW_BIT);
        pwmState=0;
    }
}

/* Cortar la demanda retenida. El PID solo recalcula cada DT_SP; si
 * pwmCmd no se borra aqui, el siguiente turno volveria a aplicar Vref. */
void PwmOff(double stamp)
{
    pwmCmd=0;
    speedRamp=0;
    previous=integral=0;
    ResetPidRPM();
    PWM(stamp,0);
}

/* Acercar la consigna interna a S. El PID corrige sobre esa rampa. */
void RampToward(float target,double dt)
{
    float step;
    if(dt<=0) dt=DT_SP;
    step=PWM_RAMP_RPM_S*dt;
    if(speedRamp<target)
    {
        speedRamp+=step;
        if(speedRamp>target) speedRamp=target;
    }
    else if(speedRamp>target)
    {
        speedRamp-=step;
        if(speedRamp<target) speedRamp=target;
    }
}

/* Control de magnitud. La direccion se manda por 63. No utilizar un
 * puntero a la pila de otro hilo para leer la velocidad. */
/* S1. Usar la misma base validada para el calculo y el registro.
 * S mas correccion en RPM. La conversion a voltios se hace una sola vez. */
float Regulate(float speed,float rpm,float base)
{
    float error=speed-fast_fabs(rpm);
    float output,volts,candidate,ceiling;
    /* Integracion condicional. Evitar acumular error en el sentido
     * de la saturacion o borrar de golpe todo el termino integral.
     * Conservar ganancias, periodo nominal y limites de la maquina. */
    ceiling=base;
    if(ceiling>MAX_RPM) ceiling=MAX_RPM;
    candidate=integral+error*DT_SP;
    if(candidate>5500) candidate=5500;
    if(candidate<-5500) candidate=-5500;
    output=speed+KP_SP*error+KD_SP*(error-previous);
    if(!((error>0 && output+KI_SP*candidate>=ceiling) ||
         (error<0 && output+KI_SP*candidate<=0))) integral=candidate;
    output+=KI_SP*integral;
    previous=error;
    if(output<0) output=0;
    if(output>MAX_RPM) output=MAX_RPM;
    /* Limitar el objetivo a la escala 0--10 V antes de enviarlo a PWM.
     * Vnom no incluye PID. Vref incluye PID y saturacion, no es lectura. */
    volts=output*VFD_REFERENCE_MAX/base;
    if(volts>VFD_REFERENCE_MAX) volts=VFD_REFERENCE_MAX;
    return volts;
}

/* Diagnostico de la regulacion normal. Las cifras son internas de KFLOP.
 * No se mide la tension del borne ni se confirma el estado del VFD.
 * Se contabiliza el intervalo anterior segun su orden de carga real,
 * no contando cuantas vueltas del bucle resultaron en un uno logico.
 * Se usa una ventana de alrededor de 1 s. El primer valor -1 indica
 * que todavia no hay ningun intervalo completo en la ventana. */
int diagActive=0,diagDir=0,diagPublished=0;
double diagStartHigh=0,diagLast=0,diagElapsed=0,diagHigh=0,diagPrinted=0;
float diagSpeed=0,diagBase=0;
int MilliDiag(double x)
{
    if(x>=0 && x<=1000) return (int)(1000.0*x+0.5);
    return -1;
}

/* No escribir la ultima muestra de marcha con ceros al parar. La copia
 * sobrevive al fin del hilo en RAM salvo sobrescrituras o reinicio. */
void EndDiagPWM(void)
{
    if(diagActive)
    {
        diagActive=0;
        printf("PWM FIN pulso=%d RUN=%d FallaVFD=%d 59=%d 60=%d\n",
            diagPublished,ReadBit(BIT_SPINDLE_RUN),ReadBit(SPINDLE_FAIL),
            ReadBit(HIGH_BIT),ReadBit(LOW_BIT));
    }
}

/* Llamar solo tras aplicar la referencia del PID. No escribir salidas.
 * [170] es la marca de publicacion. Invalidar primero y escribir al final.
 * [171..173] son RPM x10. [174..176] son mV. [177] es porcentaje x10.
 * [178] mascara RUN=1, fallo=2, carga=4, descarga=8, inversa=16.
 * [179] duracion acumulada de la ventana, en ms. */
void LogPWM(double stamp,float speed,float rpm,float base,float ref,int pulse)
{
    int run=ReadBit(BIT_SPINDLE_RUN),fail=ReadBit(SPINDLE_FAIL);
    int hi=ReadBit(HIGH_BIT),lo=ReadBit(LOW_BIT),dir=ReadBit(BIT_SPINDLE_FWD);
    int flags=run+2*fail+4*hi+8*lo+16*dir;
    int duty=-1,first=0,ms,capmv;
    double dt=stamp-diagLast,nom;
    if(!run || !RPM_TAGGED(pulse)) { diagActive=0; return; }
    if(BASE_RPM_OK(base) && speed>0 && speed<=base)
        nom=VFD_REFERENCE_MAX*speed/base;
    else { diagActive=0; return; }
    if(!diagActive || dt<=0 || dt>=HQ_RPM_S || dir!=diagDir ||
       speed!=diagSpeed || base!=diagBase)
    {
        first=1;
        diagElapsed=0;
        diagHigh=0;
        diagActive=1;
        diagDir=dir;
        diagSpeed=speed;
        diagBase=base;
    }
    else
    {
        diagElapsed+=dt;
        diagHigh=pwmHighTime-diagStartHigh;
        duty=(int)(1000.0*diagHigh/diagElapsed+0.5);
    }
    if(first) diagStartHigh=pwmHighTime;
    diagLast=stamp;
    ms=MilliDiag(diagElapsed);
    capmv=MilliDiag(PwmMeterVolts());
    diagPublished=pulse;
#if PWM_CAPTURE
    PWM_DIAG_WORD(170)=0;
    PWM_DIAG_WORD(171)=(int)(speed*10.0+0.5);
    if(rpm>=0) PWM_DIAG_WORD(172)=(int)(rpm*10.0+0.5);
    else PWM_DIAG_WORD(172)=(int)(rpm*10.0-0.5);
    PWM_DIAG_WORD(173)=(int)(base*10.0+0.5);
    PWM_DIAG_WORD(174)=MilliDiag(nom);
    PWM_DIAG_WORD(175)=MilliDiag(ref);
    PWM_DIAG_WORD(176)=capmv;
    PWM_DIAG_WORD(177)=duty;
    PWM_DIAG_WORD(178)=flags;
    PWM_DIAG_WORD(179)=ms;
    PWM_DIAG_WORD(170)=pulse;
#endif
    /* Limitar mensajes incluso durante cambios rapidos de S.
     * Solo imprimir tras aplicar salidas. Nunca esperar respuesta del PC. */
    if((first && (diagPrinted==0 || stamp-diagPrinted>=1.0)) || diagElapsed>=1.0)
    {
        printf("PWM %d S=%f RPM=%f RPMp=%f base=%f Vnom=%f Vref=%f\n",pulse,speed,rpm,rpmPid,base,nom,ref);
        if(duty<0)
            printf("PWM %d Vc_est_mV=%d carga=pendiente RUN=%d FallaVFD=%d 59=%d 60=%d 63=%d\n",pulse,capmv,run,fail,hi,lo,dir);
        else
            printf("PWM %d Vc_est_mV=%d carga_pct=%f ms=%d RUN=%d FallaVFD=%d 59=%d 60=%d 63=%d\n",
                pulse,capmv,duty/10.0,ms,run,fail,hi,lo,dir);
        diagPrinted=stamp;
        diagStartHigh=pwmHighTime;
        diagElapsed=0;
        diagHigh=0;
    }
}

/* En prueba la referencia es fija. El PID no puede compensar la relacion
 * de caja que se pretende medir. Vigilar ambos hilos y el tiempo total. */
int gearWatch=0, gearHome, gearInit,gearEpoch;
double gearStart, gearHomeTime, gearInitTime;
void GearPWM(double now,float rpm)
{
    integral=0;
    previous=0;
    if(GEAR_LINK==GEAR_PREPARE && !ReadBit(SPINDLECW_BIT) && !gearWatch)
    {
        gearHome=HQ_HOME_TICK;
        gearInit=HQ_TICK;
        gearEpoch=HQ_CANCEL;
        gearStart=now;
        gearHomeTime=now;
        gearInitTime=now;
        gearWatch=1;
    }
    if(gearHome!=HQ_HOME_TICK) { gearHome=HQ_HOME_TICK; gearHomeTime=now; }
    if(gearInit!=HQ_TICK) { gearInit=HQ_TICK; gearInitTime=now; }
    if(!gearWatch || !HQ_BUSY || !GearPermit() || HQ_READY!=HQ_VERSION ||
       ReadBit(ESTOP) || HQ_LOCK || ReadBit(FEEDHOLDBIT) || HQ_CANCEL!=gearEpoch ||
               !GearWindow32() || HQ_AUX || HQ_HALT || ReadBit(SPINDLE_FAIL) ||
       ReadBit(SPINDLECCW_BIT) || !chan[SPINDLE_AXIS].Enable ||
       persist.UserData[TOOL_STATE_VAR]!=T_IDLE ||
       now-gearStart>M109_SETTLE_S+M109_MAX_TIME_S+1.0 ||
       now-gearHomeTime>HQ_WATCH || now-gearInitTime>HQ_WATCH ||
       GearRPMInvalid(rpm,GEAR_MAX_TEST_RPM))
    {
        ClearBit(SPINDLECW_BIT);
        PwmOff(now);
        GEAR_LINK=GEAR_FAULT;
        gearWatch=0;
        return;
    }
    if(GEAR_LINK==GEAR_PREPARE) GEAR_LINK=GEAR_ACK;
    if((GEAR_LINK==GEAR_TEST || GEAR_LINK==GEAR_APPLIED) && ReadBit(SPINDLECW_BIT))
    {
        /* Solo en la medicion. La regulacion normal no participa. */
        pwmCmd=0;
        PWM(now,GEAR_TEST_V);
        if(GEAR_LINK==GEAR_TEST && HQ_BUSY && ReadBit(SPINDLECW_BIT))
            GEAR_LINK=GEAR_APPLIED;
    }
    else PwmOff(now);
}

/* Segunda vigilancia de RUN. Quitar demanda sin accionar el piston.
 * Este muestreo no puede interceptar una orden directa de Tool Setup. */
int CheckDrawbarRPM(double stamp)
{
    if(DrawbarClampCommanded() || !ReadBit(SPINDLECW_BIT)) return 0;
    ClearBit(SPINDLECW_BIT);
    ClearBit(SPINDLECCW_BIT);
    PwmOff(stamp);
    StopCoordinatedMotion();
    HQ_HALT=1;
    HQ_VFD_ERROR=DRAWBAR_ALARM;
    EndDiagPWM();
    return 1;
}

/* Si el supervisor se detiene, una marca persistente de listo puede
 * quedar congelada. Exigir un pulso observado en esta sesion.
 * El lector sigue midiendo con RUN apagado para el diagnostico. */
int initSeenRPM=0,initPulseRPM;
double initTimeRPM;
int InitAliveRPM(double stamp)
{
    int pulse=HQ_TICK;
    if(HQ_READY!=HQ_VERSION || HQ_LOCK || ReadBit(ESTOP))
    {
        initSeenRPM=0;
        initPulseRPM=pulse;
        return 0;
    }
    if(pulse!=initPulseRPM)
    {
        initTimeRPM=stamp;
        initPulseRPM=pulse;
        initSeenRPM=1;
    }
    if(stamp-initTimeRPM>=HQ_WATCH) initSeenRPM=0;
    return initSeenRPM;
}

/* No restablecer RUN al volver el pulso. Mantener la primera alarma
 * disponible y retirar la demanda analogica al detectar el fallo. */
void StopReaderRPM(double stamp,int reason)
{
    ClearBit(SPINDLECW_BIT);
    ClearBit(SPINDLECCW_BIT);
    integral=previous=0;
    PwmOff(stamp);
    StopCoordinatedMotion();
    HQ_HALT=1;
    if(!HQ_VFD_ERROR) HQ_VFD_ERROR=reason;
    EndDiagPWM();
}

int main(void)
{
    double before,after,p0,p1,sampleDt=0;
    float speed,rpm=0,base;
    int dir,seq,live,word,haveSample=0,fresh,valid=0;
    diagActive=0;
    diagPrinted=0;
    m5Watching=M5_REQUEST=0;
    initSeenRPM=0;
    initPulseRPM=HQ_TICK;
    lastPWM=pwmHighTime=pwmArea=0;
    pwmTarget=capacitor=integral=previous=pwmCmd=0;
    gearWatch=0; lastDir=-1; speedRamp=0;
    ResetPidRPM();
    if(ReadBit(SPINDLECW_BIT)) StopReaderRPM(Time_sec(),RPM_START_RUN);
    else PwmOff(Time_sec());
    printf("Lector RPM 2.8.40-S9 D20 canal 7, contador [192], float [199].\n");
    for(;;)
    {
        WaitNextTimeSlice();
        /* No dormir entre muestras. Revisar permisos en cada turno.
         * Publicar el encoder y avanzar el PID solo con una ventana nueva. */
        after=Time_sec();
        live=InitAliveRPM(after);
        if(!haveSample)
        {
            before=after;
            p0=chan[SPINDLE_AXIS].Position;
            haveSample=1;
            PwmOff(after);
            continue;
        }
        if(after<before || after-before>=HQ_RPM_S)
        {
            m5Watching=M5_REQUEST=0;
            haveSample=valid=0;
            if(ReadBit(SPINDLECW_BIT)) StopReaderRPM(after,RPM_STALE);
            else PwmOff(after);
            continue;
        }
        fresh=after-before>=DT_SP;
        if(fresh)
        {
            sampleDt=after-before;
            p1=chan[SPINDLE_AXIS].Position;
            rpm=60.0*(p1-p0)/(CNTS_PER_REV*sampleDt);
            before=after;
            p0=p1;
            seq=HQ_RPM_TICK;
            RPM_VALUE=rpm;
            word=RPM_RAW;
            HQ_RPM_TICK=RPM_ADVANCE(seq);
            if(m5Watching || M5_REQUEST) M5Observe31(after,live,seq);
            /* D20. TCC67 4.33 no distingue la asignacion negada de
             * la directa. Evaluar la rama de fallo sin negacion. */
            if(RPM_WORD_INVALID(word)) valid=0;
            else
            {
                valid=1;
                FilterPidRPM(rpm);
            }
        }
        if(!valid)
        {
            if(fresh && ReadBit(SPINDLECW_BIT))
            {
                /* Primero retirar RUN y referencia. Imprimir la misma
                 * palabra examinada, nunca interpretar NaN como numero. */
                StopReaderRPM(after,RPM_INVALID_WAIT);
                printf("T3 D20 alarma 20 pulso=%d [199] hex=%x\n",HQ_RPM_TICK,word);
            }
            else PwmOff(after);
            continue;
        }
        if(CheckDrawbarRPM(after)) continue;
        if(ReadBit(SPINDLECW_BIT) && (!live || !ENCODER7_CONFIG_OK || HQ_VFD_ERROR || HQ_HALT))
        {
            StopReaderRPM(after,!ENCODER7_CONFIG_OK ? RPM_ENCODER_CFG : RPM_NO_INIT);
            continue;
        }
        if(GEAR_LINK<0 && HQ_BUSY)
        {
            GearPWM(after,rpm);
            continue;
        }
        gearWatch=0;
        if(GEAR_LINK<0) GEAR_LINK=0;
        if(HQ_BUSY && ReadBit(SPINDLECW_BIT))
        {
            ClearBit(SPINDLECW_BIT);
            PwmOff(after);
            GEAR_LINK=GEAR_FAULT;
            continue;
        }
        /* Marcha normal. En reposo limpiar la memoria del PID y descargar
         * la referencia. P0 ya se atendio por separado, sin regulacion. */
        dir=ReadBit(SPINDLECCW_BIT);
        if(!ReadBit(SPINDLECW_BIT))
        {
            previous=integral=0;
            lastDir=dir;
            PwmOff(after);
            EndDiagPWM();
            continue;
        }
        if(dir!=lastDir)
        {
            pwmCmd=previous=integral=0;
            lastDir=dir;
            speedRamp=0;
            ResetPidRPM();
        }
        speed=HQ_FLOAT(SPEEDVAR);
        base=HQ_FLOAT(SETTED_SPEEDVAR);
        if(ReadBit(SPINDLE_FAIL) || ReadBit(ESTOP) || HQ_LOCK ||
           HQ_READY!=HQ_VERSION || !chan[SPINDLE_AXIS].Enable)
        {
            StopReaderRPM(after,ReadBit(SPINDLE_FAIL) ? RPM_DRIVE : 8);
            continue;
        }
        /* Una sola validacion de la pareja S/base por turno. Conservar
         * el codigo 8 para datos invalidos y 24 para escala incompatible. */
        if(!AcceptS32(speed,base))
        {
            if(BASE_RPM_OK(base) && speed>0 && speed<=MAX_RPM)
                StopReaderRPM(after,RPM_OVER_BASE);
            else StopReaderRPM(after,8);
            continue;
        }
        /* El PID solo recalcula cada DT_SP. En los turnos intermedios
         * se sostiene pwmCmd. No comparar S/base en float aqui: TCC67
         * puede dar distinto aunque [97] y [99] no hayan cambiado, y
         * eso volvia a dejar un solo pulso por muestra. Si S o base
         * cambian, la siguiente muestra fresca actualiza pwmCmd. */
        /* PID desde el primer ciclo. La rampa evita el golpe de P
         * con RPM=0 y S completa. Vnom de Regulate sigue a la rampa. */
        if(fresh)
        {
            RampToward(speed,sampleDt);
            pwmCmd=Regulate(speedRamp,rpmPid,base);
        }
        PWM(after,pwmCmd);
        if(!fresh) continue;
        LogPWM(after,speed,rpm,base,pwmCmd,HQ_RPM_TICK);
    }
}
