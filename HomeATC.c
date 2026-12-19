#include "KMotionDef.h"
#include "MySpindleDefs.h"
#include "HQReference.h"

int main(void)
{
    int ok;
    if(!BeginAux()) return 1;
    ok=ReferenceATC();
    return FinishAux(ok);
}
