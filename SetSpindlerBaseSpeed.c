/* KFLOP 2.8.40. M109, hilo 6, VAR 0. Usar como orden aislada.
 * P0 requiere permiso de giro independiente. P positivo fija la base nominal a 120 Hz.
 * KMotionCNC entrega P como float y el numero M sin P como entero.
 * No enviar Q/R: el host compacta los parametros y no identifica la letra.
 * No mueve XYZ, no modifica los ceros ni inicia una referencia de ejes. */
#include "KMotionDef.h"
#include "MySpindleDefs.h"
#include "HQGear.h"
#ifdef HQ_SIMULADOR_PC
#define M109_SIM_T6
#endif
#include "HQSpindleFeedback.h"
#include "KflopToKMotionCNCFunctions.c"

/* El usuario puede cancelar cualquier dialogo. La seleccion solo se
 * publica despues de confirmar la marcha y verificar de nuevo el reposo. */
char *reason109;
int pcError109,withoutPermit32;

/* Mostrar el primer bloqueo concreto. Nunca limpiar marcas ajenas. */
char *Block109(void)
{
    if(CurrentThread!=6) return "Use T6 Exec/Wait, VAR 0.";
    if((ThreadActive&254)!=78) return "Requiere T1, T2, T3 y M109 en T6 solamente.";
    if(ReadBit(56) || CS0_StoppingState) return "Inhibicion 56 o parada en curso.";
    if(ReadBit(ESTOP)) return "Paro de emergencia activo.";
    if(HQ_LOCK) return "INIT bloqueado. Verifique el supervisor.";
    if(HQ_READY!=HQ_VERSION) return "INIT ausente o version incompatible. Revise UserData[180].";
    if(HQ_BUSY) return "HOME ocupado.";
    if(HQ_NOTICE) return "Aviso HOME pendiente.";
    if(HQ_HALT) return "Solicitud de Halt pendiente.";
    if(HQ_VFD_ERROR) return "Alarma de husillo pendiente.";
    if(ReadBit(FEEDHOLDBIT)) return "Feedhold activo.";
    if(ReadBit(BIT_SPINDLE_RUN)) return "RUN activo (62).";
    if(ReadBit(SPINDLE_FAIL)) return "Falla de variador (1039).";
    if(DrawbarReleaseRequested()) return "Orden de liberar activa (54).";
    if(!ENCODER7_CONFIG_OK) return "Configuracion del canal 7 incompatible.";
    if(!chan[SPINDLE_AXIS].Enable) return "Canal 7 deshabilitado.";
    if(persist.UserData[TOOL_STATE_VAR]!=T_IDLE) return "Cambio de herramienta ocupado. Revise UserData[8].";
    if(CheckDoneXYZABC()!=1) return "Revise ejes en movimiento o deshabilitados.";
    if(ReadBit(TOOL_CHANGE_BTN)) return "Pulsador de herramienta activo.";
    if(ReadBit(CYCLESTARTBIT)) return "Pulsador Cycle Start activo.";
    if(Cancelled()) return "Cancelacion o falta de pulso de INIT [181].";
    return 0;
}

int BaseReady(void)
{
    char *why=Block109();
    if(why) reason109=why;
    return !why;
}

/* Si InitAll posee brevemente el buzon, -2 significa que todavia no se
 * publico nada. Solo en ese caso se puede reintentar sin duplicar avisos. */
int Dialog109(char *msg,int flags)
{
    int answer=0,rc;
    double start=Time_sec();
    do
    {
        rc=PCRequest(PC_COMM_MSG,0,flags,0,msg,&answer);
        if(rc!=-2) break;
        WaitNextTimeSlice();
    } while(Time_sec()-start<0.2 && !Cancelled());
    if(rc)
    {
        pcError109=rc;
        reason109="Buzon PC no disponible. Revise consola, [100] y [190].";
        printf("M109 PC=%d cmd=%d buzon=%d\n",rc,persist.UserData[100],HQ_MAIL);
        return -1;
    }
    if(answer==2) reason109="Cancelado por el operador.";
    return answer;
}

/* Identificacion condicionada al permiso independiente de giro.
 * Reutilizar el protocolo de HOME y el lector PWM. El bloqueo compartido
 * mantiene fuera a HOME y M6. InitAll trata HQ_BUSY como ciclo de aceite.
 * El interprete puede esperar en MDI o programa. Solo T6 con la marca
 * exclusiva P0 y permiso independiente puede pedir la prueba. */
int homeGeneration,gearStage;
int GuardHome(void)
{
    if(Cancelled() || !GearWindow32() || CurrentThread!=6 || HQ_NOTICE || HQ_AUX ||
       !GearPermit() || persist.UserData[TOOL_STATE_VAR]!=T_IDLE ||
       (ReadBit(BIT_SPINDLE_RUN) && GEAR_LINK!=GEAR_TEST && GEAR_LINK!=GEAR_APPLIED))
        return GEAR_INHIBIT;
    return 0;
}
#include "HQGearHome.h"

