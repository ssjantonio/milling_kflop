/* KFLOP 2.8.40. Definiciones comunes. No mezclar cabeceras de otras versiones.
 * Cada archivo de entrada se compila por separado contra KMotionDef.h. */
#ifndef HQ_HOME_V2
#define HQ_HOME_V2
#define X 0
#define Y 1
#define Z 2
#define A 3

/* Entradas Konnect y pulsos de indice locales, segun el cableado original. */
#define BIT_HOME_X 1024
#define BIT_HOME_Y 1028
#define BIT_HOME_Z 1026
#define INDX_X 16
#define INDX_Y 18
#define INDX_Z 17
#define RUN_SOLUBLE 1032
#define LAMP_ON 1033
#define ESTOP 1034
#define TOOL_CHANGE_BTN 1035
#define RUN_CONVEYOR 1036
#define CYCLESTARTBIT 1037
#define FEEDHOLDBIT 1038

/* Salidas. No utilizar la salida 56 como solicitud de rearme. Confirmar con el esquema electrico.
 * El bit 53 tambien se usa para ATC en el proyecto anterior. No reasignar. */
#define BIT_CONVEYOR_ON 48
#define BIT_SOLUBLE_ON 49
#define BIT_ACEITE_ON 50
#define BIT_VALVULA_SOLUBLE_ON 53
/* M115 energiza el piston. M116 quita presion y el resorte sujeta.
 * Leer esta salida solo informa el mando, nunca la retencion fisica. */
#define DRAWBAR_BIT_ON 54
#define DRAWBAR_RELEASE_COMMAND 1
#define DRAWBAR_CLAMP_COMMAND 0
/* Probar el nivel de mando directamente, sin negar una comparacion.
 * Esto no verifica presencia de herramienta ni fuerza de retencion. */
#define DrawbarClampCommanded() (ReadBit(DRAWBAR_BIT_ON)==DRAWBAR_CLAMP_COMMAND)
#define DrawbarReleaseRequested() (ReadBit(DRAWBAR_BIT_ON)!=DRAWBAR_CLAMP_COMMAND)
#define DRAWBAR_QUIET_S 0.50
/* Cuentas del canal 7 admitidas durante el reposo para soltar, medidas
 * desde que empezo. 20 son 1.8 grados: tolera parpadeo y el toque de la
 * mano. |RPM| < 1 se sigue exigiendo. */
#define DRAWBAR_QUIET_CNT 20
#define DRAWBAR_ALARM 11
/* Salida reservada 56. Sin uso en el rearme. */
#define BIT_LAMPARA 57
#define LED_RUNNING 61
#define BIT_SPINDLE_RUN 62
#define BIT_SPINDLE_FWD 63
#define TOOL_STATE_VAR 8
enum {T_IDLE,T_START,T_WAIT_UNCLAMP,T_WAIT_MOVE,T_WAIT_CLAMP,T_WAIT_ON,T_WAIT_OFF,T_WAIT_HOME,T_WAIT_HOME_END, T_MOVE_FROM_HOME,T_WAIT_Z_UNCLAMP,T_WAIT_Z_CLAMP,T_INIT,T_WAIT_INIT, T_POS_TOOL, T_HOME, T_END};
#define DBTIME 300       /* muestras estables del ciclo de InitAll */
#define SMALL_ERR 5      /* umbral de error del anti-dither original */
#define LONG_TIME 0.5    /* espera antes de reducir P e I en reposo */

/* Reservar estos indices en KMotionCNC y en todos los hilos externos.
 * Solo InitAll escribe permiso, pulso y bloqueo. HomeAll escribe solicitud,
 * resultado y pulso de Home. El resultado indica la ultima ejecucion. */
