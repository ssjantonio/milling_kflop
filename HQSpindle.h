/* Ordenes de husillo. RPM se publica como float por valor en 199.
 * Todos los consumidores de esta entrega deben actualizarse juntos.
 * La entrada S de KMotionCNC llega en 113 como float. */
#ifndef HQ_SPINDLE
#define HQ_SPINDLE
/* 2.8.40. Un solo plazo para M3, M4 y cambio de S en marcha.
 * Cada orden toma Time_sec() de nuevo: el plazo de 20 s empieza en 0.
 * Conservar la vigilancia del lector de 0.5 s.
 * Tolerancia de confirmacion: 5 % de S, con piso de 30 RPM. */
#define SP_SPEED_WAIT_S 20.0
#define SP_SPEED_TOL_FRAC 0.05
#define SP_SPEED_TOL_MIN 30.0
#include "HQSpindleFeedback.h"

double SpeedTolHQ(double speed)
{
    double tol=speed*SP_SPEED_TOL_FRAC;
    if(tol<SP_SPEED_TOL_MIN) tol=SP_SPEED_TOL_MIN;
    return tol;
}

int SpindleFailure(int code)
{
    ClearBit(SPINDLECW_BIT);
    ClearBit(SPINDLECCW_BIT);
    persist.UserData[STATEVAR]=0;
    HQ_FLOAT(SPEEDVAR)=0;
    /* RUN y consigna retirados. Frenar tambien si la PC tarda.
     * T1 clasifica [197]. El codigo 7 conserva su ruta sin duplicar
     * el HALT. Las otras solicitudes se combinan en ServicePC. */
    if(code==7)
    {
        StopCoordinatedMotion();
        if(!HQ_VFD_ERROR) HQ_VFD_ERROR=7;
    }
    else
    {
        if(!HQ_VFD_ERROR) HQ_VFD_ERROR=code;
        HQ_HALT=1;
        StopCoordinatedMotion();
    }
    if(code==RPM_CH_OFF || code==RPM_CH_OFF_WAIT)
        printf("RPM fallo %d Enable7=0 pulso=%d\n",code,faultTickRPM);
    if(code==RPM_INVALID || code==RPM_INVALID_WAIT)
        printf("RPM 2.8.40 fallo %d pulso=%d [199] hex=%x\n",code,faultTickRPM,faultRawRPM);
    if(code==7) printf("Alarma 7. RUN retirado. HALT solicitado. Verifique parada.\n");
    else printf("Husillo detenido. Error %d\n",code);
    return 1;
}

/* Exigir reposo observado antes de posicionar Z y tras pasar al servicio.
 * Muestras caducadas, fallo del variador o liberacion cancelan el cambio. */
int WaitStoppedM6(void)
{
    double position=chan[SPINDLE_AXIS].Position,quiet,start;
    quiet=start=Time_sec();
    do
    {
        if(!FreshRPM() || Time_sec()-start>HQ_MOVE_S) return 0;
        if(DrawbarReleaseRequested() || ReadBit(SPINDLECW_BIT) || !chan[SPINDLE_AXIS].Enable) return 0;
        if(RPM_FUERA_REPOSO || position!=chan[SPINDLE_AXIS].Position)
        {
            position=chan[SPINDLE_AXIS].Position;
            quiet=Time_sec();
        }
    } while(Time_sec()-quiet<DRAWBAR_QUIET_S);
    return 1;
}

/* Usar una rama positiva para aceptar bases validas. */
int SpindleBaseInvalid(float base)
{
    if(BASE_RPM_OK(base)) return 0;
    return 1;
}
/* 2.8.15. Misma prioridad y cortocircuito de la comprobacion original.
 * Identificar la rama antes de que SpindleFailure retire S y pida Halt.
 * No ocupar el buzon de PC, no reservar UserData ni imprimir antes del paro.
 * Los datos de contexto se leen consecutivamente, no son atomicos. */
int reasonA2;
int RejectA2(int reason,int mode,double speed,char *why)
{
    int ready=HQ_READY,lock=HQ_LOCK,stop=ReadBit(ESTOP),feed=ReadBit(FEEDHOLDBIT);
    int epoch=HQ_CANCEL,pulse=HQ_TICK,busy=HQ_BUSY,notice=HQ_NOTICE;
    int prior=HQ_VFD_ERROR,tool=persist.UserData[TOOL_STATE_VAR];
    int aux=HQ_AUX,halt=HQ_HALT,fail=ReadBit(SPINDLE_FAIL);
    double elapsed=Time_sec()-auxTime;
    reasonA2=reason;
    SpindleFailure(2);
    printf("A2 motivo=%d %s modo=%d S_previa=%f\n",reason,why,mode,speed);
    printf("A2 INIT=%d bloqueo=%d ESTOP=%d pausa=%d HOME=%d aviso=%d\n",
        ready,lock,stop,feed,busy,notice);
    printf("A2 HALT=%d previa=%d auxiliar=%d herramienta=%d VFD=%d\n",halt,prior,aux,tool,fail);
    if(reason==3)
        printf("A2 BeginTask sesion=%d/%d pulso=%d/%d espera_s=%f\n",
            generation,epoch,auxPulse,pulse,elapsed);
    return 1;
}