int IdentifyBase(void)
{
    int rc;
    char notice[170];
    int i;
    d8why=gearStage=0;
    muestras109=estables109=0; vueltas109=0;
    printf("P0 D8/D14: %f V sin PID. II-H nominal=%f RPM, limite prueba=%f RPM.\n",GEAR_TEST_V,GearBase(5)*M109_TEST_HZ/120.0,GEAR_MAX_TEST_RPM);
    if(!GearPermit())
    {
        withoutPermit32=1;
        reason109="P0 inhibido. Sin permiso fisico de giro. Use M109 P manual.";
        return 1;
    }
    if(!BaseReady() || !GearPermit() ||
       HQ_AUX || GEAR_LINK<0 || TestAndSet(&HQ_BUSY,M109_T6)) return 1;
    homeGeneration=generation;
    gearSelected=0;
    gearAverage=0;
    HQ_HOME_TICK=HQ_NEXT(HQ_HOME_TICK);
    rc=GuardHome();
    if(!rc) rc=GearIdentify();
    if(!rc) rc=GuardHome();
    if(!rc && gearSelected && persist.UserData[0]==0 && !ReadBit(BIT_SPINDLE_RUN) && !HQ_HALT &&
       !HQ_VFD_ERROR && !ReadBit(SPINDLE_FAIL) && CheckDoneXYZABC()==1 &&
       chan[SPINDLE_AXIS].Enable && GearPermit())
    {
        HQ_FLOAT(SETTED_SPEEDVAR)=(float)GearBase(gearSelected);
        GEAR_LINK=(int)(gearAverage*10.0+0.5);
        sprintf(notice,"M109 - Marcha medida %s. Base guardada %d RPM.",GearName(gearSelected),GearBase(gearSelected));
    }
    else
    {
        if(!rc) rc=GEAR_INHIBIT;
        GEAR_LINK=0;
        sprintf(notice,"M109 - Prueba interrumpida (%d). Base sin cambios.",rc);
    }
    if(HQ_BUSY==M109_T6) HQ_BUSY=0;
    if(rc==HOME_SERVICE)
    {
        PrintD8();
        reason109="Error -8 de comunicacion T3/T6. Ver D8 en consola.";
    }
    if(rc==GEAR_UNSTABLE)
    {
        printf("D14.%d ventana=%d dt_s=%f retraso_s=%f\n",d14,d14n,d14dt,d14late);
        printf("D14 delta7=%f RPM=%f\n",d14delta,d14rpm);
        reason109="Medicion rechazada. Ver D14 en consola.";
    }
    for(i=0;i<muestras109;i++)
        printf("M109 ventana %d RPM=%f\n",i+1,rpm109[i]);
    printf("M109 estables=%d vueltas=%f\n",estables109,vueltas109);
    printf("%s\n",notice);
    if(!rc && !Cancelled() && !JOB_ACTIVE) MsgBox(notice,MB_OK|MB_ICONEXCLAMATION);
    return rc!=0;
}

/* M109 exige 0.5 s de muestras nuevas en reposo sin desplazamiento del
 * encoder. Reposo es |RPM| menor que 1. Una cuenta aislada reinicia
 * la ventana, nunca se ignora.
 * El plazo de 20 s incluye el frenado y la ventana. No acciona RUN. */
int Rest109(void)
{
    double start=Time_sec(),quiet=start,pos=chan[SPINDLE_AXIS].Position;
    while(Time_sec()-start<GEAR_STOP_S)
    {
        if(!BaseReady()) return 0;
        if(!FreshRPM())
        {
            if(!BaseReady()) return 0;
            if(rpmFault==RPM_OLD) reason109="Lector incompatible. Revise DisplaySpindleRPMEncoder " HQ_RELEASE ".";
            else if(rpmFault==RPM_CH_OFF) reason109="Canal 7 deshabilitado al leer RPM.";
            else if(rpmFault==RPM_INVALID) reason109="Muestra RPM invalida en [199] con pulso nuevo.";
            else if(rpmFault==RPM_STALE) reason109="Sin pulso nuevo en [192]. Revise hilo RPM y version.";
            else reason109="Lectura cancelada. Revise INIT y variador.";
            return 0;
        }
        if(!BaseReady()) return 0;
        if(Time_sec()-start>=GEAR_STOP_S) break;
        if(RPM_FUERA_REPOSO || pos!=chan[SPINDLE_AXIS].Position)
        {
            pos=chan[SPINDLE_AXIS].Position;
            quiet=Time_sec();
        }
        else if(Time_sec()-quiet>=GEAR_IDLE_S) return 1;
    }
    reason109="Sin reposo estable en 20 s. Revise el encoder y la parada.";
    return 0;
}

/* Bloquear las macros de ejes mientras se selecciona la base. No tomar
 * HQ_BUSY para la seleccion estatica: asi no se simula un HOME en INIT. */
