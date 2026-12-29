// Turns the sound of a film into slots of 1536 samples for the optical output, each at its time. No PS2 calls.
#ifndef TRACK_H
#define TRACK_H

#include "../common/sound.h"
#include "pack.h"

#define TRACK_MARKS 32
#define TRACK_BYTES 131072

typedef struct {
    unsigned char data[TRACK_BYTES];
    int kind;                 // of common/sound.h
    int have;
    struct { int at, time; } marks[TRACK_MARKS];  // what starts there, or after it, has this time
    int marked, next;         // time of what comes next in data, if known
    int known;
} track_t;

int track_kind(int stream);   // of pack_t; -1 if it can't go through the output
void track_start(track_t *t, int stream);

// time: p->time, in samples of 48 kHz on the clock of the sound
void track_add(track_t *t, const pack_t *p, int time);

// Makes the slot that starts at this time. 0 if there is not enough yet; with all it is made anyway, silent where nothing is
int track_slot(track_t *t, int start, sound_slot_t *slot, int all);

#endif
