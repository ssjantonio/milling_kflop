/* 2.8.40. Hilo 2, volante del usuario. Sensor en canal 5.
 * Conservar las escalas del original, incluida Z fija a 2. Cada entrada
 * de mando se interpreta activa en alto. Sin acceso al buzon de PC.
 * Incluye observacion pasiva de XYZ y A para la recarga de T1.
 * No habilitar ni poner a cero ejes desde este servicio.
 * Sin HOME, frena XYZ si la consigna va al cero local.
 * Para el trabajo si el codigo G mueve A con el cuarto eje apagado.
 * Publica bits 168..183 y textos de pantalla. Solo informa. */
#include "KMotionDef.h"
#include "MySpindleDefs.h"
#define MPG_INPUT_AXIS 5
#define TAU 0.08
/* Sin pulsos durante este tiempo se olvida lo que falte y el eje frena.
 * Son 5 TAU: un clic aislado ya recorrio mas del 99 por ciento. */
#define FINAL_TIME 0.4
/* 1051 es el paro del mando: 0 = paro activo, 1 = libre. */
#define MPG_STOP 1051
#define SELECTX 1053
#define SELECTY 1049
#define SELECTZ 1050
#define SELECTA 1048
#define FACTOR1 1054
#define FACTOR10 1055
#define FACTOR100 1052
#define PIN_ON 44

/* Un pulso que quedo en memoria no prueba que INIT siga ejecutandose. */
int mpgTick,mpgLive,mpgArmed,mpgCancel,mpgAxis=-1,mpgMoving;
double mpgSample,mpgLast,mpgTarget,mpgScale,mpgPos;
int mpgLogWhy=-1,mpgLogBits=-1;
/* Eje y destino del ultimo MoveExp propio. -1 = ya cerrado. */
int mpgExpAxis=-1;
double mpgExpDest,mpgDestPrev;
/* Memoria interna del KFLOP 5.3.5 para reanudar ejes independientes tras
 * un Feed Hold. No esta en KMotionDef.h. Indice = eje, por
 * DefineCoordSystem(0,1,2,3). Revisar si se cambia de version. */
typedef struct { double Dest; int Stopped; int Type; } STOP_COND;
extern volatile STOP_COND StopConditions[8];
extern volatile int CS0_StoppingBeingProcessed; /* parada aun sin publicar */

/* 1 ready, 2 lock, 3 estop, 4 pausa/ciclo, 5 home/aviso, 6 aux/halt/vfd,
 * 7 trabajo, 8 canal 5, 0 libre. */
int MpgWhy(void)
{
    if(HQ_READY!=HQ_VERSION) return 1;
    if(HQ_LOCK) return 2;
    if(ReadBit(ESTOP)) return 3;
    /* En Feed Hold el KFLOP ignora MoveExp. No acumular pulsos. */
    if(ReadBit(FEEDHOLDBIT) || ReadBit(CYCLESTARTBIT) || CS0_StoppingState) return 4;
    if(HQ_BUSY || HQ_NOTICE) return 5;
    if(HQ_AUX || HQ_HALT || HQ_VFD_ERROR) return 6;
    if(JOB_ACTIVE || persist.UserData[TOOL_STATE_VAR]!=T_IDLE) return 7;
    if(!chan[MPG_INPUT_AXIS].Enable) return 8;
    return 0;
}

int MpgBlocked(void)
{
    return MpgWhy()!=0;
}

/* CheckDone=1 es reposo. MoveExp deja CheckDone en 0 aunque el eje
 * ya este quieto. pcoeff nulo tambien indica trayectoria terminada. */
int MpgDone(int axis)
{
    int done;
    if(axis<0 || axis>3 || !chan[axis].Enable) return 0;
    done=CheckDone(axis);
    if(done==1) return 1;
    if(done<0) return 0;
    if(!chan[axis].pcoeff) return 1;
    if(chan[axis].LastMotionType==LAST_MOTION_EXP) return 1;
    return 0;
}

