// The subtitles of a film, as raw pictures on grey: spu_test film.vob stream seconds... > out.rgb   (stream: 0x20 and up)
// To compare by eye or by number with what ffmpeg draws over the same film
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/dvd/pack.h"
#include "../src/dvd/spu.h"

int main(int argc, char **argv)
{
    static unsigned char sector[2048], palette[64];
    static spu_t s, shown;
    static unsigned picture[720 * 576];
    FILE *f = argc > 3 ? fopen(argv[1], "rb") : NULL;
    int stream, i, n, x, y;
    unsigned time = 0;
    assert(f);
    stream = strtol(argv[2], NULL, 0);
    for (i = 0; i < 16; i++) { palette[4 * i + 1] = 16 + i * 14; palette[4 * i + 2] = 128 + i * 5; palette[4 * i + 3] = 128 - i * 5; }
    for (n = 3; n < argc; n++) {
        unsigned at = atof(argv[n]) * 90000;
        spu_look_t look;
        int have = 0;
        rewind(f);
        s.have = 0;
        while (fread(sector, 2048, 1, f) == 1) {
            pack_t p;
            pack_open(&p, sector);
            if (p.kind != PACK_SUBTITLE || p.stream != stream) continue;
            if (p.timed) { if (p.time > at) break; if (!s.have) time = p.time; }
            if (spu_add(&s, p.data, p.size)) { shown = s; have = 1; s.have = 0; }
        }
        for (i = 0; i < 720 * 576; i++) picture[i] = 0x808080;
        memset(&look, 0, sizeof look);
        if (have) spu_look(&shown, at - time, &look);
        fprintf(stderr, "%s s: on %d, from %.2f, (%d,%d)-(%d,%d), colours %d %d %d %d, contrast %d %d %d %d\n", argv[n], look.on, time / 90000.0,
                look.x0, look.y0, look.x1, look.y1, look.colour[0], look.colour[1], look.colour[2], look.colour[3],
                look.contrast[0], look.contrast[1], look.contrast[2], look.contrast[3]);
        if (look.on) spu_draw(&shown, &look, palette, NULL, picture, 480);
        for (y = 0; y < 480; y++) for (x = 0; x < 720; x++) fwrite(&picture[(y / 16 * 45 + x / 16) * 256 + y % 16 * 16 + x % 16], 3, 1, stdout);
    }
    return 0;
}
