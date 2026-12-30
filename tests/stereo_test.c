// Feed the same AC-3 frames directly and through the DVD track queue. Exercise
// a cell boundary in the middle of a frame, a gap, a seek and both output modes.
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../src/dvd/track.h"

static track_t track;
static sound_slot_t slot;
static ac3dec_t reference;
static short pcm[2 * AC3_SAMPLES];
static unsigned char frame[AC3_MAX], burst[AC3_BURST];

int main(int argc, char **argv)
{
    FILE *file = argc == 2 ? fopen(argv[1], "rb") : NULL;
    int n = 0, start = 0;
    assert(file);
    track_start(&track, 0x80);
    assert(track_output(&track) == SOUND_AC3);
    while (fread(frame, 1, 8, file) == 8) {
        int size = ac3_size(frame);
        assert(size >= 8 && fread(frame + 8, 1, size - 8, file) == (size_t)size - 8);
        if (n == 1 || n == 12) {
            track_stereo(&track, 1);
            ac3dec_init(&reference);
        }
        if (n == 10) track_stereo(&track, 0);
        if (n == 20) {
            track_start(&track, 0x80);
            ac3dec_init(&reference);
        }
        if (n == 30) {
            assert(track_slot(&track, start, &slot, 1));
            assert(slot.kind == SOUND_PCM && !slot.size);
            start += SOUND_SAMPLES;
            ac3dec_init(&reference);
        }
        pack_t p = {.timed = 1, .data = frame, .size = size / 2};
        track_add(&track, &p, start);
        assert(!track_pending(&track) && !track_slot(&track, start, &slot, 0));
        p.timed = 0;
        p.data += p.size;
        track_add(&track, &p, start);
        assert(track_pending(&track) && track_slot(&track, start, &slot, 0));
        if (n == 0 || n == 10 || n == 11) {
            int bytes = ac3_burst(burst, frame, size);
            assert(slot.kind == SOUND_AC3 && slot.size == (unsigned)bytes);
            assert(!memcmp(slot.data, burst, bytes));
        } else {
            assert(ac3dec_frame(&reference, frame, pcm));
            assert(slot.kind == SOUND_PCM && slot.size == sizeof pcm);
            assert(!memcmp(slot.data, pcm, sizeof pcm));
        }
        assert(!track.have);
        start += SOUND_SAMPLES;
        n++;
    }
    fclose(file);
    assert(n > 31);
    track_start(&track, 0x88);
    assert(track_output(&track) == SOUND_DTS);
    track_start(&track, 0xa0);
    assert(track_output(&track) == SOUND_PCM);
    printf("Stereo and passthrough OK across %d split frames\n", n);
    return 0;
}
