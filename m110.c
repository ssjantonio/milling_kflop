#include "KMotionDef.h"
#include "MySpindleDefs.h"
#include "KflopToKMotionCNCFunctions.c"

/* Sin HOME: Halt primero y ventana despues. PCRequest rechaza avisos
 * mientras el Halt siga pendiente. Ningun eje recibe orden. */
int SinHome(void)
{
    double start=Time_sec();
    HQ_HALT=1;
    if(JOB_ACTIVE) StopCoordinatedMotion();
    printf("M110 inhibido. Haga HOME.\n");
    while((HQ_HALT || HQ_MAIL || persist.UserData[PC_COMM_PERSIST]>0) &&
          Time_sec()-start<HQ_PC_S) WaitNextTimeSlice();
    /* La macro de Halt cambia la sesion. Dejarla terminar. */
    start=Time_sec();
    while(Time_sec()-start<0.5) WaitNextTimeSlice();
    MsgBox("M110 inhibido. Haga HOME.",MB_OK|MB_ICONEXCLAMATION);
    return 1;
}

int main(void)
{
    /* Hilo 4 compartido con HOME. Coordenadas absolutas originales.
     * Sin referencia valida no utilizar el cero de arranque como origen. */
    double start;
    if(HQ_REFERENCED!=1) return SinHome();
    if(!BeginAux()) return 1;
    if(HQ_REFERENCED!=1 || CheckDoneXYZABC()!=1) return FinishAux(0);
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
