#include "probe.h"
#include "mission.h"

extern float Scr_GetFloat(unsigned);
static SpPresentation *ui;

void CallsSunStart(SpPresentation *data) { ui = data; }

void CallsSetSun(void)
{
    for (unsigned i = 0; i < 3; ++i) {
        float c = Scr_GetFloat(i);
        if (!isfinite(c) || c < 0) Failure("sunlight",i);
        ui->sunColor[i] = c;
    }
    ui->sunOverride = 1;
}

void CallsResetSun(void)
{
    ui->sunOverride = 0;
    memset(ui->sunColor,0,sizeof(ui->sunColor));
}
