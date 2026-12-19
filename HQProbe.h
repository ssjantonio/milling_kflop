/* Palpadores de 1030 (Z) y 1031 (XY), contacto activo en cero.
 * No escribir el origen si falla el contacto, retirada o lectura de la PC.
 * Los topes de recorrido de esta biblioteca son maximos de vigilancia,
 * no sustituyen la comprobacion de distancias libres de la pieza. */
#ifndef HQ_PROBE
#define HQ_PROBE
#include "KflopToKMotionCNCFunctions.c"
#define PROBE_RADIUS_MM 1.5875
#define PLATE_MM 78.77
#define PROBE_X_MM 420.0
#define PROBE_Y_MM 160.0

/* Mantener la convencion G21 de las rutinas XY originales. En Z se
 * exige G21, para no grabar la altura en mm en una sesion en pulgadas. */
/* Comparacion positiva estricta. Conservar el rechazo de NaN y del
 * propio extremo del intervalo. No usar negacion de una comparacion. */
int ProbeOutside(double value,double limit)
{
    if(fast_fabs(value)<limit) return 0;
    return 1;
}

int WriteOrigin(int a,double correction)
{
    int fixture,units,tool,h,d;
    double machine;
    if(Cancelled() || CheckDone(a)!=1) return 0;
    if(a!=Z && MDI("G21")) return 0;
    if(GetMiscSettings(&units,&tool,&h,&d) || units!=CANON_UNITS_MM)
    {
        printf("Se necesita G21 para el palpado.\n");
        return 0;
    }
    if(GetFixtureIndex(&fixture) || Cancelled()) return 0;
    if(DoPCInt(PC_COMM_GET_MACHINE_COORDS,TMP) || Cancelled()) return 0;
    machine=GetUserDataDouble(TMP+a);
    if(ProbeOutside(machine,1000000.0)) return 0;
    SetUserDataDouble(TMP,machine+correction);
    if(Cancelled() || SetVars(5201+fixture*20+a,1,TMP)) return 0;
    if(DoPC(PC_COMM_UPDATE_FIXTURE))
    {
        printf("Origen enviado, actualizacion sin confirmar. Verificar DRO.\n");
        return 0;
    }
    return 1;
}

/* Primer contacto, retirada hasta liberar, separacion y segundo contacto
 * lento. Se conservan las velocidades y distancias originales. */
int TouchSide(int a,int dir,int external,int second)
{
    double max=PROBE_X_MM*XY_MM, v=1800, back=400, gap=80;
    if(second) gap=120;
    if(a==Y) max=PROBE_Y_MM*XY_MM;
    if(external) { v=1000; back=250; gap=80; }
    if(!ReadBit(BIT_CENTER)) return 0;
    if(!SeekHQ(a,BIT_CENTER,0,dir*v,max,max/v+5)) return 0;
    if(!SeekHQ(a,BIT_CENTER,1,-dir*back,5*XY_MM,10)) return 0;
    if(!TravelHQ(a,-dir*gap,200,1,BIT_CENTER)) return 0;
    return SeekHQ(a,BIT_CENTER,0,dir*40,2*gap,10);
}

/* Centro interior o exterior. El segundo lado se mide en sentido contrario.
 * Los movimientos de cruce exterior requieren z, ancho y segunda altura
 * en mm. No comenzar con una entrada activa. */
int ProbeXY(int a,int dir,int edge,int ext)
{
    double first,delta,z=0,w=0,z2=0,max=PROBE_X_MM;
    if(a==Y) max=PROBE_Y_MM;
    if(ext)
    {
        z=HQ_FLOAT(0);
        w=HQ_FLOAT(1);
        z2=HQ_FLOAT(2);
        if(!(z>0 && z<=320 && w>0 && w+6.35<=max && z2>=0 && z2<z && z+z2<=320)) return 0;
    }
    if(!TouchSide(a,dir,ext,0)) return 0;
    if(edge) return WriteOrigin(a,dir*PROBE_RADIUS_MM);
    first=chan[a].Position;
    if(ext)
    {
        /* El primer ascenso libera el palpador. No cruzar si sigue activo. */
        if(!TravelHQ(Z,z*Z_MM,1200,1,-1) || !ReadBit(BIT_CENTER)) return 0;
        if(!TravelHQ(a,w*XY_MM+2032,4000,1,BIT_CENTER)) return 0;
        if(!TravelHQ(Z,(-z+z2)*Z_MM,1500,1,BIT_CENTER)) return 0;
    }
    else if(!TravelHQ(a,-dir*80,200,1,-1) || !ReadBit(BIT_CENTER)) return 0;
    if(!TouchSide(a,-dir,ext,1)) return 0;
    if(ext)
    {
        if(!TravelHQ(Z,z*Z_MM,1500,1,-1) || !ReadBit(BIT_CENTER)) return 0;
    }
    delta=(first-chan[a].Position)/2.0;
    if(!ext && dir*delta<=0) return 0;
    if(ext && delta>=0) return 0;
    if(!TravelHQ(a,delta,ext?4000:1800,1,-1) || !ReadBit(BIT_CENTER)) return 0;
    return WriteOrigin(a,0);
}

/* Rechazar parametros no validos antes de mover y propagar fallo de X
 * en la operacion XY para no ejecutar una segunda busqueda. */
int ProbeStart(int a,int dir,int edge,int ext,int both)
{
    int ok;
    if(!BeginAux()) return 1;
    if(CheckDoneXYZABC()!=1) return FinishAux(0);
    if(!ReadBit(BIT_CENTER))
    {
        MsgBox("Sensor XY activo o desconectado",MB_OK|MB_ICONEXCLAMATION);
        return FinishAux(0);
    }
    ok=ProbeXY(a,dir,edge,ext);
    if(ok && both) ok=ProbeXY(Y,1,0,0);
    return FinishAux(ok);
}

/* Z mantiene la altura de placa y el ajuste opcional del programa original.
 * El registro de referencia usa la posicion tras liberar el sensor. */
int ProbeZ(void)
{
    int units,tool,h,d;
    double correction=HQ_FLOAT(0);
    if(!BeginAux()) return 1;
    if(CheckDoneXYZABC()!=1 || !ReadBit(BIT_Z_SENSOR) || GetMiscSettings(&units,&tool,&h,&d) ||
       units!=CANON_UNITS_MM || ProbeOutside(correction,320))
    {
        printf("Z: verificar sensor, G21 y ajuste.\n");
        return FinishAux(0);
    }
    if(correction<0) correction=0;
    if(!SeekHQ(Z,BIT_Z_SENSOR,0,-150,2000,20)) return FinishAux(0);
    if(!SeekHQ(Z,BIT_Z_SENSOR,1,10,50,8)) return FinishAux(0);
    if(!ReadBit(BIT_Z_SENSOR) || !WriteOrigin(Z,correction-PLATE_MM)) return FinishAux(0);
    return FinishAux(TravelHQ(Z,1600,1400,1,BIT_Z_SENSOR));
}
#endif