#define HQ_READY persist.UserData[180]
#define HQ_TICK (*(volatile int *)&persist.UserData[181])
#define HQ_BUSY persist.UserData[182]
#define HQ_RESULT persist.UserData[183]
#define HQ_LOCK persist.UserData[184]
#define HQ_HOME_TICK persist.UserData[185]
/* Buzon de un resultado. HomeAll publica 1 tras preparar los datos.
 * InitAll pasa a 2 al enviar y vuelve a 0 al recibir respuesta del PC.
 * Un segundo homing no debe cambiar un aviso pendiente o abierto. */
#define HQ_NOTICE persist.UserData[186]
#define HQ_AXIS persist.UserData[187]    /* -1 global o canal 0..2 */
#define HQ_PHASE persist.UserData[188]   /* estado del eje o HQ_PARK */
#define HQ_ELAPSED persist.UserData[189] /* duracion total en decimas */
/* T4 inicia con HELLO antes del primer Jog. Solo durante HOME activo:
 * [187] sesion de T4 y [188] peticion negativa, respuesta positiva.
 * 390 saludo, 391 X, 392 Y, 393 Z. Durante Zero solo T1 publica
 * -401/-402/-403. El protocolo anterior no valida este saludo.
 * T4 restaura el uso normal de ambas palabras al terminar. */
#define Z38_PHASE (*(volatile int *)&persist.UserData[188])
#define Z38_EPOCH (*(volatile int *)&persist.UserData[187])
#define Z38_HELLO 390
#define Z38_X 391
#define Z38_FAIL 399
#define ZERO_ACTIVO39(a) (-401-(a))
/* Plazo adicionalmente acotado desde la primera observacion de T4
 * dentro de Zero. No modifica los 0.5 s de vigilancia del enlace. */
#define ZERO_VENTANA39 0.010
#define HQ_PARK 8
#define HQ_MSG_WORD (MAX_GATHER_DATA*2-50)
/* Rotulo de la entrega. El protocolo interno se conserva por separado. */
/* Relevo de T1 observado por T2. No guardar permisos en Flash.
 * 150 solicitud T1, 151 calificacion T2, 152 respuesta viva T2,
 * 153 version inicializada T1, 154 ultima decision de arranque. */
#define W_VERSION 2835035
#define W_REQUEST (*(volatile int *)&persist.UserData[150])
#define W_STATE (*(volatile int *)&persist.UserData[151])
#define W_REPLY (*(volatile int *)&persist.UserData[152])
#define W_BUILD (*(volatile int *)&persist.UserData[153])
#define W_RESULT (*(volatile int *)&persist.UserData[154])
#define HQ_RELEASE "2.8.40"
#define HQ_VERSION 21804
#define HQ_WATCH 0.5      /* segundos sin progreso del otro hilo */
#define HQ_PC_WAIT 2.0    /* avisar si el PC no confirma, sin bloquear */
#define HQ_STOP_WAIT 3.0  /* plazo de frenado, validar con la maquina */
#define HQ_PARK_WAIT 30.0 /* plazo del movimiento final XY */

/* Resultado global. Solo HOME_OK acredita la secuencia completa. */
#define HOME_RUNNING 1
#define HOME_OK 2
#define HOME_ABORT -1
#define HOME_ESTOP -2
#define HOME_DISABLED -3
#define HOME_TIMEOUT -4
#define HOME_TRAVEL -5
#define HOME_LIMIT -6
#define HOME_CONFIG -7
#define HOME_SERVICE -8
#define HOME_BUSY -9
#define HOME_STATE -10
#define HOME_STOP_FAIL -11

/* Fases por eje. Un fallo se propaga al coordinador y nunca llega a ST_END. */
enum { ST_IDLE, ST_LIMIT, ST_BRAKE, ST_RELEASE, ST_SETTLE,
       ST_INDEX, ST_INDEX_STOP, ST_END };

/* CONFIGURACION OBLIGATORIA EN HomeAll.c
 * Las tres distancias y los tres tiempos por eje deben ser positivos.
 * Medir con margen para frenado y latencia. Cero impide iniciar la rutina.
 * El orden XYZ simultaneo se conserva. Activar solo si Z despeja la pieza. */
