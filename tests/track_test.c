// The sound of a film as the optical output gets it: track_test film.vob stream [hole | late] > out.raw
// Without a hole it has to be what ffmpeg makes of the same track (disc_test.sh). hole: leaves out the packs from second 4 to 6,
// adds 10 seconds to the disc's time from second 10 on, and checks that everything else is still at its time.
// late: starts 0.2 s after the first sound, as after a jump. What is too late is left out, but no silence may take its place
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/dvd/track.h"

static sound_slot_t slot;
static int silent, slots;

static void out(void)
{
    if (!slot.size) silent++;
    memset(slot.data + slot.size, 0, SOUND_BYTES - slot.size);
    fwrite(slot.data, 1, SOUND_BYTES, stdout);
    slots++;
}

int main(int argc, char **argv)
{
    static unsigned char sector[2048];
    static track_t t;
    FILE *f = argc > 2 ? fopen(argv[1], "rb") : NULL;
    int stream, hole = argc > 3 && !strcmp(argv[3], "hole"), late = argc > 3 && !hole, start = late ? 9600 : 0;
    unsigned zero = 0;
    int known = 0;
    assert(f);
    stream = strtol(argv[2], NULL, 0);
    track_start(&t, stream);
    while (fread(sector, 2048, 1, f) == 1) {
        pack_t p;
        int time;
        pack_open(&p, sector);
        if (p.kind != PACK_SOUND || p.stream != stream) continue;
        if (!known) { assert(p.timed); zero = p.time; known = 1; }
        time = (long long)(int)(p.time - zero) * 8 / 15;
        if (hole && p.timed && time > 4 * 48000 && time < 6 * 48000) {
            while (track_slot(&t, start, &slot, 1) && start < time - 1536) { out(); start += SOUND_SAMPLES; }  // what the player does when time runs out
            continue;
        }
        if (hole && p.timed && time > 10 * 48000) time += 10 * 48000;
        track_add(&t, &p, time);
        while (track_slot(&t, start, &slot, 0)) { out(); start += SOUND_SAMPLES; }
    }
    while (track_pending(&t) && track_slot(&t, start, &slot, 1)) { out(); start += SOUND_SAMPLES; }
    assert(!late || !silent);
    fprintf(stderr, "track %02x: %d slots, %d silent\n", stream, slots, silent);
    return 0;
}
