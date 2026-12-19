/* KFLOP 2.8.40. Caja manual. El encoder 7 mide el husillo, no el motor.
 * No confundir las 4096 cuentas del husillo con la escala de XYZ.
 * Sin permiso independiente verificado, M109 P0 no puede ordenar giro. */
#ifndef HQ_GEAR_H
#define HQ_GEAR_H
#define GEAR_PERMIT_BIT (-1)
#define GEAR_PERMIT_LEVEL 1
/* M109 P0. El segundo inicial de rampa esta incluido en los 3 s.
 * La escala del variador confirmada es 0..120 Hz para 0..10 V. */
#define M109_TEST_HZ 30.0
#define M109_SETTLE_S 3.0
#define M109_SAMPLE_S 1.0
#define M109_MIN_SAMPLES 2
#define M109_MIN_REVS 2.0
#define M109_MAX_TIME_S 7.0
#define M109_STABILITY 0.03
#define M109_TOLERANCE 0.12
#define GEAR_BASE_TOL M109_TOLERANCE
#define GEAR_TEST_V (VFD_REFERENCE_MAX*M109_TEST_HZ/120.0)
#define GEAR_APPLIED (-5) /* T3 aplico referencia fija, sin PID */
/* Techo de prueba. No modifica la banda de identificacion ni MAX_RPM. */
#define GEAR_MAX_TEST_RPM 1250.0
/* Parada observada en unos 15 s. Plazo de 20 s incluyendo el intervalo
 * de reposo. No es una espera fija ni supone parada por tiempo cumplido.
 * SPINDLE_FAIL informa de falla del variador. GearStill consulta encoder. */
#define GEAR_STOP_S 20.0
#define GEAR_IDLE_S 0.5
#define GEAR_CONFIRM_S 60.0
#define GEAR_PHASE 9
#define GEAR_CANCEL -12
#define GEAR_INHIBIT -13
#define GEAR_UNSTABLE -14
#define GEAR_NO_STOP -15
#define GEAR_PC_ERROR -16
/* [198] se usa como enlace entre HOME y el servicio de RPM.
 * 0 = sin prueba, -1 = preparar, -2 = listo, -3 = medir,
 * -4 = fallo. Un valor positivo son RPM medias x10 de la ultima medicion. */
#define GEAR_LINK persist.UserData[198]
#define GEAR_PREPARE -1
#define GEAR_ACK -2
#define GEAR_TEST -3
#define GEAR_FAULT -4

/* La exclusividad de ejecucion y el permiso fisico son independientes.
 * [182]=106 identifica solo el ciclo P0. [182]=1 sigue siendo HOME.
 * Solo T1/T2/T3 y la macro T6, sin ningun otro hilo temporal.
 * JOB_ACTIVE permanece visible para el resto del control. */
#ifdef CABECERA_433
extern int ThreadActive;
#endif
#ifdef HQ_SIMULADOR_PC
extern int ThreadActive,CurrentThread;
#endif
int GearWindow32(void)
{
    return HQ_BUSY==M109_T6 && (ThreadActive&254)==78 &&
        persist.UserData[0]==0 && !CS0_StoppingState && !ReadBit(56) &&
        !ReadBit(ESTOP) && !HQ_LOCK && !HQ_HALT && !HQ_AUX &&
        CheckDoneXYZABC()==1;
}

/* Permiso de hardware documentado por el integrador. No usar la salida
 * del tirante como si fuera un sensor de sujecion. */
int GearPermit(void)
{
#if GEAR_PERMIT_BIT < 0 || GEAR_PERMIT_BIT == DRAWBAR_BIT_ON || GEAR_PERMIT_BIT == SPINDLE_FAIL
    return 0;
#else
    return DrawbarClampCommanded() && ReadBit(GEAR_PERMIT_BIT)==GEAR_PERMIT_LEVEL;
#endif
}

/* Conservar codigos 1..5 de 2.6. El codigo 6 es I-H: 310 rpm a 60 Hz.
 * La base representa la velocidad nominal teorica a 120 Hz.
 * No interpolar una marcha
 * ausente ni escoger la mas cercana fuera de la banda de aceptacion. */
/* Rama positiva para preservar rechazo de NaN y evitar !(a<=b). */
int GearRPMInvalid(double value,double ceiling)
{
    if(fast_fabs(value)<=ceiling) return 0;
    return 1;
}
#define GEAR_COUNT 6
/* RPM de placa a 60 Hz. Codigo 6 conserva la incorporacion tardia de I-H.
 * M109 P0 calcula la escala de 10 V a 120 Hz. No eleva MAX_RPM. */
int GearBase(int code)
{
    static int placa[7]={0,95,175,450,850,1750,310};
    if(code<1 || code>GEAR_COUNT) return 0;
    return placa[code]*120/60;
}
int GearCode(double rpm)
{
    int i,code=0;
    for(i=1;i<=GEAR_COUNT;i++)
    {
        double nominal=GearBase(i)*M109_TEST_HZ/120.0;
        if(fast_fabs(rpm-nominal)<=GEAR_BASE_TOL*nominal)
        {
            if(code) return 0;
            code=i;
        }
    }
    return code;
}
char *GearName(int code)
{
    switch(code)
    {
    case 1: return "I-L";
    case 2: return "I-M";
    case 3: return "II-L";
    case 4: return "II-M";
    case 5: return "II-H";
    case 6: return "I-H";
    default: return "Sin identificar";
    }
}
#endif
