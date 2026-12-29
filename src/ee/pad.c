#include <libpad.h>
#include <loadfile.h>
#include <tamtypes.h>
#include "pad.h"

extern u8 sio2man_irx[], sio2man_irx_end[], padman_irx[], padman_irx_end[];

static u8 area[256] __attribute__((aligned(64)));
static int started;

const char *pad_start(void)
{
    int result = 0;
    if (SifExecModuleBuffer(sio2man_irx, sio2man_irx_end - sio2man_irx, 0, NULL, &result) < 0 || result & 1
        || SifExecModuleBuffer(padman_irx, padman_irx_end - padman_irx, 0, NULL, &result) < 0 || result & 1
        || padInit(0) < 0 || !padPortOpen(0, 0, area)) return "The controller module did not start";
    started = 1;
    return NULL;
}

int pad_new(int *held)
{
    static int before;
    struct padButtonStatus pad = {0};
    int state, now, pressed;
    if (held) *held = before;
    if (!started) return 0;
    state = padGetState(0, 0);
    if ((state != PAD_STATE_STABLE && state != PAD_STATE_FINDCTP1) || padRead(0, 0, &pad) < 4 || pad.ok) return 0;
    now = ~pad.btns & 0xffff;
    pressed = now & ~before;
    before = now;
    if (held) *held = now;
    return pressed;
}

int pad_pressed(void) { return (pad_new(NULL) & (PAD_START | PAD_CROSS)) != 0; }