/* Imprime solo si cambia el veto o algun bit del mando. */
void MpgLog(int why)
{
    int stop=ReadBit(MPG_STOP),f1=ReadBit(FACTOR1),f10=ReadBit(FACTOR10);
    int f100=ReadBit(FACTOR100),sx=ReadBit(SELECTX),sy=ReadBit(SELECTY);
    int sz=ReadBit(SELECTZ),sa=ReadBit(SELECTA);
    int bits=stop+(f1<<1)+(f10<<2)+(f100<<3)+(sx<<4)+(sy<<5)+(sz<<6)+(sa<<7);
    if(why==mpgLogWhy && bits==mpgLogBits) return;
    mpgLogWhy=why; mpgLogBits=bits;
    /* TCC67 admite como maximo 10 parametros por llamada. */
    printf("MPG d=%d 1051=%d 1054=%d 1055=%d 1052=%d X=%d Y=%d Z=%d A=%d\n",
        why,stop,f1,f10,f100,sx,sy,sz,sa);
    printf("MPG ch5=%d p5=%d en=%d%d%d%d r=%d L=%d n=%d\n",
        chan[5].Enable,(int)chan[5].Position,
        chan[0].Enable,chan[1].Enable,chan[2].Enable,chan[3].Enable,
        HQ_READY,HQ_LOCK,HQ_NOTICE);
    printf("MPG b=%d a=%d h=%d j=%d t=%d req=%d\n",
        HQ_BUSY,HQ_AUX,HQ_HALT,JOB_ACTIVE,
        persist.UserData[TOOL_STATE_VAR],W_REQUEST);
    if(why==15)
    {
        printf("MPG done=%d%d%d%d pc=%d%d%d%d stop=%d\n",
            CheckDone(0),CheckDone(1),CheckDone(2),CheckDone(3),
            chan[0].pcoeff!=0,chan[1].pcoeff!=0,chan[2].pcoeff!=0,chan[3].pcoeff!=0,
            CS0_StoppingState);
        printf("MPG mt=%d%d%d%d xyzabc=%d buf=%d\n",
            chan[0].LastMotionType,chan[1].LastMotionType,
            chan[2].LastMotionType,chan[3].LastMotionType,
            CheckDoneXYZABC(),CheckDoneBuf());
    }
}

/* 1 si el canal sigue ejecutando un MoveExp. Copiar el puntero antes
 * de usarlo: el servo puede anularlo en cualquier momento. */
int MpgExpLive(int axis)
{
    TRIP_COEFF *q=chan[axis].pcoeff;
    if(chan[axis].Enable==0 || q==0) return 0;
    return q->trajectory_mode==TRAJECTORY_EXPONENTIAL;
}

/* Distancia desde la que MoveExp alcanza Vel respetando Accel. */
double MpgLead(int axis)
{
    double v=chan[axis].Vel,a=chan[axis].Accel;
    if(a<=0 || v<=a*TAU) return v*TAU;
    return v*v/(2.0*a)+a*TAU*TAU/2.0;
}

/* MoveExp nunca termina solo: tras un G0 o G1 el eje vuelve a su destino.
 * Jog a 0 lo cierra donde este. Nunca usar Move hacia un destino guardado.
 * El KFLOP ignora Jog durante una parada: conservar el eje y repetir.
 * Si otra orden independiente ya tomo el eje, como HOME, no tocarlo. */
void MpgEndExp(void)
{
    int axis=mpgExpAxis;
    if(axis<0 || axis>3) return;
    /* La parada guarda el destino antes de frenar el eje. Borrar solo el
     * del volante: al reanudar no se completa. La pausa sigue activa. */
    if(CS0_StoppingState && StopConditions[axis].Stopped!=0 &&
       StopConditions[axis].Dest==mpgExpDest)
        StopConditions[axis].Stopped=0;
    if(chan[axis].Enable==0 || chan[axis].pcoeff==0 ||
       chan[axis].LastMotionDest!=mpgExpDest)
    {
        /* Durante el inicio de la parada, esperar a que quede publicada. */
        if(CS0_StoppingBeingProcessed) return;
        if(CS0_StoppingState==0 || StopConditions[axis].Stopped==0) mpgExpAxis=-1;
        return;
    }
    if(CS0_StoppingState || CS0_StoppingBeingProcessed || MpgExpLive(axis)==0) return;
    Jog(axis,0);
}

/* Desechar el destino local. No terminar con Move un destino de
 * antes de la emergencia, ni ordenar paradas de ejes que ya usa HOME. */
void MpgDiscard(double pos)
{
    MpgEndExp();
    mpgMoving=0;
    mpgAxis=-1;
    mpgTarget=0;
    mpgScale=0;
    mpgPos=pos;
    ClearBit(PIN_ON);
}

