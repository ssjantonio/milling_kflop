#include "KMotionDef.h"
#include "MySpindleDefs.h"
#include "HQChanger.h"

int main(void)
{
    /* Cargar un solo servicio del cambiador en el hilo residente. */
    return ChangerLoop(0);
}
