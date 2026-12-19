/* KFLOP 2.8.40. M109, hilo 6, VAR 0. Usar como orden aislada.
 * P0 requiere permiso de giro independiente. P positivo fija la base nominal a 120 Hz.
 * KMotionCNC entrega P como float y el numero M sin P como entero.
 * No enviar Q/R: el host compacta los parametros y no identifica la letra.
 * No mueve XYZ, no modifica los ceros ni inicia una referencia de ejes.
 * P0 en G-code no pide confirmacion ni avisa el exito. Si no calcula la
 * marcha, muestra el motivo y solicita Halt. El boton usa IdentificarMarcha.c. */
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
    return M109Main(0);
}