void MpgSample(void)
{
    double now=Time_sec(),pos=(int)chan[MPG_INPUT_AXIS].Position;
    double delta=pos-mpgPos,scale=0,destNow,lead;
    int axis=-1,tick=HQ_TICK;
    int x=ReadBit(SELECTX),y=ReadBit(SELECTY),z=ReadBit(SELECTZ),a=ReadBit(SELECTA);
    int one=ReadBit(FACTOR1),ten=ReadBit(FACTOR10),hundred=ReadBit(FACTOR100);
    mpgPos=pos;
    if(MpgBlocked() || mpgCancel!=HQ_CANCEL)
    {
        mpgLive=mpgArmed=0;
        mpgTick=tick;
        mpgCancel=HQ_CANCEL;
        MpgDiscard(pos);
        MpgLog(MpgWhy()?MpgWhy():9);
        return;
    }
    if(tick!=mpgTick) { mpgSample=now; mpgTick=tick; mpgLive=1; }
    if(!mpgLive || now-mpgSample>=HQ_WATCH)
    {
        mpgLive=mpgArmed=0;
        MpgDiscard(pos);
        MpgLog(10);
        return;
    }
    /* 1051 en bajo es paro. 1054, 1055 y 1052 son el selector de factor. */
    if(!ReadBit(MPG_STOP)) { mpgArmed=0; MpgDiscard(pos); MpgLog(11); return; }
    mpgArmed=1;
    if(x+y+z+a!=1 || one+ten+hundred!=1)
    {
        MpgDiscard(pos);
        MpgLog(12);
        return;
    }
    if(x) axis=X;
    else if(y) axis=Y;
    else if(z) axis=Z;
    else if(a) axis=A;
    if(one) scale=2;
    else if(ten) scale=10;
    else scale=50;
    if(axis==Z) scale=2;
    if(axis==A) scale=scale/10.0;
    if(axis<0 || scale==0 || !chan[axis].Enable)
    {
        mpgArmed=0; MpgDiscard(pos); MpgLog(13); return;
    }
    if(axis!=mpgAxis || scale!=mpgScale)
    {
        MpgDiscard(pos);
        if(!MpgDone(axis)) { MpgLog(15); return; }
        mpgAxis=axis;mpgScale=scale;
        mpgDestPrev=chan[axis].Dest;
        MpgLog(14);
        return;  /* No transferir el incremento del selector anterior. */
    }
    if(MpgBlocked() || !ReadBit(MPG_STOP) || HQ_CANCEL!=mpgCancel ||
       !chan[axis].Enable)
    {
        mpgArmed=0; MpgDiscard(pos); MpgLog(MpgWhy()?MpgWhy():13); return;
    }
    SetBit(PIN_ON);
    destNow=chan[axis].Dest;
    if(delta!=0)
    {
        if(!mpgMoving)
        {
            /* Si la consigna cambio desde el turno anterior, lo mueve un G0
             * que la PC aun no anuncia en JOB_ACTIVE. No tomar destino. */
            if(!MpgDone(axis) || destNow!=mpgDestPrev)
            { MpgDiscard(pos); MpgLog(15); return; }
            mpgTarget=chan[axis].Dest;
        }
        MpgLog(17);
        mpgTarget+=delta*scale;
        /* No guardar giro atrasado. Mas alla de la distancia de frenado a
         * Vel maxima no se gana velocidad: solo seguiria al soltar. */
        lead=MpgLead(axis);
        if(mpgTarget>destNow+lead) mpgTarget=destNow+lead;
        else if(mpgTarget<destNow-lead) mpgTarget=destNow-lead;
        mpgLast=now;
        mpgMoving=1;
        mpgExpAxis=axis;
        mpgExpDest=mpgTarget;
        MoveExp(axis,mpgTarget,TAU);
    }
    else if(mpgMoving && now-mpgLast>=FINAL_TIME)
    {
        mpgMoving=0;
        MpgEndExp();
    }
    else if(mpgMoving==0) MpgEndExp();
    mpgDestPrev=destNow;
}

/* Sin HOME, el 0 de XYZ es el cero local. Frenar G0, G28, jog o MPG
 * si la consigna va a 0 y el eje aun esta lejos. HOME usa [182]. */
