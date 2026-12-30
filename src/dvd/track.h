// Turns the sound of a film into slots of 1536 samples for the sound module, each at its time. No PS2 calls.
#ifndef TRACK_H
#define TRACK_H

#include "../common/ac3dec.h"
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
    ac3dec_t decoder;
    int stereo, continuous;   // AC-3 output choice, and whether the last decoded block can overlap the next
} track_t;

int track_kind(int stream);   // of pack_t; -1 if it can't go through the output
int track_output(const track_t *t);
int track_pending(const track_t *t);  // can the player drain another frame without reading more sectors?
void track_stereo(track_t *t, int on);
void track_start(track_t *t, int stream);

// time: p->time, in samples of 48 kHz on the clock of the sound
void track_add(track_t *t, const pack_t *p, int time);

// Makes the slot that starts at this time. 0 if there is not enough yet; with all it is made anyway, silent where nothing is
int track_slot(track_t *t, int start, sound_slot_t *slot, int all);

#endif