#define HQ_Z_FIRST 0
typedef struct {
    int dir, sensor, index, opposite;
    double speed, slow;
    /* Registro de usuario. El signo de movimiento se define en dir. */
    int confirmed;
    double countsMM, strokeMM, parkMM;
    double seekMM, releaseMM, indexMM;
    /* Umbrales internos derivados antes de mover. Nunca editar en cuentas. */
    double seekMax, releaseMax, indexMax;
    double seekSec, releaseSec, indexSec; /* segundos, con frenado */
} HomeConfig;

/* Contexto local. Las posiciones se registran antes de cambiar el cero.
 * El campo valid contiene bits 1=contacto, 2=liberacion, 4=indice, 8=paro. */
typedef struct {
    int phase, saved, options, armed, valid;
    double seekTime, releaseTime, indexTime; /* segundos, incluido frenado */
    double start, origin, command, touch, release, mark, stopped, peak;
} HomeTrace;

/* Protocolo interno. Reservar estos indices para todos los hilos.
 * 190 arbitraje del buzon PC, 191 generacion de cancelacion,
 * 192 pulso del lector RPM, 193 pulso del cambiador, 194 macro de ejes,
 * 195 solicitud de Halt, 196 validez de referencia XYZ, 197 aviso VFD. */
#define HQ_MAIL persist.UserData[190]
#define HQ_CANCEL persist.UserData[191]
/* [192] es la firma del lector y su secuencia. El rango reservado
 * queda por encima del maximo del contador HQ_NEXT de las ediciones viejas.
 * Un valor de Flash, aunque tenga firma, NO es una lectura reciente.
 * El productor publica [199] y despues avanza [192]. Un solo productor. */
/* 2.8.40. Ultima muestra del PID normal. Solo escribe el lector.
 * Confirmar reserva [170..179] en el perfil y macros externas.
 * Poner PWM_CAPTURE en 0 en una copia de banco si existe un conflicto:
 * se mantiene el diagnostico de consola sin tocar esas posiciones.
 * Nunca usar este bloque como permiso ni como realimentacion de control. */
#define PWM_CAPTURE 1
#define PWM_DIAG_WORD(n) (*(volatile int *)&persist.UserData[n])
#define HQ_RPM_TICK (*(volatile int *)&persist.UserData[192])
#define RPM_FIRST 1640000000
#define RPM_LAST 1640999999
#define RPM_TAGGED(n) ((n)>=RPM_FIRST && (n)<=RPM_LAST)
#define RPM_ADVANCE(n) ((n)>=RPM_FIRST && (n)<RPM_LAST ? (n)+1 : RPM_FIRST)
#define RPM_VALUE (*(volatile float *)&persist.UserData[199])
/* Una muestra en UserData es una palabra IEEE 754 binary32.
 * Leer la palabra una sola vez y quitar el signo para la comprobacion.
 * El orden de magnitud es creciente en los 31 bits restantes.
 * 0x47c35000 representa 100000.0f. Los dos ceros pasan. Inf y NaN
 * quedan por encima. Es el filtro numerico previo, NO un limite de giro.
 * Un pulso vivo y compatible sigue siendo obligatorio. */
#define RPM_RAW (*(volatile int *)&persist.UserData[199])
/* Usar > directamente en las ramas de fallo. TCC67 4.33 puede
 * emitir la misma rama para !(x<=y) y x<=y. No negar esta macro. */
#define RPM_WORD_INVALID(w) (((w) & 0x7fffffff) > 0x47c35000)
/* Reposo: |RPM| menor que 1. Un resto IEEE diminuto no es giro.
 * NaN e Inf no acreditan reposo. Solo T3 escribe [199].
 * En ramas de fallo usar RPM_FUERA_REPOSO, sin negar la comparacion. */
