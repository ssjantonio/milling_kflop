#include "KMotionDef.h"
#include "MySpindleDefs.h"
#include "HQMotion.h"

int main(void)
{
    /* Hilo 4 compartido con HOME. Coordenadas absolutas originales.
     * Sin referencia valida no utilizar el cero de arranque como origen. */
    double start;
    if(!BeginAux()) return 1;
    if(!HQ_REFERENCED || CheckDoneXYZABC()!=1) return FinishAux(0);
    if(!TravelHQ(Z,0,4000,0,-1)) return FinishAux(0);
    if(Cancelled() || CheckDoneXYZABC()!=1) return FinishAux(0);
    MoveAtVel(X,203.2*XY_MM,4000);
    if(!Cancelled()) MoveAtVel(Y,139.7*XY_MM,4000);
    start=Time_sec();
    while(CheckDoneXYZABC()==0 && !Cancelled() && Time_sec()-start<HQ_MOVE_S)
        WaitNextTimeSlice();
    if(Cancelled() || CheckDoneXYZABC()!=1)
    {
        if(chan[X].Enable) Jog(X,0);
        if(chan[Y].Enable) Jog(Y,0);
        StopAxisHQ(X);
        StopAxisHQ(Y);
        return FinishAux(0);
    }
    return FinishAux(1);
}
