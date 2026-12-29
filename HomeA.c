#include "KMotionDef.h"
#include "MySpindleDefs.h"
#include "HQReference.h"

int main(void)
{
    int ok;
    if(!BeginAux()) return 1;
    if(CS0_axis_a!=A || !chan[A].Enable)
    {
        printf("HOME A inhibido. Encienda el 4o EJE en pantalla.\n");
        return FinishAux(0);
    }
    ok=ReferenceA();
    return FinishAux(ok);
}