#define RPM_REST_LIMIT 1.0
#define RPM_FUERA_REPOSO (RPM_WORD_INVALID(RPM_RAW) || fast_fabs((double)RPM_VALUE)>=RPM_REST_LIMIT)
#define RPM_EN_REPOSO (RPM_WORD_INVALID(RPM_RAW)==0 && fast_fabs((double)RPM_VALUE)<RPM_REST_LIMIT)
#define RPM_STALE 3
#define RPM_OLD 12
/* Reservar el 13 para una alarma antigua con causa ambigua.
 * En 2.7.6 se comunica la rama exacta y la fase de SpindleCommand.
 * No se ocupan posiciones adicionales de UserData. */
#define RPM_BAD 13
#define RPM_CH_OFF 17
#define RPM_INVALID 18
#define RPM_CH_OFF_WAIT 19
#define RPM_INVALID_WAIT 20
#define RPM_ABORT 14
#define RPM_DRIVE 15
#define RPM_NO_INIT 21
#define RPM_START_RUN 22
#define RPM_ENCODER_CFG 23
/* Canal dedicado exclusivamente a lectura. No rehabilitar una salida
 * que se haya reasignado externamente desde la configuracion inicial. */
#define ENCODER7_CONFIG_OK (chan[7].InputMode==ENCODER_MODE && chan[7].InputChan0==7 && chan[7].OutputMode==NO_OUTPUT_MODE && chan[7].InputGain0==1.0)
/* Base nominal a 10 V. MAX_RPM sigue limitando las ordenes S. */
#define BASE_MAX_36 3000
#define BASE_RPM_OK(x) ((x)>=190 && (x)<=BASE_MAX_36)
#define HQ_ATC_TICK persist.UserData[193]
#define HQ_AUX persist.UserData[194]
#define HQ_HALT persist.UserData[195]
#define HQ_REFERENCED persist.UserData[196]
#define HQ_VFD_ERROR persist.UserData[197]
/* Pantalla Custom. Solo T2 publica estos bits e indices.
 * 108..112 son punteros de gather para DROLabel; no son consignas.
 * KMotionCNC 5.3.5 no lee bien los bits desde 1056. 168..183 son la mitad
 * alta de VirtualBits, libre sin placa KStep. Escribir solo esos 16 bits:
 * la mitad baja contiene las salidas 48..63. */
#define SCR_BITS_OUT (((volatile short *)&VirtualBits)[1])
#define SCR_BIT_INIT 168
#define SCR_BIT_REF 169
#define SCR_BIT_PARK 170
#define SCR_BIT_HOME 171
#define SCR_BIT_STOP 172
#define SCR_BIT_SPIN 173
#define SCR_BIT_AXES 174
#define SCR_BIT_EJE4 175 /* cuarto eje encendido */
#define SCR_BIT_ALARM 176
#define SCR_BIT_READY 177
#define SCR_BIT_MPG 178
#define SCR_BIT_BRAKE 179
#define SCR_BIT_UNVER 180
#define SCR_BIT_TOOL 181
#define SCR_BIT_JOB 182
#define SCR_BIT_LIVE 183
#define SCR_VAR_RPM 108
#define SCR_VAR_S 109
#define SCR_VAR_BASE 110
#define SCR_VAR_ALARM 111
#define SCR_VAR_SPIN 112
#define SCR_WORD_RPM (MAX_GATHER_DATA*2-400)
#define SCR_WORD_S (MAX_GATHER_DATA*2-380)
#define SCR_WORD_BASE (MAX_GATHER_DATA*2-360)
#define SCR_WORD_ALARM (MAX_GATHER_DATA*2-340)
#define SCR_WORD_SPIN (MAX_GATHER_DATA*2-320)
#define HQ_NEXT(x) (((x)&0x3fffffff)+1)
#define T_ERROR 100
#define AXIS_ATC 4
#define SPINDLE_AXIS 7
#define BIT_AIR_ON 55
#define SPINDLECW_BIT 62
#define SPINDLECCW_BIT 63
#define SPINDLE_FAIL 1039
#define ATC_BIT_HOME 1042
#define ATC_BIT_ON 53
#define BIT_CENTER 1031
#define BIT_Z_SENSOR 1030
#define BIT_HOME_A 1040
#define INDX_A 19
/* Cuarto eje. INIT arranca con A apagado. El boton de pantalla pone a 1 el
 * bit virtual A_BOTON, T2 lo valida y T1 consume A_CAMBIO. Apagado, la letra
 * A del codigo G usa A_VIRTUAL, canal sin encoder ni salida. T2 para el
 * trabajo si lo mueve. */
