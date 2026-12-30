#include <libcdvd.h>
#include <libpad.h>
#include <librm.h>
#include <loadfile.h>
#include <tamtypes.h>
#include "../common/remote.h"
#include "pad.h"
#include "util.h"

extern u8 sio2man_irx[], sio2man_irx_end[], padman_irx[], padman_irx_end[];
extern u8 rmman_irx[], rmman_irx_end[], rmman2_irx[], rmman2_irx_end[];

static u8 area[256] __attribute__((aligned(64))), remote_area[2][256] __attribute__((aligned(64)));
static int started, remotes;  // remotes: how many places to look for one

// Consoles from SCPH-50000 on have the receiver inside, and are asked through the disc controller. The others have it in a
// controller port. dvdtwo also works without
static void remote_start(void)
{
    u8 version[16] = {0x80}, zero = 0;
    int inside, result = 0, i;
    inside = sceCdApplySCmd(0x03, &zero, 1, version) && !(version[0] & 0x80) && version[1] >= 5;
    if ((inside ? SifExecModuleBuffer(rmman2_irx, rmman2_irx_end - rmman2_irx, 0, NULL, &result)
                : SifExecModuleBuffer(rmman_irx, rmman_irx_end - rmman_irx, 0, NULL, &result)) < 0 || result & 1
        || RMMan_Init() <= 0) { note("No remote control"); return; }
    for (i = 0; i < (inside ? 1 : 2) && RMMan_Open(i, 0, remote_area[i]); i++) remotes++;
    note("Remote control: %s, %d", inside ? "inside" : "ports", remotes);
}

const char *pad_start(void)
{
    int result = 0;
    if (SifExecModuleBuffer(sio2man_irx, sio2man_irx_end - sio2man_irx, 0, NULL, &result) < 0 || result & 1
        || SifExecModuleBuffer(padman_irx, padman_irx_end - padman_irx, 0, NULL, &result) < 0 || result & 1
        || padInit(0) < 0 || !padPortOpen(0, 0, area)) return "The controller module did not start";
    started = 1;
    remote_start();
    return NULL;
}

int pad_new(int *held)
{
    static int before, port;
    struct padButtonStatus pad = {0};
    int state, now, pressed, i;
    if (held) *held = before;
    if (!started) return 0;
    state = padGetState(0, 0);
    if ((state == PAD_STATE_STABLE || state == PAD_STATE_FINDCTP1) && padRead(0, 0, &pad) >= 4 && !pad.ok) port = ~pad.btns & 0xffff;
    now = port;
    for (i = 0; i < remotes; i++) {
        // In port 1 the receiver is a controller too. Then a button comes both ways, and counts once
        struct remote_data remote = {0};
        RMMan_Read(i, 0, &remote);
        if (remote.status == RM_KEYPRESSED) now |= remote_buttons(remote.button);
    }
    pressed = now & ~before;
    before = now;
    if (held) *held = now;
    return pressed;
}

int pad_pressed(void) { return (pad_new(NULL) & (PAD_START | PAD_CROSS)) != 0; }