/* Retirar RUN y S antes de cualquier impresion de rechazo. */
int RejectS32(double speed,double base)
{
    SpindleFailure(RPM_OVER_BASE);
    printf("S=%f rechazada. Base=%f RPM. Rango %f a %f RPM.\n",
        speed,base,MinS32(base),MaxS32(base));
    return 1;
}

/* Solo se llega aqui con RUN y una orden validada. El plazo es comun
 * a M3, M4 y cambios de S en marcha. No repetir una muestra de T3. */
int WaitSpindleSpeed(double speed,double tolerance,double initialPos)
{
    double start,fin,endPos,elapsed;
    int good=0;
    /* Exigir tres muestras distintas consecutivas dentro de tolerancia. */
    start=Time_sec();
    fin=start+SP_SPEED_WAIT_S;
    for(;;)
    {
        if(!FreshRPMUntil(fin))
        {
            if(rpmFault==7) break;
            if(rpmFault==RPM_CH_OFF) return SpindleFailure(RPM_CH_OFF_WAIT);
            if(rpmFault==RPM_INVALID) return SpindleFailure(RPM_INVALID_WAIT);
            return SpindleFailure(rpmFault);
        }
        if(!ReadBit(SPINDLECW_BIT)) return SpindleFailure(6);
        if(DrawbarReleaseRequested()) return SpindleFailure(DRAWBAR_ALARM);
        if(fast_fabs(speed-fast_fabs(HQ_FLOAT(VAR_RPM)))<=tolerance) good++;
        else good=0;
        if(good>=3) return 0;
    }
    /* Retirar RUN antes de imprimir. El desplazamiento es neto con
     * signo, no una comprobacion independiente de giro ni de voltaje. */
    /* Un fallo coincidente tiene prioridad sobre el simple timeout. */
    if(ReadBit(SPINDLE_FAIL)) return SpindleFailure(RPM_DRIVE);
    if(DrawbarReleaseRequested()) return SpindleFailure(DRAWBAR_ALARM);
    if(!ReadBit(SPINDLECW_BIT)) return SpindleFailure(6);
    if(Cancelled()) return SpindleFailure(RPM_ABORT);
    endPos=chan[SPINDLE_AXIS].Position;
    elapsed=Time_sec()-start;
    SpindleFailure(7);
    if(elapsed>0)
        printf("Error 7 canal 7: dt=%f cuentas=%f RPM_media=%f S=%f\n",
            elapsed,endPos-initialPos,60.0*(endPos-initialPos)/(CNTS_PER_REV*elapsed),speed);
    return 1;
}

