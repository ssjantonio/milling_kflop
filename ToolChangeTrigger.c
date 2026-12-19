/* M6. Respetar UserData[9] como origen de T del perfil anterior.
 * El campo VAR=1 de la pantalla no demuestra que se actualice T en 9.
 * Confirmar ese contrato, el servicio residente y la sujecion fisica. */
#include "KMotionDef.h"
#include "MySpindleDefs.h"
#include "HQSpindle.h"
#include "KflopToKMotionCNCFunctions.c"

int RejectChange(void)
{
    ClearBit(BIT_SPINDLE_RUN);
    StopCoordinatedMotion();
    HQ_HALT=1;
    printf("M6 interrumpido. No reanudar sin revisar herramienta y offsets.\n");
    return 1;
}

int main(void)
{
    int tool=persist.UserData[TOOL_VAR],pulse;
    char message[80];
    double start;
    /* Exigir M5 previo. M6 no restaura RUN ni toca la salida 54. */
    if(ReadBit(BIT_SPINDLE_RUN) || DrawbarReleaseRequested() || !BeginTask() || HQ_AUX || persist.UserData[TOOL_STATE_VAR]!=T_IDLE ||
       tool<=0 || tool>9999) return RejectChange();
    if(tool==persist.UserData[LAST_TOOL_VAR]) return 0;
    if(!HQ_REFERENCED) return RejectChange();
    /* En el perfil de tres residentes no hay servicio de cambio.
     * No aplicar G43 ni mover Z si [193] no muestra actividad reciente. */
    pulse=HQ_ATC_TICK;
    start=Time_sec();
    while(HQ_ATC_TICK==pulse || CheckDoneXYZABC()==0)
    {
        if(HQ_ATC_TICK==pulse && Time_sec()-start>=HQ_WATCH)
        {
            printf("M6: sin servicio de cambio. MPG y RPM no realizan M6.\n");
            return RejectChange();
        }
        if(Cancelled() || Time_sec()-start>HQ_MOVE_S) return RejectChange();
        WaitNextTimeSlice();
    }
    if(ReadBit(BIT_SPINDLE_RUN) || DrawbarReleaseRequested() || CheckDoneXYZABC()!=1) return RejectChange();
    StopCoordinatedMotion();
    sprintf(message,"Cambiar herramienta #%d",tool);
    if(MsgBox(message,MB_ICONEXCLAMATION|MB_OKCANCEL)!=IDOK ||
       ReadBit(BIT_SPINDLE_RUN) || DrawbarReleaseRequested() || Cancelled() || persist.UserData[TOOL_VAR]!=tool) return RejectChange();
    if(!WaitStoppedM6()) return RejectChange();
    sprintf(message,"G43 H%d\n",tool);
    if(MDI(message) || ReadBit(BIT_SPINDLE_RUN) || DrawbarReleaseRequested() || Cancelled() || !HQ_REFERENCED || !TravelHQ(Z,-4064,2800,0,-1)) return RejectChange();
    if(ReadBit(BIT_SPINDLE_RUN) || DrawbarReleaseRequested() || persist.UserData[TOOL_STATE_VAR]!=T_IDLE || Cancelled()) return RejectChange();
    persist.UserData[TOOL_STATE_VAR]=T_START;
    start=Time_sec();
    while(persist.UserData[TOOL_STATE_VAR]!=T_IDLE)
    {
        if(Cancelled() || persist.UserData[TOOL_STATE_VAR]==T_ERROR ||
           Time_sec()-start>3*HQ_OPERATOR_S)
        {
            HQ_CANCEL=HQ_NEXT(HQ_CANCEL);
            persist.UserData[TOOL_STATE_VAR]=T_ERROR;
            return RejectChange();
        }
        WaitNextTimeSlice();
    }
    if(ReadBit(BIT_SPINDLE_RUN) || DrawbarReleaseRequested() || Cancelled() || persist.UserData[LAST_TOOL_VAR]!=tool) return RejectChange();
    if(JOB_ACTIVE) ResumeCoordinatedMotion();
    return 0;
}