void VetoCeroSinHome(void)
{
    int i,hit=0;
    static int avisado;
    if(HQ_REFERENCED || HQ_BUSY) { avisado=0; return; }
    for(i=X;i<=Z;i++)
        if(chan[i].Enable && CheckDone(i)==0 &&
           fast_fabs(chan[i].Dest)<=SMALL_ERR &&
           fast_fabs(chan[i].Position)>160)
            hit=1;
    if(!hit) { avisado=0; return; }
    if(!CS0_StoppingState) StopCoordinatedMotion();
    for(i=X;i<=Z;i++)
        if(chan[i].Enable && CheckDone(i)==0) Jog(i,0);
    mpgLive=mpgArmed=0;
    MpgDiscard((int)chan[MPG_INPUT_AXIS].Position);
    if(!avisado)
    {
        printf("Movimiento a 0 inhibido. Haga HOME.\n");
        avisado=1;
    }
}

/* Cuarto eje apagado: el codigo G mueve A_VIRTUAL, que no tiene motor. No
 * dejar mecanizar sin girar la pieza. La PC anuncia el trabajo con retraso:
 * un pedido de A anterior en menos de 1 s tambien lo para. El jog de
 * pantalla no para nada; la cota vuelve a 0. */
int avisoA;

/* Boton del cuarto eje. T2 valida y T1 ejecuta. Solo en reposo. Con ejes
 * bloqueados solo se admite apagar. No guardar una pulsacion rechazada. */
void BotonA(void)
{
    int on=CS0_axis_a!=A,no;
    if(!ReadBit(A_BOTON)) return;
    ClearBit(A_BOTON);
    no=JOB_ACTIVE!=0;
    if(HQ_LOCK) no|=on;
    else if(HQ_READY!=HQ_VERSION || HQ_BUSY || HQ_AUX || HQ_HALT || HQ_NOTICE ||
            CS0_StoppingState || ReadBit(ESTOP) || mpgMoving ||
            persist.UserData[TOOL_STATE_VAR]!=T_IDLE || CheckDoneXYZABC()==0) no=1;
    if(no) printf("4o EJE sin cambio. Espere reposo y ejes habilitados.\n");
    else SetBit(A_CAMBIO);
}
void VigilaA(void)
{
    static int visto,antes,vuelve;
    static double pedido=-10;
    double now=Time_sec();
    int activo=JOB_ACTIVE || CheckDoneBuf()==0;
    int mueve=CS0_axis_a==A_VIRTUAL && chan[A_VIRTUAL].Enable &&
              fast_fabs(chan[A_VIRTUAL].Dest)>0.5;
    if(activo && !antes) avisoA=0;
    if(!activo) visto=0;
    antes=activo;
    if(CS0_axis_a!=A_VIRTUAL) { avisoA=vuelve=0; pedido=-10; return; }
    if(mueve) pedido=now;
    if(activo)
    {
        vuelve=0;
        if(!visto && now-pedido<1.0)
        {
            visto=avisoA=1;
            if(!CS0_StoppingState) StopCoordinatedMotion();
            HQ_HALT=1;
            printf("Trabajo parado: usa A con el 4o EJE apagado.\n");
        }
        return;
    }
    if(vuelve) { if(CheckDone(A_VIRTUAL)!=0) vuelve=0; }
    else if(mueve && !CS0_StoppingState) { Move(A_VIRTUAL,0); vuelve=1; }
}

/* Observacion cooperativa en T2. No escribe posiciones, salidas, HOME ni
 * permisos de movimiento. Una lectura de [196] aislada nunca basta.
 * El historial de esta rutina es local y se pierde al reiniciar T2. */
#ifdef CABECERA_433
extern int ThreadActive;
#endif
#ifdef HQ_SIMULADOR_PC
extern int ThreadActive,CurrentThread;
#endif
int seenHome35,valid35,have35,tick35,home35,epoch35,mail35,aux35,seq35;
double pos35[4],dest35[4],sample35,alive35,since35,rpmTime35,spindle35;
int rpm35;

void ResetWatch35(void)
{
    seenHome35=valid35=have35=seq35=0;
    tick35=HQ_TICK;
    rpm35=HQ_RPM_TICK;
    alive35=sample35=rpmTime35=Time_sec();
    W_STATE=-1;
    W_REPLY=0;
}

