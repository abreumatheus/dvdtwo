// What goes to the optical output: sound of the film, or silence of the same kind, which keeps the receiver in Dolby Digital
// or DTS. One slot always ends before the next starts. No PS2 calls, so it is also tested on the Mac.
#ifndef OPTICAL_H
#define OPTICAL_H

#include "sound.h"

#define OPTICAL_HALF 2048  // bytes. A bitstream takes them twice as fast as samples do: they carry 256 samples of it, 5.3 ms,
                           // and are half empty. Of samples they carry 512: 256 of the left channel, then the right one, twice

typedef struct {
    unsigned int slot, gaps;    // the next slot; times that they ran out while playing
    int at, playing;            // bytes of the slot that are done; whether it is one of the film
    int samples, before;        // of the film so far; in the half before this one
    int kind, changing;         // of what goes out now; it changes, with one slot of zeros in between
    int pcm;                    // whether this half is samples. When it changes, both halves are zeros
} optical_t;

// Fills the half that goes out next. Returns the samples of the film that have come out by now
int optical_fill(optical_t *o, const volatile sound_control_t *c, const sound_slot_t *slots, unsigned char *to);

#endif
