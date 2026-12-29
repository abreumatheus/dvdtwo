// 1080i out of DVD pictures. The graphics chip has no room for a 1920x1080 picture, or to prepare one while it shows another.
// So each field (every other line, 60 times a second) is drawn anew, 960x540, in strips that follow the television's beam,
// and the chip's two read circuits, half a pixel apart, make 1920 columns out of it.
#ifndef HD_H
#define HD_H

#include <tamtypes.h>
#include "scale.h"

#define HD_W 720      // pictures in memory are always as wide as this, in blocks of 16x16 pixels, one row of 45 after another
#define HD_LINES 576  // the most
#define HD_BLOCK(x, y) (((y) / 16 * (HD_W / 16) + (x) / 16) * 256)
#define HD_FIELD 800  // samples of 48 kHz in a field

typedef struct {
    int time;        // when to show it, in samples
    int length;      // in tenths of a field
    short lines;     // 480 or 576
    char wide;       // 16:9
    char interlaced; // two pictures in one: every other line is 1/60 s (or 1/50 s) later
    char bottom_first;
} hd_picture_t;

int hd_init(void);                              // 0: no memory
void hd_clock(const volatile int *clock);       // samples; pictures wait for their time
void hd_unhurried(int on);                      // show what is queued without waiting
int hd_free(void);                              // is there a picture that can be filled?
u32 *hd_next(void);                             // which one. Write it back from the cache before hd_queue()
void hd_queue(const hd_picture_t *info);
void hd_flush(void);                            // forget the pictures that wait
int hd_waiting(void);                           // how many wait
int hd_again(void);                             // show the last one again: hd_shown() has been changed
u32 *hd_shown(void);                            // the last one queued

void hd_method(int method);                     // of scale.h
void hd_swap(int on);                           // in case the two fields come out the wrong way round
void hd_move(int dx, int dy);                   // the picture on the television; from its normal place
void hd_text(u32 *picture, int x, int y, int size, const char *s);  // letters of 8 times size pixels, on black

typedef struct {
    int late;        // pictures that came too late
    int torn;        // fields that the beam overtook
    int busy;        // most time that a field took the graphics chip, in microseconds, since the last call
    int low, high;   // how far pictures were from their time since then, in samples; + is late
} hd_stats_t;
void hd_stats(hd_stats_t *s);

#endif