int SpindleCommand(int mode)
{
    double speed=HQ_FLOAT(SPEEDVAR);
    double tolerance,initialPos;
    reasonA2=0;
    printf("Husillo 2.8.40-S1 modo=%d protocolo=%d\n",mode,HQ_READY);
    if(mode==0) speed=HQ_FLOAT(113);
    if(!(speed>=0 && speed<=MAX_RPM)) return SpindleFailure(1);
    if(!mode && speed==0)
    {
        ClearBit(SPINDLECW_BIT);
        HQ_FLOAT(SPEEDVAR)=0;
        persist.UserData[STATEVAR]=0;
        return 0;
    }
    /* Antes de guardar S o poner RUN, rechazar una consigna imposible.
     * No permitir que una S rechazada deje disponible la S anterior.
     * Si falta la base, no usar un valor predeterminado. */
    if(SpindleBaseInvalid(HQ_FLOAT(SETTED_SPEEDVAR)))
    {
        HQ_FLOAT(SPEEDVAR)=0;
        return SpindleFailure(16);
    }
    if(speed>0 && !AcceptS32(speed,HQ_FLOAT(SETTED_SPEEDVAR)))
        return RejectS32(speed,HQ_FLOAT(SETTED_SPEEDVAR));
    if(M109_RESERVED(HQ_AUX)) return RejectA2(4,mode,speed,"M109 ocupa la base");
    /* S0 debe poder retirar RUN aun con un aviso pendiente. S positivo
     * con el husillo apagado solo guarda consigna. M5 ejecuta SpindleReset.c
     * en T7 (62 y 55 a cero). */
    if(HQ_BUSY || HQ_NOTICE) return SpindleFailure(10);
    if(!mode && !ReadBit(SPINDLECW_BIT))
    {
        /* S en reposo no manda tension. Mostrar solo la escala calculada. */
        HQ_FLOAT(SPEEDVAR)=(float)speed;
        printf("S guardada=%f base=%f Vnom=%f RUN=0. Referencia solicitada=0 V.\n",
               speed,HQ_FLOAT(SETTED_SPEEDVAR),speed*VFD_REFERENCE_MAX/HQ_FLOAT(SETTED_SPEEDVAR));
        return 0;
    }
    if(DrawbarReleaseRequested()) return SpindleFailure(DRAWBAR_ALARM);
    if(ReadBit(SPINDLE_FAIL)) return SpindleFailure(RPM_DRIVE);
    if(HQ_HALT) return RejectA2(1,mode,speed,"Halt pendiente");
    if(HQ_VFD_ERROR) return RejectA2(2,mode,speed,"Alarma previa");
    if(!BeginTask()) return RejectA2(3,mode,speed,"Permiso INIT no confirmado");
    if(HQ_AUX) return RejectA2(4,mode,speed,"Macro auxiliar ocupada");
    if(speed<=0) return RejectA2(5,mode,speed,"Sin consigna S positiva");
    if(ReadBit(SPINDLE_FAIL)) return RejectA2(6,mode,speed,"Falla VFD durante espera");
    if(persist.UserData[TOOL_STATE_VAR]!=T_IDLE)
        return RejectA2(7,mode,speed,"Cambio de herramienta ocupado");
    /* Si la orden parte de reposo logico y no se obtuvo la primera
     * muestra, rechazar ANTES de RUN. Una perdida durante la marcha
     * conserva su codigo de proteccion. No ocultar una falla del VFD. */
    if(!FreshRPM())
    {
        if(!ReadBit(SPINDLECW_BIT) && !ReadBit(SPINDLE_FAIL) &&
           !ReadBit(ESTOP) && !HQ_LOCK && !HQ_VFD_ERROR &&
           (rpmFault==RPM_CH_OFF || rpmFault==RPM_INVALID ||
            rpmFault==RPM_STALE || rpmFault==RPM_OLD || rpmFault==RPM_ENCODER_CFG))
        {
            printf("Mando sin RUN. Verificar RPM, codigo previo=%d\n",rpmFault);
            return RejectA2(8,mode,speed,"Sin lector RPM valido antes del arranque");
        }
        return SpindleFailure(rpmFault);
    }
    if(DrawbarReleaseRequested()) return SpindleFailure(DRAWBAR_ALARM);
    /* No aceptar una base sin inicializar o con bits de entero antiguo. */
    if(SpindleBaseInvalid(HQ_FLOAT(SETTED_SPEEDVAR)))
        return SpindleFailure(16);
    /* La base pudo cambiar mientras se esperaba el lector. */
    if(!AcceptS32(speed,HQ_FLOAT(SETTED_SPEEDVAR))) return RejectS32(speed,HQ_FLOAT(SETTED_SPEEDVAR));
    if(HQ_BUSY || HQ_AUX || HQ_HALT || HQ_NOTICE) return SpindleFailure(5);
    initialPos=chan[SPINDLE_AXIS].Position;
    if(mode!=0)
    {
        /* No invertir una orden RUN activa. Esperar un M5 y reposo real. */
        if(ReadBit(SPINDLECCW_BIT)!=(mode<0) &&
           (ReadBit(SPINDLECW_BIT) || fast_fabs(HQ_FLOAT(VAR_RPM))>10))
            return SpindleFailure(4);
        if(mode<0) SetBit(SPINDLECCW_BIT);
        else ClearBit(SPINDLECCW_BIT);
        /* Tras esperar la muestra, repetir las condiciones que pudieron
         * cambiar mientras se cedio la CPU. Ningun reintento automatico. */
        if(Cancelled() || HQ_HALT || HQ_VFD_ERROR || HQ_BUSY || HQ_NOTICE ||
           HQ_AUX || persist.UserData[TOOL_STATE_VAR]!=T_IDLE ||
           !chan[7].Enable || !ENCODER7_CONFIG_OK || ReadBit(SPINDLE_FAIL))
            return SpindleFailure(5);
        if(DrawbarReleaseRequested()) return SpindleFailure(DRAWBAR_ALARM);
        SetBit(SPINDLECW_BIT);
        persist.UserData[STATEVAR]=mode;
    }
    else
    {
        /* Cambio de S u override con RUN activo. Nueva consigna, plazo nuevo. */
        HQ_FLOAT(SPEEDVAR)=(float)speed;
        printf("S en marcha=%f tolerancia=%f. Espera nueva de %f s.\n",
            speed,SpeedTolHQ(speed),SP_SPEED_WAIT_S);
    }
    tolerance=SpeedTolHQ(speed);
    return WaitSpindleSpeed(speed,tolerance,initialPos);
}
#endif
