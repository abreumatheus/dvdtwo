// Reads the disc in the PS2's own drive, ahead of what is asked for
#ifndef DISC_H
#define DISC_H

#include <tamtypes.h>

#define DISC_SLOTS 1024  // sectors: 2 MB, or 1.5 seconds of a DVD at its highest rate

int disc_start(void);               // waits for a disc. 0: not one that can be a DVD-Video disc
unsigned disc_size(void);           // how many sectors it has
int disc_read(void *arg, unsigned lbn, int sectors, void *to);  // for dvd_t: now, and waits for it. 0: failed

// The sectors of the film. Each one stays in memory until disc_free()
int disc_poll(void);                // call it often. Returns whether something came
int disc_get(unsigned lbn);         // where this sector is: a number below DISC_SLOTS, or -1: not yet. Asking for another one is a jump
u8 *disc_sector(int slot);
void disc_free(int slot);
void disc_drop(void);               // all of them
extern int disc_errors, disc_low;   // sectors that could not be read; the fewest that were ready when one was asked for

#endif
