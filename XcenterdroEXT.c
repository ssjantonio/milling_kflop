#include "KMotionDef.h"
#include "MySpindleDefs.h"
#include "HQProbe.h"

int main(void)
{
    /* Eje, sentido, solo orilla, medida exterior, ambos ejes. */
    return ProbeStart(X,1,0,1,0);
}
