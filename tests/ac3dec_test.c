// ac3dec_test film.ac3 ffmpeg.raw : decodes the file to stereo without dynamic range control, and compares it with what
// ffmpeg makes of it: ffmpeg -drc_scale 0 -downmix stereo -i film.ac3 -f s16le ffmpeg.raw. [out.raw [nodither]]: also writes ours
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "../src/common/ac3dec.h"

static unsigned char *load(const char *path, long *n)
{
    FILE *f = fopen(path, "rb");
    unsigned char *p;
    assert(f);
    fseek(f, 0, SEEK_END); *n = ftell(f); fseek(f, 0, SEEK_SET);
    p = malloc(*n + 16);
    assert(p && fread(p, 1, *n, f) == (size_t)*n);
    fclose(f);
    return p;
}

int main(int argc, char **argv)
{
    static ac3dec_t d;
    long n, m, at = 0, frames = 0, bad = 0, i;
    assert(argc >= 3);
    unsigned char *film = load(argv[1], &n);
    short *ref = (short *)load(argv[2], &m), *out = malloc((n / 128 + 1) * AC3_SAMPLES * 4);
    double sxy = 0, sxx = 0, k, noise = 0, power = 0;
    assert(out);
    ac3dec_init(&d);
    d.drc = 0;
    d.dither = argc < 5;
    while (at + 6 <= n) {
        int size = ac3_size(film + at);
        if (!size || at + size > n) { at++; continue; }
        if (!ac3dec_frame(&d, film + at, out + frames * AC3_SAMPLES * 2)) bad++;
        frames++;
        at += size;
    }
    m /= 2;
    n = frames * AC3_SAMPLES * 2 < m ? frames * AC3_SAMPLES * 2 : m;
    for (i = 0; i < n; i++) { sxy += (double)out[i] * ref[i]; sxx += (double)out[i] * out[i]; }
    k = sxx ? sxy / sxx : 0;  // ffmpeg's mix may be scaled otherwise
    for (i = 0; i < n; i++) { double e = ref[i] - k * out[i]; noise += e * e; power += (double)ref[i] * ref[i]; }
    if (argc > 3) { FILE *f = fopen(argv[3], "wb"); fwrite(out, 2, n, f); fclose(f); }
    printf("%ld frames, %ld not decoded; ours times %.3f matches ffmpeg's to %.1f dB\n", frames, bad, k, 10 * log10(power / (noise + 1e-9)));
    free(film);
    free(out);
    free(ref);
    return bad || !frames || m != frames * AC3_SAMPLES * 2 || !power || k <= 0 || 10 * log10(power / (noise + 1e-9)) < 40;
}
