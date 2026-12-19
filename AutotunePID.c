/* KFLOP 2.8.40. Boton de KMotionCNC para autotune del PID de husillo.
 * Ejecutar en T6, VAR 0, con T1 T2 T3 residentes y el interprete en reposo.
 * Confirma el giro, hace un escalon de S y propone KP, KI y KD.
 * No aplica las ganancias. Copiarlas a MySpindleDefs.h y recargar T3. */
#include "KMotionDef.h"
#include "MySpindleDefs.h"
#include "HQGear.h"
#ifdef HQ_SIMULADOR_PC
#define M109_SIM_T6
#endif
#include "HQSpindleFeedback.h"
#include "KflopToKMotionCNCFunctions.c"
#include "HQAutotune.h"

int main(void)
{
    return AutotuneMain();
}
