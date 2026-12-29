// optical.c with a film's sound, pauses, slots that run out and changes of kind: optical_test film.ac3 out.spdif
// Checks that whole slots come out one after the other, with each one of the film once and in order, and that the clock is right
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/common/ac3.h"
#include "../src/common/dts.h"
#include "../src/common/optical.h"
#include "../src/common/silence.h"

static unsigned char out[OPTICAL_HALF], got[SOUND_BYTES], want[SOUND_BYTES];

int main(int argc, char **argv)
{
    static unsigned char film[1 << 23];
    static sound_slot_t slots[SOUND_SLOTS], sent[8192];
    static int at[8192];
    sound_control_t c = {0};
    optical_t o = {0};
    int frames = 0, next = 0, silent = 0, pauses = 0, dry = 0, n, i, have = 0, clock = 0, changes = 0, kind = 0;
    FILE *f = argc == 3 ? fopen(argv[1], "rb") : NULL, *to = f ? fopen(argv[2], "wb") : NULL;
    assert(f && to);
    n = fread(film, 1, sizeof film, f);
    for (i = 0; i < n && frames < 8191; i += ac3_size(film + i)) at[frames++] = i;
    at[frames] = i;
    srand(1);
    while (next < frames) {
        int pcm = o.pcm;
        if (rand() % 300 == 0) { c.play = !c.play; pauses += !c.play; }  // at any point of a slot
        if (rand() % 500 == 0) dry = 400;                               // the slots run out
        if (dry) dry--;
        while (!dry && c.written < (unsigned)frames && c.written - o.slot < SOUND_SLOTS) {
            sound_slot_t *s = &slots[c.written % SOUND_SLOTS];
            if (c.written > 300 && rand() % 60 == 0) kind = rand() % 3;
            s->kind = kind;
            s->size = SOUND_BYTES;
            if (kind == SOUND_AC3) s->size = ac3_burst(s->data, film + at[c.written], at[c.written + 1] - at[c.written]);
            else for (i = 0; i < SOUND_BYTES; i++) s->data[i] = rand() | 1;
            sent[c.written++] = *s;
        }
        i = optical_fill(&o, &c, slots, out);
        assert(i >= clock && i <= clock + 512);
        clock = i;
        if (o.pcm != pcm) {  // the half before was zeros, and so is this one
            assert(have);
            changes++;
        }
        if (o.pcm) for (i = 0; i < 512; i++) memcpy(got + have + 4 * i, out + i / 256 * 1024 + i % 256 * 2, 2), memcpy(got + have + 4 * i + 2, out + i / 256 * 1024 + 512 + i % 256 * 2, 2);
        else {
            memcpy(got + have, out, 512);
            memcpy(got + have + 512, out + 1024, 512);
            for (i = 0; i < 512; i++) assert(!out[512 + i] && !out[1536 + i]);
        }
        have += o.pcm ? 2048 : 1024;
        if (have < SOUND_BYTES) continue;
        assert(have == SOUND_BYTES);
        have = 0;
        fwrite(got, 1, sizeof got, to);
        memset(want, 0, sizeof want);
        if (!o.playing) {
            if (!o.changing && o.kind == SOUND_AC3) ac3_burst(want, silence_frame, sizeof silence_frame);
            if (!o.changing && o.kind == SOUND_DTS) for (i = 0; i < 3; i++) dts_silence(want + i * DTS_BURST);
            assert(!memcmp(got, want, sizeof want));
            silent++;
            continue;
        }
        assert(o.kind == (int)sent[next].kind);
        memcpy(want, sent[next].data, sent[next].size);
        assert(!memcmp(got, want, sizeof want));
        next++;
        assert(clock == next * SOUND_SAMPLES - (o.pcm ? 1024 : 512));  // two halves are still on their way
    }
    assert(o.gaps && pauses && silent && changes);
    printf("ok, %d slots of the film, %d silent ones, %d pauses, ran out %u times, %d changes to samples and back\n", next, silent, pauses, o.gaps, changes);
    return 0;
}
