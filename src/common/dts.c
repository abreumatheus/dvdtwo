#ifdef _IOP
#include <sysclib.h>
#else
#include <string.h>
#endif
#include "dts.h"
#include "silent_dts.h"

int dts_size(const unsigned char *f)
{
    int size = ((f[5] & 3) << 12 | f[6] << 4 | f[7] >> 4) + 1, blocks = ((f[4] & 1) << 6 | f[5] >> 2) + 1;
    if (f[0] != 0x7f || f[1] != 0xfe || f[2] != 0x80 || f[3] != 1 || blocks * 32 != DTS_SAMPLES || size < 96 || size > DTS_MAX) return 0;
    return size;
}

void dts_burst(unsigned char *out, const unsigned char *f, int size)
{
    int i;
    memset(out, 0, DTS_BURST);
    out[0] = 0x72; out[1] = 0xf8; out[2] = 0x1f; out[3] = 0x4e;
    out[4] = 11;        // DTS, 512 samples
    out[6] = size * 8;  // in bits
    out[7] = size * 8 >> 8;
    for (i = 0; i < size; i++) out[8 + (i ^ 1)] = f[i];  // the other way round, as samples are
}

void dts_silence(unsigned char *out) { dts_burst(out, silent_dts, sizeof silent_dts); }
