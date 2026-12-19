#include "KMotionDef.h"
#include "MySpindleDefs.h"
#include "HQSpindle.h"

int main(void)
{
    /* 1 = M3, -1 = M4, 0 = actualizar S. */
    return SpindleCommand(-1);
}
