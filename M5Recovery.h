/* M5 2.8.40. Solo lo incluyen T7 y el lector T3.
 * [145..147] argumentos de la accion. [148] pulso, [149] sesion.
 * El pulso es de un solo uso. T3 descarta solicitudes al arrancar.
 * No usar estas palabras como permisos ni como variables externas. */
#ifndef M5_RECOVERY_H
#define M5_RECOVERY_H
#ifdef CABECERA_433
extern int ThreadActive;
#endif
#ifdef HQ_SIMULADOR_PC
extern int ThreadActive,CurrentThread;
#endif
#define M5_REQUEST (*(volatile int *)&persist.UserData[148])
#define M5_SESSION (*(volatile int *)&persist.UserData[149])

/* No deducir reposo de RUN=0. Confirmar canal, posicion y muestras.
 * El estado JOB se comprueba aparte porque MDI puede mantenerlo activo
 * mientras Exec/Wait espera la salida de T7.
 * TCC67 ignora ! ante una comparacion simple. No negar aqui las macros
 * de sujecion ni de RPM: usar la comparacion directa. */
int M5Idle31(void)
{
    return M109_RESERVED(HQ_AUX) && HQ_READY==HQ_VERSION && !HQ_LOCK &&
        !HQ_BUSY && !HQ_NOTICE && !HQ_MAIL && !HQ_HALT && !HQ_VFD_ERROR &&
        !persist.UserData[100] && persist.UserData[198]>=0 &&
        persist.UserData[TOOL_STATE_VAR]==T_IDLE && !CS0_StoppingState &&
        !ReadBit(ESTOP) && !ReadBit(56) && !ReadBit(SPINDLE_FAIL) &&
        !ReadBit(BIT_SPINDLE_RUN) && !ReadBit(BIT_AIR_ON) &&
        !ReadBit(FEEDHOLDBIT) && !ReadBit(CYCLESTARTBIT) &&
        DrawbarClampCommanded() && !ReadBit(TOOL_CHANGE_BTN) &&
        chan[7].Enable && ENCODER7_CONFIG_OK && RPM_WORD_INVALID(RPM_RAW)==0 &&
        RPM_EN_REPOSO && CheckDoneXYZABC()==1;
}
#endif
