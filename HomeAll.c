/* HomeAll.c 2.8.40 | T4 | XYZ de original.zip.
 * El adaptador HomeXYZ24.h gestiona la supervision del INIT y los
 * estados de cada eje. Konnect pertenece al residente T1.
 * No hay giro de husillo ni cambio de base en HOME. */
#include "KMotionDef.h"
#include "MySpindleDefs.h"

/* UNICO AJUSTE DE VELOCIDAD. Entero de 1 a 10, compartido por XYZ.
 * 1 = original, 2 = doble. La retirada termina al apagarse el bit.
 * Retirada del sensor = 2 x 50 x factor, indice = 50 x factor.
 * Las dos velocidades estan en cuentas/s. No cambia el toque inicial,
 * la posicion final, el recorrido permitido ni el tiempo maximo.
 * A mayor velocidad se puede omitir el indice o cambiar el punto de
 * parada. El rango de edicion no acredita seguridad mecanica. */
#define HOME_SOBREVELOCIDAD 8

#if HOME_SOBREVELOCIDAD < 1 || HOME_SOBREVELOCIDAD > 10
#error HOME_SOBREVELOCIDAD debe ser un entero entre 1 y 10
#endif
#define V_INDICE (50 * HOME_SOBREVELOCIDAD)
#include "HomeXYZ24.h"

/* Misma secuencia concurrente, canales, signos y destinos del original.
 * Un solo revisar() cede el turno y muestrea los tres indices.
 * checkAxis conserva las comprobaciones de seguridad sin volver a esperar. */
int secuencia(void)
{
    int rc;
    double t;
    for(;;)
    {
        rc=revisar();
        if(rc) return rc;
        if(axisStatus[X] != ST_END)
        {
            rc=checkAxis(X,6000,V_INDICE,-1,1024,0);
            if(rc) return rc;
        }
        if(axisStatus[Y] != ST_END)
        {
            rc=checkAxis(Y,6000,V_INDICE,-1,1028,0);
            if(rc) return rc;
        }
        if(axisStatus[Z] != ST_END)
        {
            rc=checkAxis(Z,1500,V_INDICE,1,1026,0);
            if(rc) return rc;
        }
        if(axisStatus[Z]==ST_END && axisStatus[Y]==ST_END && axisStatus[X]==ST_END) break;
    }
    rc=revisar();if(rc)return rc;
    if(!ok38[X] || !ok38[Y] || !ok38[Z] || pendiente38>=0 || Z38_PHASE!=0)
        return HOME_STATE;
    parking=1;
    t=Time_sec();
    MoveAtVel(X,8*8128,6000);
    if(ReadBit(ESTOP)||HQ_LOCK||ReadBit(FEEDHOLDBIT)||HQ_CANCEL!=homeGeneration) return HOME_ABORT;
    MoveAtVel(Y,3*8128,6000);
    /* El traslado ordenado solo mueve X e Y. Se mantiene la
     * supervision general de XYZ y el plazo original de parada. */
    do
    {
        int doneX,doneY;
        rc=revisar();if(rc)return rc;
        if(Time_sec()-t>=HQ_PARK_WAIT) return HOME_TIMEOUT;
        doneX=CheckDone(X);
        doneY=CheckDone(Y);
        if(doneX<0){badAxis=X;return HOME_DISABLED;}
        if(doneY<0){badAxis=Y;return HOME_DISABLED;}
        if(doneX==1 && doneY==1)break;
    } while(1);

    /* Espera anterior del sistema coordinado, solo como referencia.
    do
    {
        rc=revisar();if(rc)return rc;
        if(Time_sec()-t>=HQ_PARK_WAIT) return HOME_TIMEOUT;
        rc=CheckDoneXYZABC();
        if(rc<0)return HOME_DISABLED;
    } while(!rc);
    */
    return 0;
}

int main(void)
{
    return ejecutarXYZ();
}
