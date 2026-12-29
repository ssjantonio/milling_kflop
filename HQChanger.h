/* Servicio comun. Usar solo una variante: manual o semiautomatica.
 * Secuencia del mando 54 corregida a 0-1-0. Se conserva el paso de
 * 500 cuentas entre posiciones del carrusel original. Comprobar en banco
 * el numero de posiciones antes de habilitar la variante semiautomatica. */
#ifndef HQ_CHANGER
#define HQ_CHANGER
#include "HQReference.h"
#include "KflopToKMotionCNCFunctions.c"
#define HQ_POCKETS 10
#define HQ_TOOL_STEP 500.0
#define CH_STATE persist.UserData[TOOL_STATE_VAR]
#define CH_LAST persist.UserData[LAST_TOOL_VAR]
#define CH_TOOL persist.UserData[TOOL_VAR]
#define CH_ATC persist.UserData[ATC_TOOL]

/* No restaurar auxiliares ni reanudar ante una operacion incompleta. */
void ChangerFail(void)
{
    ClearBit(SPINDLECW_BIT);
    ClearBit(BIT_SOLUBLE_ON);
    ClearBit(BIT_AIR_ON);
    if(chan[AXIS_ATC].Enable && CheckDone(AXIS_ATC)==0) StopAxisHQ(AXIS_ATC);
    CH_STATE=T_ERROR;
    HQ_HALT=1;
    StopCoordinatedMotion();
    printf("Cambio interrumpido. Revisar herramienta y posicion antes de recuperar.\n");
}

/* El servicio solo espera mandos humanos con RUN quitado. El estado de
 * una orden de salida no acredita sujecion mecanica.
 * Girar el husillo a mano para alinear la herramienta no cancela la
 * espera. El reposo para soltar lo exige el boton en T1. */
int WaitDrawbar(int level,int tool)
{
    int pulse=HQ_RPM_TICK;
    double start=Time_sec(),sample=start;
    while(Time_sec()-start<HQ_OPERATOR_S)
    {
        if(Cancelled() || CH_STATE!=T_WAIT_ON || CH_TOOL!=tool ||
           ReadBit(SPINDLECW_BIT) || ReadBit(SPINDLE_FAIL) ||
           !RPM_TAGGED(HQ_RPM_TICK) || !chan[SPINDLE_AXIS].Enable || RPM_WORD_INVALID(RPM_RAW)) return 0;
        if(pulse!=HQ_RPM_TICK) { pulse=HQ_RPM_TICK; sample=Time_sec(); }
        if(Time_sec()-sample>=HQ_RPM_S) return 0;
        if(ReadBit(DRAWBAR_BIT_ON)==level) return 1;
        WaitNextTimeSlice();
    }
    return 0;
}

int SelectSlot(int tool)
{
    if(tool<1 || tool>HQ_POCKETS) return 0;
    if(!TravelHQ(AXIS_ATC,(tool-1)*HQ_TOOL_STEP,400,0,-1)) return 0;
    CH_ATC=tool;
    return 1;
}

int ChangeOne(int semi)
{
    int tool=CH_TOOL;
    int coolant=ReadBit(BIT_SOLUBLE_ON),air=ReadBit(BIT_AIR_ON);
    if(tool<=0 || (semi && (tool>HQ_POCKETS || CH_LAST<1 || CH_LAST>HQ_POCKETS))) return 0;
    if(!HQ_REFERENCED) return 0;
    if(DrawbarReleaseRequested() || ReadBit(SPINDLECW_BIT) || !BeginTask() || HQ_AUX || CheckDoneXYZABC()!=1) return 0;
    ClearBit(SPINDLECW_BIT);
    ClearBit(BIT_SOLUBLE_ON);
    ClearBit(BIT_AIR_ON);
    if(!WaitStoppedM6()) return 0;
    if(!semi)
    {
        /* Solo Z, en coordenadas de maquina. Comprobar la llegada: una
         * orden ignorada no debe tomarse por retirada correcta. */
        if(!TravelHQ(Z,0,2800,0,-1) || fast_fabs(chan[Z].Position)>160) return 0;
    }
    if(!WaitAxisHQ(Z,-1)) return 0;
    if(semi && CH_ATC!=CH_LAST && !SelectSlot(CH_LAST)) return 0;
    if(DrawbarReleaseRequested() || Cancelled() || CH_STATE!=T_START || CH_TOOL!=tool) return 0;
    CH_STATE=T_WAIT_ON;
    if(!WaitDrawbar(DRAWBAR_RELEASE_COMMAND,tool)) return 0;
    if(semi)
    {
        if(MsgBox("Presione OK para continuar",MB_OK|MB_ICONEXCLAMATION)!=IDOK) return 0;
        if(Cancelled() || DrawbarClampCommanded() || CH_STATE!=T_WAIT_ON || !SelectSlot(tool)) return 0;
    }
    if(!WaitDrawbar(DRAWBAR_CLAMP_COMMAND,tool)) return 0;
    CH_STATE=T_WAIT_MOVE;
    if(semi)
    {
        ClearBit(ATC_BIT_ON);
        if(!SpinDelay(2.0)) return 0;
    }
    /* El retorno de la orden a cero no verifica el cierre del tirante.
     * Cancelar por defecto. La confirmacion permite reanudar el programa,
     * que puede ordenar movimiento o giro en el bloque siguiente. */
    if(DrawbarReleaseRequested() || ReadBit(SPINDLECW_BIT) || Cancelled()) return 0;
    if(MsgBox("Verifique herramienta instalada y sujeta. Retire las manos y cierre resguardos. Aceptar permite reanudar el programa. Puede haber movimiento o giro.",
              MB_OKCANCEL|MB_ICONEXCLAMATION|0x100)!=IDOK) return 0;
    if(!FreshRPM() || Cancelled() || CheckDoneXYZABC()!=1 || DrawbarReleaseRequested() ||
       ReadBit(SPINDLECW_BIT) || RPM_FUERA_REPOSO || !chan[SPINDLE_AXIS].Enable ||
       CH_TOOL!=tool || CH_STATE!=T_WAIT_MOVE || ReadBit(SPINDLE_FAIL)) return 0;
    CH_LAST=tool;
    if(coolant) SetBit(BIT_SOLUBLE_ON);
    if(air) SetBit(BIT_AIR_ON);
    return 1;
}

/* El pulso identifica un servicio vivo en reposo. Un error permanece
 * visible, no se borra automaticamente ni se toma por fin correcto. */
int ChangerLoop(int semi)
{
    int ok;
    for(;;)
    {
        WaitNextTimeSlice();
        HQ_ATC_TICK=HQ_NEXT(HQ_ATC_TICK);
        if(CH_STATE!=T_START && CH_STATE!=T_HOME) continue;
        if(CH_STATE==T_HOME)
            ok=BeginTask() && !HQ_AUX && !ReadBit(SPINDLECW_BIT) && ReferenceATC();
        else ok=ChangeOne(semi);
        if(ok && !Cancelled()) CH_STATE=T_IDLE;
        else ChangerFail();
    }
}
#endif