/* El mapa y las escalas deben corresponder a esta entrega. Ademas de
 * Enable se exige fin de movimiento, realimentacion y error pequeno.
 * Dest y Position se comparan por separado para respetar el backlash. */
int Idle35(void)
{
    int i;
    CHAN *c;
    if((ThreadActive&252)!=12 || JOB_ACTIVE || CS0_StoppingState ||
       HQ_BUSY || HQ_NOTICE || HQ_HALT || HQ_VFD_ERROR || persist.UserData[100] ||
       persist.UserData[8] || persist.UserData[198]<0 || ReadBit(62) || ReadBit(SPINDLE_FAIL) ||
       ReadBit(54) || ReadBit(TOOL_CHANGE_BTN) || ReadBit(CYCLESTARTBIT) ||
       ReadBit(FEEDHOLDBIT) || ReadBit(RUN_CONVEYOR) || ReadBit(RUN_SOLUBLE) ||
       ReadBit(48) || ReadBit(49) || ReadBit(50) || ReadBit(53) ||
       mpgMoving) return 0;
    /* Con el volante apagado (1051=0) sus selectores no pueden mover.
     * Si esta libre, exigir que no haya eje elegido. */
    if(ReadBit(MPG_STOP) && (ReadBit(SELECTX) || ReadBit(SELECTY) ||
       ReadBit(SELECTZ) || ReadBit(SELECTA))) return 0;
    if((HQ_MAIL && HQ_MAIL!=1 && HQ_MAIL!=2) ||
       (HQ_AUX && !M109_RESERVED(HQ_AUX))) return 0;
    if(!chan[5].Enable || !chan[7].Enable || !ENCODER7_CONFIG_OK ||
       !RPM_TAGGED(HQ_RPM_TICK) || RPM_FUERA_REPOSO || CheckDoneBuf()!=1) return 0;
    if(ch0->LimitSwitchNegBit!=1024 || ch0->LimitSwitchPosBit!=1027 ||
       ch1->LimitSwitchNegBit!=1028 || ch1->LimitSwitchPosBit!=1025 ||
       ch2->LimitSwitchNegBit!=1029 || ch2->LimitSwitchPosBit!=1026 ||
       ch0->InputGain0!=-0.390625 || ch1->InputGain0!=-0.390625 ||
       ch2->InputGain0!=0.390625) return 0;
    for(i=0;i<4;i++)
    {
        c=&chan[i];
        if(i==A && !c->Enable) continue; /* cuarto eje apagado */
        /* P e I pueden estar reducidas por el anti-dither de T1. */
        if(c->P!=c->P || c->I!=c->I) return 0;
        if(c->I==0)
        {
            if(fast_fabs(c->P-0.004)>0.000001) return 0;
        }
        else if(fast_fabs(c->P-0.04)>0.000001 ||
                (i==3 && fast_fabs(c->I-0.01)>0.000001) ||
                (i!=3 && fast_fabs(c->I-0.015)>0.000001)) return 0;
        if(!c->Enable || CheckDone(i)!=1 || c->InputMode!=ENCODER_MODE ||
           c->InputChan0!=i || c->OutputMode!=CL_STEP_DIR_MODE ||
           c->OutputChan0!=(i==3?4:i) || c->Position!=c->Position || c->Dest!=c->Dest ||
           c->LastFollowingError!=c->LastFollowingError ||
           fast_fabs(c->LastFollowingError)>SMALL_ERR) return 0;
        if((i==0 && c->MaxFollowingError!=50000) ||
           (i==1 && c->MaxFollowingError!=50) ||
           (i==2 && c->MaxFollowingError!=100) ||
           (i==3 && c->MaxFollowingError!=50)) return 0;
        if(i<3 && (c->LimitSwitchOptions!=0x123 ||
           ReadBit(c->LimitSwitchNegBit) || ReadBit(c->LimitSwitchPosBit))) return 0;
    }
    return 1;
}

/* Devuelve 1 si el volante debe desechar sus pulsos durante el relevo.
 * Un hueco de observacion, una perdida de Enable o un paro invalidan la
 * evidencia hasta presenciar otro HOME. T2 no es un rele de seguridad. */
