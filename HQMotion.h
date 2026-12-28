/* Rutinas de macros. No invocar desde el lazo de supervision de InitAll.
 * Una macro auxiliar posee XYZ/A hasta su salida por FinishAux. */
#ifndef HQ_MOTION
#define HQ_MOTION
int generation;
int auxPulse;
double auxTime;

/* Comprobar cada vez que se cede el turno, tambien durante un frenado. */
int Cancelled(void)
{
    if(HQ_TICK!=auxPulse) { auxPulse=HQ_TICK; auxTime=Time_sec(); }
    return HQ_CANCEL!=generation || HQ_LOCK || ReadBit(ESTOP) ||
        ReadBit(FEEDHOLDBIT) || HQ_READY!=HQ_VERSION ||
        Time_sec()-auxTime>HQ_WATCH;
}

/* Esperar evidencia de un supervisor vivo antes de una nueva solicitud. */
int BeginTask(void)
{
    double start=Time_sec();
    generation=HQ_CANCEL;
    auxPulse=HQ_TICK;
    auxTime=start;
    if(HQ_BUSY || HQ_NOTICE || Cancelled()) return 0;
    while(HQ_TICK==auxPulse)
    {
        if(Time_sec()-start>=HQ_WATCH || Cancelled()) return 0;
        WaitNextTimeSlice();
    }
    return !Cancelled() && !HQ_BUSY;
}

/* 2.8.40. La misma palabra [194] conserva el tipo y el hilo.
 * 0 libre, 1 reserva antigua, 100+T M109, 200+T Halt, 300+T auxiliares.
 * No usar identificadores del hilo como prueba de que sigue vivo.
 * Ningun cliente retira la reserva de otra clase. Sin expiracion. */
int AuxCode215(int kind)
{
#ifdef HQ_SIMULADOR_PC
#ifdef M109_SIM_T6
    return kind+6;
#else
    return kind+5;
#endif
#else
    return kind+CurrentThread;
#endif
}
int Own215(int kind) { return HQ_AUX==AuxCode215(kind); }
int Release215(int kind)
{
    if(!Own215(kind)) return 0;
    HQ_AUX=0;
    return 1;
}

/* 2.8.40. Trazas del propietario, sin reservar mas UserData.
 * El nombre se conserva en la RAM privada de la macro, no en otro hilo.
 * Las trazas no transfieren ni recuperan la reserva. */
char *auxName214;
void TraceAux214(char *event,char *name)
{
#ifdef HQ_SIMULADOR_PC
    int thread=AuxCode215(0);
#else
    int thread=CurrentThread;
#endif
    printf("AUX194 %s %s T%d sesion=%d tick=%d\n",event,name,thread,HQ_CANCEL,HQ_TICK);
}
#define BeginAux() BeginNamed214(__FILE__)
int BeginNamed214(char *name)
{
    if(!BeginTask() || TestAndSet(&HQ_AUX,AuxCode215(300)))
    {
        if(JOB_ACTIVE) { StopCoordinatedMotion(); HQ_HALT=1; }
        return 0;
    }
    auxName214=name;
    TraceAux214("toma",name);
    if(HQ_BUSY || persist.UserData[TOOL_STATE_VAR]!=T_IDLE ||
       ReadBit(BIT_SPINDLE_RUN) || Cancelled())
    {
        Release215(300);
        if(JOB_ACTIVE) { StopCoordinatedMotion(); HQ_HALT=1; }
        TraceAux214("fin cancelado",name);
        return 0;
    }
    return 1;
}

/* Cortar la secuencia si falla una fase. No iniciar otro desplazamiento. */
int FinishAux(int ok)
{
    if(ok && !Cancelled() && Release215(300)) { TraceAux214("fin",auxName214); return 0; }
    Release215(300);
    if(JOB_ACTIVE) { StopCoordinatedMotion(); HQ_HALT=1; }
    TraceAux214("fin error",auxName214);
    printf("Macro interrumpida. Revise entradas y posicion.\n");
    return 1;
}

/* Frenado local acotado. Ante fallo de parada no rehabilitar el canal. */
int StopAxisHQ(int axis)
{
    double t=Time_sec();
    if(!chan[axis].Enable) return 0;
    Jog(axis,0);
    while(CheckDone(axis)==0)
    {
        if(ReadBit(ESTOP) || HQ_LOCK || Time_sec()-t>=HQ_STOP_WAIT)
        {
            DisableAxis(axis);
            return 0;
        }
        WaitNextTimeSlice();
    }
    return CheckDone(axis)==1;
}

/* sensor=-1 omite la vigilancia de palpador durante un desplazamiento libre. */
int WaitAxisHQ(int axis,int sensor)
{
    double start=Time_sec();
    for(;;)
    {
        int status=CheckDone(axis);
        if(Cancelled() || status<0 || Time_sec()-start>=HQ_MOVE_S ||
           (sensor>=0 && !ReadBit(sensor)))
        {
            StopAxisHQ(axis);
            return 0;
        }
        if(status==1) return 1;
        WaitNextTimeSlice();
    }
}

int TravelHQ(int axis,double target,double velocity,int relative,int sensor)
{
    if(Cancelled() || CheckDone(axis)!=1 || velocity<=0 ||
       (sensor>=0 && !ReadBit(sensor))) return 0;
    /* El 0 absoluto solo vale despues de HOME. El cero de arranque no
     * es referencia de maquina. */
    if(!relative && target==0 && axis<=Z && !HQ_REFERENCED) return 0;
    if(relative) MoveRelAtVel(axis,target,velocity);
    else MoveAtVel(axis,target,velocity);
    return WaitAxisHQ(axis,sensor);
}

/* Busqueda por nivel, con limites de recorrido tanto en el encoder como
 * en la consigna. Un limite de vigilancia no sustituye al tope fisico. */
int SeekHQ(int a,int bit,int target,double speed,double maximum,double seconds)
{
    double start=Time_sec(), pos=chan[a].Position, dest=chan[a].Dest;
    int found=0;
    if(Cancelled() || CheckDone(a)!=1 || maximum<=0 || seconds<=0) return 0;
    if(ReadBit(bit)==target) return 1;
    Jog(a,speed);
    while(!Cancelled() && chan[a].Enable && Time_sec()-start<seconds &&
          fast_fabs(chan[a].Position-pos)<maximum &&
          fast_fabs(chan[a].Dest-dest)<maximum)
    {
        if(ReadBit(bit)==target) { found=1; break; }
        WaitNextTimeSlice();
    }
    if(!StopAxisHQ(a) || Cancelled()) return 0;
    return found && fast_fabs(chan[a].Position-pos)<maximum &&
           fast_fabs(chan[a].Dest-dest)<maximum;
}
#endif
