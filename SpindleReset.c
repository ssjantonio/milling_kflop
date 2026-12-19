/* M5 2.8.40. T7 exclusivo, Exec/Wait, VAR 145. No usar T5.
 * Orden normal de paro, no sustituye al circuito de emergencia.
 * T3 controla el PWM y borra el integral cuando observa RUN bajo.
 * No cambiar direccion, consigna S, base, referencia ni alarmas. */
#include "KMotionDef.h"
#include "MySpindleDefs.h"
#include "M5Recovery.h"

int main(void)
{
    int pulse;
    /* Estas dos acciones preceden a toda consulta, mensaje o espera. */
    ClearBit(BIT_SPINDLE_RUN);
    ClearBit(BIT_AIR_ON);

    /* El paro normal no espera al encoder ni retira reservas. */
    /* M5 cancela la identificacion en T6 incluso antes de RUN. */
    if(HQ_BUSY==M109_T6) HQ_CANCEL=HQ_NEXT(HQ_CANCEL);
    if(!M109_RESERVED(HQ_AUX)) return 0;
    pulse=HQ_RPM_TICK;
    if(CurrentThread!=7 || (ThreadActive&254)!=142 || !RPM_TAGGED(pulse) ||
       !M5Idle31() || M5_REQUEST)
    {
        printf("M5: paro solicitado. Sin recuperar M109. Revise T5, T6, T3 y reposo.\n");
        return 0;
    }
    /* El lector solo acepta una peticion de la sesion y pulso actuales.
     * Publicar al final. Nunca escribir en [194] desde la accion M5. */
    M5_SESSION=HQ_CANCEL;
    M5_REQUEST=pulse;
    printf("M5: paro solicitado. T3 verificara reserva M109.\n");
    return 0;
}