int Observe35(void)
{
    double now=Time_sec();
    int i,changed=0,tick=HQ_TICK,req=W_REQUEST;
    int gap=!(ThreadActive&2) || req || now-alive35>0.01;
    if(tick!=tick35 && !req) { tick35=tick; alive35=now; gap=!(ThreadActive&2); }
    if(rpm35!=HQ_RPM_TICK) {rpm35=HQ_RPM_TICK; rpmTime35=now;}
    if(CurrentThread!=2 || W_BUILD!=W_VERSION || HQ_LOCK || ReadBit(ESTOP) ||
       ReadBit(56) || !ch0->Enable || !ch1->Enable || !ch2->Enable ||
       now<sample35 || now-sample35>0.010 || now-alive35>=HQ_WATCH ||
       !(ThreadActive&8))
    {
        seenHome35=valid35=have35=0;
        W_STATE=-1;
    }
    else
    {
        /* T4 debe ser el propietario durante un HOME de esta sesion. */
        if(!HQ_REFERENCED)
        {
            valid35=have35=0;
            if(HQ_BUSY==1 && HQ_RESULT==HOME_RUNNING && (ThreadActive&16) &&
               HQ_READY==HQ_VERSION && !gap) seenHome35=1;
            else if(HQ_RESULT!=HOME_OK) seenHome35=0;
        }
        if(seenHome35 && HQ_REFERENCED==1 && HQ_RESULT==HOME_OK &&
           HQ_PHASE==HQ_PARK && !HQ_BUSY && !gap && HQ_READY==HQ_VERSION)
        {
            valid35=1; seenHome35=0; home35=HQ_HOME_TICK; have35=0;
        }
        if(HQ_HOME_TICK!=home35 || HQ_REFERENCED!=1 || HQ_RESULT!=HOME_OK)
            valid35=0;
        if(!valid35 || now-rpmTime35>=0.1 || !Idle35() ||
           (!req && HQ_READY!=HQ_VERSION) || (req && HQ_READY!=0))
        {
            have35=0; W_STATE=valid35?-2:-1;
        }
        else
        {
            for(i=0;i<4;i++)
                if((i!=A || chan[A].Enable) &&
                   (pos35[i]!=chan[i].Position || dest35[i]!=chan[i].Dest)) changed=1;
            if(!have35 || changed || epoch35!=HQ_CANCEL || mail35!=HQ_MAIL ||
               aux35!=HQ_AUX || spindle35!=chan[7].Position)
            {
                W_STATE=-3; since35=now; have35=!gap;
                epoch35=HQ_CANCEL; mail35=HQ_MAIL; aux35=HQ_AUX;
                spindle35=chan[7].Position;
                for(i=0;i<4;i++){pos35[i]=chan[i].Position;dest35[i]=chan[i].Dest;}
            }
            else if(now-since35>=3.0 && (!gap || W_STATE==W_VERSION))
            {
                W_STATE=W_VERSION;
                if(req==W_VERSION && (ThreadActive&2))
                {
                    seq35=HQ_NEXT(seq35);
                    W_REPLY=seq35;
                }
            }
        }
        if(gap && W_STATE!=W_VERSION) {valid35=have35=0;seenHome35=0;}
    }
    sample35=now;
    return gap;
}

/* Publicacion de estado para la pantalla. No mueve ejes ni cambia
 * permisos. Un LED encendido no autoriza ninguna orden. */
int scrBits;
int scrInitTick,scrRpmTick,scrQuietPulse,scrQuietTrack,scrQuietReady;
double scrInitTime,scrRpmTime,scrQuietPos,scrQuietSince,scrQuietSample;

void ScrBit(int bit,int on)
{
    /* Solo memoria local. PublishScreen escribe la palabra completa. */
    int mask=1<<(bit-SCR_BIT_INIT);
    if(on) scrBits|=mask; else scrBits&=~mask;
}

void ScrCopy(int word,char *s)
{
    char *p=(char *)gather_buffer+word*sizeof(int);
    do { *p++=*s++; } while(s[-1]);
}

void ScrText(int var,int word,char *s)
{
    ScrCopy(word,s);
    persist.UserData[var]=word;
}

void ScrInt(int var,int word,int value)
{
    char t[16];
    sprintf(t,"%d",value);
    ScrText(var,word,t);
}

int ScrInitLive(double now)
{
    int tick=HQ_TICK;
    if(tick!=scrInitTick) { scrInitTick=tick; scrInitTime=now; }
    return HQ_READY==HQ_VERSION && now-scrInitTime<HQ_WATCH;
}

