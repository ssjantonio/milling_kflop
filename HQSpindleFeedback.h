/* S1. Lectura comun para T5 y M109. Este modulo no ordena RUN ni PWM.
 * [192] identifica la muestra. [199] contiene el valor, nunca un puntero. */
#ifndef HQ_SPINDLE_FEEDBACK
#define HQ_SPINDLE_FEEDBACK
#include "HQMotion.h"
#include "RPMWindow.h"

/* Copia local al hilo que detecta el fallo. No volver a leer el canal
 * despues del paro para deducir que ocurrio antes. No imprimir como
 * float un posible NaN. El dato bruto solo tiene sentido con pulso nuevo. */
int faultTickRPM,faultRawRPM;
/* Diagnostico privado de cada macro. No consumir [199] hasta observar
 * una nueva publicacion v2.8.15. El limite numerico detecta datos corruptos,
 * no es un umbral mecanico de sobrevelocidad. Nunca seguir punteros. */
int rpmFault;
/* fin=0 mantiene la interfaz sin plazo global para M109 y M6. */
int FreshRPMUntil(double fin)
{
    int first=HQ_RPM_TICK,current;
    int word;
    double start=Time_sec();
    rpmFault=0;
    for(;;)
    {
        if(ReadBit(SPINDLE_FAIL)) { rpmFault=RPM_DRIVE; return 0; }
        if(Cancelled()) { rpmFault=RPM_ABORT; return 0; }
        if(!ENCODER7_CONFIG_OK) { rpmFault=RPM_ENCODER_CFG; return 0; }
        if(!chan[SPINDLE_AXIS].Enable)
        {
            faultTickRPM=HQ_RPM_TICK;
            rpmFault=RPM_CH_OFF;
            return 0;
        }
        current=HQ_RPM_TICK;
        if(Time_sec()-start>=HQ_RPM_S) { rpmFault=RPM_STALE; return 0; }
        if(current!=first)
        {
            if(!RPM_TAGGED(current)) { rpmFault=RPM_OLD; return 0; }
            /* Usar la misma palabra para decidir y registrar la falla.
             * Evita conversion float/double y la union local anterior. */
            word=RPM_RAW;
            if(RPM_WORD_INVALID(word))
            {
                faultTickRPM=current;
                faultRawRPM=word;
                rpmFault=RPM_INVALID;
                return 0;
            }
            if(fin>0 && Time_sec()>=fin) { rpmFault=7; return 0; }
            return 1;
        }
        if(fin>0 && Time_sec()>=fin) { rpmFault=7; return 0; }
        WaitNextTimeSlice();
    }
}
int FreshRPM(void) { return FreshRPMUntil(0); }

#endif
