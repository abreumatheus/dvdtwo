#include "ac3.h"

int ac3_size(const unsigned char *f)
{
    static const short kbps[] = {32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 384, 448, 512, 576, 640};
    if (f[0] != 0x0b || f[1] != 0x77 || f[4] >> 6 || (f[4] & 63) >= 38 || f[5] >> 3 > 10) return 0;
    return kbps[(f[4] & 63) / 2] * 4;
}

int ac3_burst(unsigned char *out, const unsigned char *f, int size)
{
    int i;
    out[0] = 0x72; out[1] = 0xf8; out[2] = 0x1f; out[3] = 0x4e;
    out[4] = 1;           // Dolby Digital
    out[5] = f[5] & 7;    // kind of programme
    out[6] = size * 8;    // in bits
    out[7] = size * 8 >> 8;
    for (i = 0; i < size; i += 2) {  // the other way round, as samples are
        out[8 + i] = f[i + 1];
        out[9 + i] = f[i];
    }
    return AC3_HEAD + size;
}