int ScrRpmLive(double now)
{
    int tick=HQ_RPM_TICK;
    if(tick!=scrRpmTick) { scrRpmTick=tick; scrRpmTime=now; }
    /* TCC67 ignora ! sobre esta macro. Comparar con 0. */
    return RPM_TAGGED(tick) && now-scrRpmTime<HQ_RPM_S &&
           chan[SPINDLE_AXIS].Enable && ENCODER7_CONFIG_OK &&
           RPM_WORD_INVALID(RPM_RAW)==0;
}

void ScrQuiet(double now,int rpmLive)
{
    double pos=chan[SPINDLE_AXIS].Position;
    if(!rpmLive || RPM_FUERA_REPOSO || ReadBit(BIT_SPINDLE_RUN) ||
       fast_fabs(pos-scrQuietPos)>DRAWBAR_QUIET_CNT || now-scrQuietSample>HQ_RPM_S)
    {
        scrQuietTrack=scrQuietReady=0;
        scrQuietPos=pos;
    }
    if(scrQuietPulse==HQ_RPM_TICK) return;
    scrQuietPulse=HQ_RPM_TICK;
    scrQuietSample=now;
    if(!rpmLive || RPM_FUERA_REPOSO || ReadBit(BIT_SPINDLE_RUN)) return;
    if(!scrQuietTrack) { scrQuietSince=now; scrQuietTrack=1; }
    scrQuietReady=(now-scrQuietSince>=DRAWBAR_QUIET_S);
}

int ScrPark(void)
{
    if(HQ_REFERENCED!=1) return 0;
    if(!chan[X].Enable || !chan[Y].Enable || !chan[Z].Enable) return 0;
    if(fast_fabs(chan[X].Position-8*8128)>320) return 0;
    if(fast_fabs(chan[Y].Position-3*8128)>320) return 0;
    if(fast_fabs(chan[Z].Position)>160) return 0;
    return 1;
}

void PublishScreen(void)
{
    double now=Time_sec();
    int initLive=ScrInitLive(now);
    int rpmLive=ScrRpmLive(now);
    int rpmFault=!rpmLive;
    int axes=chan[X].Enable && chan[Y].Enable && chan[Z].Enable;
    int home=HQ_BUSY==1;
    int stopped,spinning,braking,unver;
    int alarm,ready;
    char *husillo;
    ScrQuiet(now,rpmLive);
    unver=!rpmLive;
    spinning=rpmLive && ReadBit(BIT_SPINDLE_RUN);
    stopped=rpmLive && !ReadBit(BIT_SPINDLE_RUN) && scrQuietReady;
    braking=rpmLive && !spinning && !stopped;
    if(unver) husillo="NO VERIFICADO";
    else if(spinning) husillo="GIRANDO";
    else if(braking) husillo="FRENANDO";
    else husillo="DETENIDO";
    alarm=ReadBit(ESTOP) || HQ_LOCK || HQ_VFD_ERROR || ReadBit(SPINDLE_FAIL) ||
          HQ_HALT || HQ_NOTICE || rpmFault || avisoA;
    ready=initLive && HQ_REFERENCED==1 && axes && !ReadBit(ESTOP) &&
          !HQ_LOCK && !HQ_VFD_ERROR && !ReadBit(SPINDLE_FAIL) && !HQ_HALT;
    ScrBit(SCR_BIT_INIT,initLive);
    ScrBit(SCR_BIT_REF,HQ_REFERENCED==1);
    ScrBit(SCR_BIT_PARK,ScrPark());
    ScrBit(SCR_BIT_HOME,home);
    ScrBit(SCR_BIT_STOP,stopped);
    ScrBit(SCR_BIT_SPIN,spinning);
    ScrBit(SCR_BIT_AXES,axes);
    ScrBit(SCR_BIT_EJE4,CS0_axis_a==A && chan[A].Enable);
    ScrBit(SCR_BIT_ALARM,alarm);
    ScrBit(SCR_BIT_READY,ready);
    ScrBit(SCR_BIT_MPG,ReadBit(MPG_STOP));
    ScrBit(SCR_BIT_BRAKE,braking);
    ScrBit(SCR_BIT_UNVER,unver);
    ScrBit(SCR_BIT_TOOL,persist.UserData[TOOL_STATE_VAR]!=T_IDLE);
    ScrBit(SCR_BIT_JOB,JOB_ACTIVE || ReadBit(CYCLESTARTBIT));
    ScrBit(SCR_BIT_LIVE,1);
    SCR_BITS_OUT=(short)scrBits;
    if(rpmLive) ScrInt(SCR_VAR_RPM,SCR_WORD_RPM,(int)RPM_VALUE);
    else ScrText(SCR_VAR_RPM,SCR_WORD_RPM,"---");
    ScrInt(SCR_VAR_S,SCR_WORD_S,(int)(HQ_FLOAT(SPEEDVAR)+0.5));
    ScrInt(SCR_VAR_BASE,SCR_WORD_BASE,(int)(HQ_FLOAT(SETTED_SPEEDVAR)+0.5));
    /* Numero si hay codigo. Si no, la causa que enciende el aviso. */
    if(HQ_VFD_ERROR) ScrInt(SCR_VAR_ALARM,SCR_WORD_ALARM,HQ_VFD_ERROR);
    else if(ReadBit(ESTOP)) ScrText(SCR_VAR_ALARM,SCR_WORD_ALARM,"ESTOP");
    else if(HQ_LOCK) ScrText(SCR_VAR_ALARM,SCR_WORD_ALARM,"BLOQ");
    else if(ReadBit(SPINDLE_FAIL)) ScrText(SCR_VAR_ALARM,SCR_WORD_ALARM,"VFD");
    else if(avisoA) ScrText(SCR_VAR_ALARM,SCR_WORD_ALARM,"4o EJE");
    else if(HQ_HALT) ScrText(SCR_VAR_ALARM,SCR_WORD_ALARM,"HALT");
    else if(HQ_NOTICE) ScrText(SCR_VAR_ALARM,SCR_WORD_ALARM,"AVISO");
    else if(rpmFault) ScrText(SCR_VAR_ALARM,SCR_WORD_ALARM,"RPM");
    else ScrText(SCR_VAR_ALARM,SCR_WORD_ALARM,"0");
    ScrText(SCR_VAR_SPIN,SCR_WORD_SPIN,husillo);
}