int SetBase(void)
{
    int raw=persist.UserData[0],code=0,ok=0;
    float value=HQ_FLOAT(0);
    if(raw!=0 && value==0) {reason109="Parametro P incorrecto."; return 1;}
    if(raw==109 || !(value==0 || (BASE_RPM_OK(value))))
    {
        reason109="Use M109 P0 o P entre 190 y 3500 RPM. Revise VAR 0.";
        return 1;
    }
    if(!BeginTask())
    {
        reason109=Block109();
        if(!reason109) reason109="INIT sin pulso. Revise UserData[181].";
        return 1;
    }
    if(!BaseReady()) return 1;
    if(value==0) return IdentifyBase();
    if(TestAndSet(&HQ_AUX,AuxCode215(100))) { reason109="Macro ocupada. Revise UserData[194]."; return 1; }
    TraceAux214("toma","M109");
    reason109="Sin muestras RPM nuevas. Revise DisplaySpindleRPMEncoder.c y [192].";
    if(Rest109())
    {
        /* No cambiar la consigna S. Exigir muestras actuales y medio
         * segundo sin cambio de posicion antes de publicar la nueva base. */
        if(value>0) reason109="Reposo sin confirmar o parametro modificado.";
        if(value>0 && BaseReady() &&
           Own215(100) && persist.UserData[0]==raw)
        {
            HQ_FLOAT(SETTED_SPEEDVAR)=value;
            ok=1;
            printf("Escala nominal a 10 V: %f RPM. Sin orden RUN.\n",value);
            printf("M109 base guardada=%f RPM. Seleccion=%d\n",value,code);
        }
    }
    /* Conservar el motivo de Rest109 incluso si [199] tiene datos viejos. */
    if(!Release215(100)) { reason109="Reserva M109 alterada. Revisar [194]."; return 1; }
    TraceAux214(ok ? "fin" : "fin cancelado","M109");
    return !ok;
}

int main(void)
{
    char msg[180];
    reason109="Identificacion inhibida o cancelada.";
    pcError109=withoutPermit32=0;
    printf("M109 v" HQ_RELEASE "-S1 inicio VAR0=%d INIT=%d tick=%d RPMtick=%d\n",
        persist.UserData[0],HQ_READY,HQ_TICK,HQ_RPM_TICK);
    if(!SetBase())
    {
        float base=HQ_FLOAT(SETTED_SPEEDVAR);
        /* No conservar una consigna incompatible tras cambiar de escala. */
        if(HQ_FLOAT(SPEEDVAR)!=0 && !AcceptS32(HQ_FLOAT(SPEEDVAR),base))
        {
            HQ_FLOAT(SPEEDVAR)=0;
            printf("M109: S anterior incompatible descartada. Indique una S nueva.\n");
        }
        printf("M109 base=%f. S permitida %f a %f RPM.\n",base,MinS32(base),MaxS32(base));
        return 0;
    }
    sprintf(msg,"M109 v" HQ_RELEASE " - Base sin cambios.\n%s",reason109);
    printf("%s\n",msg);
    /* Detener antes del aviso. No esperar por un dialogo si hubo una
     * falla de comunicacion ni interferir con otro mensaje o emergencia. */
    if(JOB_ACTIVE || persist.UserData[0]==0)
    {
        StopCoordinatedMotion();
        /* En equipo sin permiso no se ofrece autorizar el giro.
         * Aviso informativo durante la espera del interprete. Cualquier
         * respuesta termina por HALT, sin giro ni cambio de base. */
        if(withoutPermit32 && !HQ_AUX && !HQ_BUSY && !HQ_LOCK && !HQ_HALT &&
           !ReadBit(ESTOP) && !ReadBit(BIT_SPINDLE_RUN) && !HQ_MAIL &&
           persist.UserData[100]==0)
        {
            HQ_FLOAT(SPEEDVAR)=0;
            if(Dialog109("M109 P0 SIN GIRO. Falta permiso fisico.\nEsta la herramienta instalada y sujeta?\nAceptar confirma y muestra las bases manuales. Cancelar si hay duda.\nNo se reanuda el programa.",MB_OKCANCEL|MB_ICONEXCLAMATION|0x100)==IDOK)
                Dialog109("SIN GIRO. Base sin cambios.\nM109 P manual segun marcha verificada:\nI-L 190, I-M 350, I-H 620\nII-L 900, II-M 1700, II-H 3500.\nPrograma detenido.",MB_OK|MB_ICONEXCLAMATION);
        }
        HQ_HALT=1;
    }
    if(persist.UserData[0]!=0 && !pcError109 && !ReadBit(BIT_SPINDLE_RUN) && !HQ_LOCK && !ReadBit(ESTOP) && !HQ_BUSY &&
       !HQ_NOTICE && !HQ_AUX && !HQ_HALT && HQ_READY==HQ_VERSION &&
       persist.UserData[100]==0 && !HQ_MAIL)
        Dialog109(msg,MB_OK|MB_ICONEXCLAMATION);
    return 1;
}

