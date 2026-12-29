#ifndef SOUND_EE_H
#define SOUND_EE_H

#include <tamtypes.h>
#include "../common/sound.h"

const char *sound_start(void);  // after the IOP has been reset. NULL, or what went wrong
int sound_room(void);           // frames that fit
sound_slot_t *sound_slot(void); // fill this,
void sound_send(void);          // and then send it
int sound_end(void);            // what the clock will say when all of it has been played
void sound_drop(void);          // forgets what waits. Only when it has not been playing for 50 ms
int sound_play(int on);         // returns what it was. Off, the clock stands still
u32 sound_gaps(void);           // times that it ran out of frames
extern const volatile int *sound_played;  // samples that have come out: the clock

#endif
