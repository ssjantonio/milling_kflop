/* Referencias auxiliares M102, M103 y M104, independientes de XYZ.
 * Se conservan los sentidos y velocidades originales. Los topes de
 * vigilancia siguientes requieren validacion mecanica antes de la prueba. */
#ifndef HQ_REFERENCE
#define HQ_REFERENCE
#include "HQSpindle.h"

/* A no comparte la configuracion de limites lineales. */
int ReferenceA(void)
{
    if(!SeekHQ(A,BIT_HOME_A,1,1500,1500*HQ_MOVE_S,HQ_MOVE_S)) return 0;
    if(!SeekHQ(A,BIT_HOME_A,0,-300,300*HQ_MOVE_S,HQ_MOVE_S)) return 0;
    if(!SeekHQ(A,INDX_A,1,-150,150*HQ_MOVE_S,HQ_MOVE_S)) return 0;
    if(CheckDone(A)!=1 || Cancelled()) return 0;
    Zero(A);
    return 1;
}

/* Comprobar el canal 4, no el eje A. El segundo cero solo se aplica
 * despues de completar el desplazamiento de 264 cuentas. */
int ReferenceATC(void)
{
    if(!SeekHQ(AXIS_ATC,ATC_BIT_HOME,1,800,800*HQ_ATC_S,HQ_ATC_S)) return 0;
    if(!SeekHQ(AXIS_ATC,ATC_BIT_HOME,0,10,10*HQ_ATC_S,HQ_ATC_S)) return 0;
    if(!SeekHQ(AXIS_ATC,ATC_BIT_HOME,1,-20,20*HQ_ATC_S,HQ_ATC_S)) return 0;
    if(Cancelled() || CheckDone(AXIS_ATC)!=1) return 0;
    Zero(AXIS_ATC);
    if(!TravelHQ(AXIS_ATC,OFFSET_HOME_ATC,400,0,-1)) return 0;
    Zero(AXIS_ATC);
    persist.UserData[ATC_TOOL]=1;
    return 1;
}

/* Espera vigilada, incluso durante los impulsos de correccion. */
int SpinDelay(double seconds)
{
    double start=Time_sec();
    while(Time_sec()-start<seconds)
    {
        if(DrawbarReleaseRequested() || Cancelled() || ReadBit(SPINDLE_FAIL) || !chan[SPINDLE_AXIS].Enable) return 0;
        WaitNextTimeSlice();
    }
    return 1;
}

/* Dos pasadas por indice. Se mide el desplazamiento relativo al flanco
 * sin poner a cero el encoder durante el muestreo de velocidad. */
int FindSpindleMark(double speed,double *mark)
{
    int armed=!ReadBit(SP_INDEX_BIT);
    double start=Time_sec();
    if(!FreshRPM() || DrawbarReleaseRequested() || !chan[SPINDLE_AXIS].Enable) return 0;
    HQ_FLOAT(SPEEDVAR)=(float)speed;
    SetBit(SPINDLECW_BIT);
    while(Time_sec()-start<15)
    {
        if(DrawbarReleaseRequested() || Cancelled() || ReadBit(SPINDLE_FAIL) || !ReadBit(SPINDLECW_BIT)) break;
        if(!ReadBit(SP_INDEX_BIT)) armed=1;
        else if(armed)
        {
            *mark=chan[SPINDLE_AXIS].Position;
            ClearBit(SPINDLECW_BIT);
            return SpinDelay(1.0);
        }
        WaitNextTimeSlice();
    }
    ClearBit(SPINDLECW_BIT);
    return 0;
}

int ReferenceSP(void)
{
    int ok=0;
    double mark,start;
    float saved=HQ_FLOAT(SPEEDVAR);
    if(!FreshRPM() || DrawbarReleaseRequested() || fast_fabs(HQ_FLOAT(VAR_RPM))>10) return 0;
    ClearBit(SPINDLECCW_BIT);
    if(FindSpindleMark(185,&mark) && FindSpindleMark(20,&mark) &&
       FreshRPM() && fast_fabs(HQ_FLOAT(VAR_RPM))<=10)
    {
        start=Time_sec();
        if(chan[SPINDLE_AXIS].Position-mark>15)
        {
            SetBit(SPINDLECCW_BIT);
            HQ_FLOAT(SPEEDVAR)=55;
            while(chan[SPINDLE_AXIS].Position-mark>5 && Time_sec()-start<5)
            {
                if(!FreshRPM() || DrawbarReleaseRequested()) break;
                SetBit(SPINDLECW_BIT);
                if(!SpinDelay(0.12)) break;
                ClearBit(SPINDLECW_BIT);
                if(!SpinDelay(0.15)) break;
            }
        }
        if(DrawbarClampCommanded() && !Cancelled() && !ReadBit(SPINDLE_FAIL) &&
           fast_fabs(chan[SPINDLE_AXIS].Position-mark)<=15) ok=1;
    }
    ClearBit(SPINDLECW_BIT);
    ClearBit(SPINDLECCW_BIT);
    HQ_FLOAT(SPEEDVAR)=saved;
    return ok;
}
#endif
