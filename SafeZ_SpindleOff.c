#include "KMotionDef.h"
#include "MySpindleDefs.h"
#include "HQMotion.h"

int main(void)
{
    /* Halt no es ESTOP. La retirada original solo procede si el husillo
     * estaba encendido, Z referenciado y el controlador esta en reposo.
     * Si la maniobra no es valida, apagar sin ordenar otra trayectoria. */
    /* Evitar impresiones mientras siga activa la orden de marcha.
     * Informar la toma y la salida juntas despues de retirar RUN. */
    int running=ReadBit(BIT_SPINDLE_RUN),ok=0,taken=0,startTick=0;
    HQ_CANCEL=HQ_NEXT(HQ_CANCEL);
    if(running && HQ_REFERENCED && !HQ_BUSY && !HQ_AUX &&
       !HQ_LOCK && !ReadBit(ESTOP) && CheckDoneXYZABC()==1 &&
       persist.UserData[TOOL_STATE_VAR]==T_IDLE && BeginTask())
    {
        if(!TestAndSet(&HQ_AUX,AuxCode215(200)))
        {
            taken=1;
            startTick=HQ_TICK;
            if(!HQ_BUSY && HQ_REFERENCED && !Cancelled())
                ok=TravelHQ(Z,0,4000,0,-1);
            if(!Release215(200)) ok=0;
        }
    }
    ClearBit(BIT_SPINDLE_RUN);
    if(taken)
    {
        printf("AUX194 Halt toma tick=%d\n",startTick);
        TraceAux214(ok ? "fin" : "fin cancelado","Halt");
    }
    if(running && !ok) printf("Halt: retirada Z no confirmada.\n");
    return 0;
}
