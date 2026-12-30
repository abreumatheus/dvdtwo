#include "remote.h"

int remote_buttons(unsigned code)
{
    static const int dvd[128] = {
        [0x0b] = REMOTE_ENTER, [0x0e] = REMOTE_RETURN, [0x1a] = REMOTE_TITLE, [0x1b] = REMOTE_MENU,
        [0x30] = REMOTE_PREVIOUS, [0x31] = REMOTE_NEXT, [0x32] = REMOTE_PLAY, [0x33] = REMOTE_BACK, [0x34] = REMOTE_AHEAD,
        [0x38] = REMOTE_STOP, [0x39] = REMOTE_PAUSE, [0x54] = REMOTE_DISPLAY,
        [0x63] = REMOTE_SUBTITLE, [0x64] = REMOTE_AUDIO, [0x65] = REMOTE_ANGLE,
        [0x79] = 1 << 4, [0x7a] = 1 << 6, [0x7b] = 1 << 7, [0x7c] = 1 << 5  // up, down, left, right, as in libpad.h
    };
    const int n = (code >> 4 & 0x70) | (code >> 20 & 15);
    switch (code & 0xff0ff8ff) {
    case 0x0000d049: return dvd[n];
    case 0x0000d0da: return n == 0x50 ? REMOTE_SELECT : n > 0x50 && n < 0x60 ? 1 << (n - 0x50) : 0;  // in the order of libpad.h
    }
    return 0;
}
