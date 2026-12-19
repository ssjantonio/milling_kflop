/* Biblioteca incluida por las macros que hablan con KMotionCNC.
 * No se ejecuta como un hilo. El buzon se comparte con InitAll.
 * 0 = exito, negativo = fallo. Un plazo vencido no borra el comando
 * publicado: la PC podria procesarlo despues. No reintentar a ciegas. */
#ifndef KFLOTOKMOTION
#define KFLOTOKMOTION
#include "HQMotion.h"
#define CANON_UNITS_INCHES 1
#define CANON_UNITS_MM 2

double GetUserDataDouble(int index)
{
    double d;
    ((int *)&d)[0]=persist.UserData[index*2];
    ((int *)&d)[1]=persist.UserData[index*2+1];
    return d;
}
void SetUserDataDouble(int index,double d)
{
    persist.UserData[index*2]=((int *)&d)[0];
    persist.UserData[index*2+1]=((int *)&d)[1];
}

/* Trazar el hilo sin reservar nuevos UserData. En una interrupcion
 * abrupta habra una toma sin su correspondiente fin en la consola. */
int MailThread288(void)
{
#ifdef HQ_SIMULADOR_PC
    return 5;
#else
    return CurrentThread;
#endif
}
void FreeMail288(int cmd)
{
    HQ_MAIL=0;
    printf("PC fin T%d cmd=%d\n",MailThread288(),cmd);
}

/* No escribir argumentos antes de adquirir el buzon. Se reservan los
 * primeros 200 bytes de Gather para macros y los ultimos para InitAll.
 * Las ventanas esperan al operador hasta HQ_OPERATOR_S. */
int PCRequest(int cmd,int arg,int second,int third,char *text,int *answer)
{
    double start=Time_sec(), limit=HQ_PC_S;
    int i=0,status=-1,epoch=HQ_CANCEL;
    char *out=(char *)gather_buffer;
    if(cmd==PC_COMM_MSG) limit=HQ_OPERATOR_S;
    if(HQ_LOCK || ReadBit(ESTOP) || HQ_READY!=HQ_VERSION) return -1;
    if(TestAndSet(&HQ_MAIL,2)) return -2;
    printf("PC toma T%d cmd=%d reserva=2 sesion=%d\n",MailThread288(),cmd,epoch);
    if(persist.UserData[PC_COMM_PERSIST]>0 || HQ_HALT || HQ_NOTICE ||
       HQ_LOCK || ReadBit(ESTOP) || HQ_READY!=HQ_VERSION || HQ_CANCEL!=epoch)
    {
        FreeMail288(cmd);
        return -3;
    }
    if(text)
    {
        while(i<199 && text[i]) { out[i]=text[i]; i++; }
        out[i]=0;
        if(text[i]) { FreeMail288(cmd); return -4; }
    }
    /* Una cancelacion durante la copia no debe publicar otra orden. */
    if(HQ_LOCK || ReadBit(ESTOP) || HQ_CANCEL!=epoch || HQ_READY!=HQ_VERSION ||
       HQ_HALT || HQ_NOTICE || persist.UserData[PC_COMM_PERSIST]>0)
    {
        FreeMail288(cmd);
        return -5;
    }
    persist.UserData[PC_COMM_PERSIST+1]=arg;
    persist.UserData[PC_COMM_PERSIST+2]=second;
    persist.UserData[PC_COMM_PERSIST+3]=third;
    persist.UserData[PC_COMM_PERSIST]=cmd;
    do
    {
        WaitNextTimeSlice();
        status=persist.UserData[PC_COMM_PERSIST];
        if(HQ_LOCK || ReadBit(ESTOP) || HQ_CANCEL!=epoch || Time_sec()-start>=limit)
        {
            status=-5;
            break;
        }
    } while(status>0);
    if(!status && answer) *answer=persist.UserData[PC_COMM_PERSIST+3];
    FreeMail288(cmd);
    if(status) printf("Error de PC cmd=%d resultado=%d\n",cmd,status);
    return status;
}

int MsgBox(char *msg,int flags)
{
    int answer=0;
    if(PCRequest(PC_COMM_MSG,0,flags,0,msg,&answer)) return -1;
    return answer;
}
int MDI(char *line) { return PCRequest(PC_COMM_MDI,0,0,0,line,0); }
int DoPC(int cmd) { return PCRequest(cmd,0,0,0,0,0); }
int DoPCInt(int cmd,int arg) { return PCRequest(cmd,arg,0,0,0,0); }
int DoPCFloat(int cmd,float f) { return DoPCInt(cmd,*(int *)&f); }
int GetVars(int n,int count,int idx)
{
    return PCRequest(PC_COMM_GET_VARS,n,count,idx,0,0);
}
int SetVars(int n,int count,int idx)
{
    return PCRequest(PC_COMM_SET_VARS,n,count,idx,0,0);
}
int GetFixtureIndex(int *f)
{
    if(GetVars(5220,1,TMP)) return 1;
    *f=(int)GetUserDataDouble(TMP);
    return *f<1 || *f>9;
}
int GetMiscSettings(int *units,int *tool,int *h,int *d)
{
    if(DoPCInt(PC_COMM_GET_MISC_SETTINGS,TMP)) return 1;
    *units=persist.UserData[TMP];
    *tool=persist.UserData[TMP+1];
    *h=persist.UserData[TMP+2];
    *d=persist.UserData[TMP+3];
    return 0;
}
#endif
