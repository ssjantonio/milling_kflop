/* KFLOP 2.8.40. Boton de KMotionCNC para identificar la marcha.
 * Ejecutar en T6, VAR 0, con T1 T2 T3 residentes y el interprete en reposo.
 * Muestra dos dialogos: confirmacion de giro y resultado.
 * M109 P0 en G-code sigue en SetSpindlerBaseSpeed.c, sin esos avisos. */
#include "KMotionDef.h"
#include "MySpindleDefs.h"
#include "HQGear.h"
#ifdef HQ_SIMULADOR_PC
#define M109_SIM_T6
#endif
#include "HQSpindleFeedback.h"
#include "KflopToKMotionCNCFunctions.c"
#include "HQGearM109.h"

int main(void)
{
    return M109Main(1);
}
