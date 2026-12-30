// The buttons of the PS2's DVD remote control. No PS2 calls, so it is also tested on the computer
#ifndef REMOTE_H
#define REMOTE_H

enum {  // next to the 16 buttons of libpad.h. The remote sends one button at a time, so its SELECT can't be held and is one of these
    REMOTE_SELECT = 1 << 16, REMOTE_PLAY = 1 << 17, REMOTE_PAUSE = 1 << 18, REMOTE_STOP = 1 << 19,
    REMOTE_PREVIOUS = 1 << 20, REMOTE_NEXT = 1 << 21, REMOTE_BACK = 1 << 22, REMOTE_AHEAD = 1 << 23,
    REMOTE_TITLE = 1 << 24, REMOTE_MENU = 1 << 25, REMOTE_RETURN = 1 << 26, REMOTE_ENTER = 1 << 27,
    REMOTE_AUDIO = 1 << 28, REMOTE_SUBTITLE = 1 << 29, REMOTE_ANGLE = 1 << 30,
    REMOTE_DISPLAY = -0x7fffffff - 1  // bit 31
};

int remote_buttons(unsigned code);  // of a code of librm.h. 0: a button that does nothing here

#endif