#define A_BOTON 1120
#define A_CAMBIO 1121
#define A_VIRTUAL 6
#define SP_INDEX_BIT 23
#define TOOL_VAR 9
#define LAST_TOOL_VAR 7
#define ATC_TOOL 6
#define SPEEDVAR 97
#define STATEVAR 98
#define SETTED_SPEEDVAR 99
#define VAR_RPM 199
#define TMP 10
#define XY_MM 320.0
#define Z_MM 160.0
#define MAX_RPM 3000
/* La base de placa a 120 Hz tambien limita S. No sustituye el limite
 * mecanico admisible de la herramienta y del conjunto de transmision.
 * 3000 RPM es el fondo de escala de II-H a 10 V / 120 Hz. */
/* Alarma operativa 24: consigna fuera de la ventana de la marcha. */
#define RPM_OVER_BASE 24
#define M109_T6 106
#define M109_RESERVED(x) ((x)==105 || (x)==M109_T6)
#define VFD_REFERENCE_MAX 10.0
#define CNTS_PER_REV 4096
#define OFFSET_HOME_ATC 264
#define KP_SP 2.04
#define KI_SP 0.45
#define KD_SP 0.9
#define DT_SP 0.015
#define HIGH_BIT 59
#define LOW_BIT 60
/* Salidas 59 y 60. La tension se calcula en voltios y el tiempo en s.
 * RC solo estima el rizado en el diagnostico. No hay lectura analogica. */
#define PWM_VCC 12.15
#define PWM_R 120.0
#define PWM_C 0.001
/* Calibracion de borne S750: Vref 1.92 V produjo 2.45 V medidos.
 * Hasta PWM_CAL_KNEE: PWM_HW = Vterminal * PWM_CAL_VREF / PWM_CAL_METER.
 * Encima el borne queda por debajo del PWM interno. S2650 pidio ~9.09 V
 * de PWM, ciclo 75 %, y midio 8.64 V con ~2650 RPM. Con 59 fijo y 60
 * apagado el borne llega a 10 V, PWM interno = PWM_VCC. M109 P0 sigue
 * en 2.50 V, dentro del tramo calibrado. */
#define PWM_CAL_VREF 1.92
#define PWM_CAL_METER 2.45
#define PWM_CAL_KNEE 7.50
#define PWM_CAL_MID_V 8.64
#define PWM_CAL_MID_HW 9.09
/* Rampa de consigna interna. El PID regula desde el primer ciclo de RUN. */
#define PWM_RAMP_RPM_S 600.0
/* Media de 10 muestras de DT_SP. Solo entra al PID. [199] sigue crudo. */
#define PWM_PID_N 10
#define HQ_FLOAT(n) (*(float *)&persist.UserData[n])
/* Tiempos de vigilancia en segundos. Revisar en banco segun la mecanica.
 * Un timeout no garantiza distancia de frenado ni sustituye un limite. */
#define HQ_MOVE_S 60.0
#define HQ_ATC_S 60.0
#define HQ_OPERATOR_S 300.0
#define HQ_PC_S 10.0
#define HQ_RPM_S 0.5
#endif