void ResetScreen(void)
{
    scrInitTick=HQ_TICK;
    scrRpmTick=HQ_RPM_TICK;
    scrInitTime=scrRpmTime=scrQuietSample=Time_sec();
    scrQuietPulse=scrQuietTrack=scrQuietReady=0;
    scrQuietPos=chan[SPINDLE_AXIS].Position;
    scrBits=0;
    SCR_BITS_OUT=0;
    persist.UserData[SCR_VAR_RPM]=0;
    persist.UserData[SCR_VAR_S]=0;
    persist.UserData[SCR_VAR_BASE]=0;
    persist.UserData[SCR_VAR_ALARM]=0;
    persist.UserData[SCR_VAR_SPIN]=0;
}


int main(void)
{
    int i;
    ClearBit(A_BOTON);
    /* Un T2 anterior pudo dejar un MoveExp vivo al recargarse. */
    for(i=0;i<4;i++) if(MpgExpLive(i)) Jog(i,0);
    ResetWatch35();
    ResetScreen();
    mpgTick=HQ_TICK;
    mpgCancel=HQ_CANCEL;
    mpgLive=mpgArmed=0;
    MpgDiscard((int)chan[MPG_INPUT_AXIS].Position);
    printf("MPG " HQ_RELEASE "-M6 T2 canal 5. 1051=0 paro. Factor 1054=1 1055=10 1052=100.\n");
    printf("MPG d: 0 libre 1 ready 2 lock 3 estop 4 pausa 5 aviso\n");
    printf("MPG d: 6 aux 7 trabajo 8 ch5 9 cancel 10 tick 11 paro\n");
    printf("MPG d: 12 selector 13 eje 14 cambio 15 ocupado 16 gap 17 mueve\n");
    printf("Pantalla bits 168-183. Textos persist 108-112.\n");
    for(;;)
    {
        WaitNextTimeSlice();
        if(Observe35())
        {
            mpgLive=mpgArmed=0;
            MpgDiscard((int)chan[MPG_INPUT_AXIS].Position);
            MpgLog(16);
        }
        else
        {
            MpgSample();
            if(mpgAxis>=0 && !mpgMoving) MpgLog(0);
        }
        VetoCeroSinHome();
        BotonA();
        VigilaA();
        PublishScreen();
    }
    return 0;
}
