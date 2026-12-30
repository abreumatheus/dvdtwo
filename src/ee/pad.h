#ifndef PAD_H
#define PAD_H

const char *pad_start(void);  // after sound_start(). NULL, or what went wrong
int pad_pressed(void);        // whether Start or Cross went down since the last call, on the controller in port 1 or the remote control
int pad_new(int *held);        // all buttons (of libpad.h and remote.h) that went down since then, and all that are down

#endif
