// The codes of librm.h become the right buttons, and all others none
#include <assert.h>
#include <stdio.h>
#include "../src/common/remote.h"

int main(void)
{
    static const struct { unsigned code; int button; } known[] = {
        {0x00B0D049, REMOTE_ENTER}, {0x00E0D049, REMOTE_RETURN}, {0x00A0D149, REMOTE_TITLE}, {0x00B0D149, REMOTE_MENU},
        {0x0000D349, REMOTE_PREVIOUS}, {0x0010D349, REMOTE_NEXT}, {0x0020D349, REMOTE_PLAY}, {0x0030D349, REMOTE_BACK},
        {0x0040D349, REMOTE_AHEAD}, {0x0080D349, REMOTE_STOP}, {0x0090D349, REMOTE_PAUSE}, {0x0040D549, REMOTE_DISPLAY},
        {0x0030D649, REMOTE_SUBTITLE}, {0x0040D649, REMOTE_AUDIO}, {0x0050D649, REMOTE_ANGLE},
        {0x0090D749, 0x0010}, {0x00A0D749, 0x0040}, {0x00B0D749, 0x0080}, {0x00C0D749, 0x0020},  // up, down, left, right
        {0x0000D5DA, REMOTE_SELECT}, {0x0010D5DA, 0x0002}, {0x0020D5DA, 0x0004}, {0x0030D5DA, 0x0008},  // L3, R3, START
        {0x0040D5DA, 0x0010}, {0x0050D5DA, 0x0020}, {0x0060D5DA, 0x0040}, {0x0070D5DA, 0x0080},  // up, right, down, left
        {0x0080D5DA, 0x0100}, {0x0090D5DA, 0x0200}, {0x00A0D5DA, 0x0400}, {0x00B0D5DA, 0x0800},  // L2, R2, L1, R1
        {0x00C0D5DA, 0x1000}, {0x00D0D5DA, 0x2000}, {0x00E0D5DA, 0x4000}, {0x00F0D5DA, 0x8000}   // triangle, circle, cross, square
    };
    const int count = sizeof known / sizeof *known;
    int i, found = 0;
    unsigned code;
    for (i = 0; i < count; i++) assert(remote_buttons(known[i].code) == known[i].button);
    for (code = 0; code < 1 << 24; code++) found += remote_buttons(code) != 0;
    assert(found == count);
    assert(!remote_buttons(0xffffffff));
    puts("ok");
    return 0;
}
