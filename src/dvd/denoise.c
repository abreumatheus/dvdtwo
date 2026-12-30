// Display-only luma filter before the IPU converts to RGB. Each 384-byte
// macroblock holds 16 rows of 16 Y samples, then two 8x8 chroma planes.
#include <kernel.h>
#include "denoise.h"

extern void denoise_block(void *to, const void *from, const void *left, const void *right,
                          const void *above, const void *below, int step);

// The black border disables filtering at the picture edges. A field uses
// neighbours two lines away, never pixels from a different instant.
static const unsigned char border[256] __attribute__((aligned(64)));

void denoise(void *to, const void *from, int cols, int rows, int fields)
{
    const int stride = cols * 384, step = fields ? 32 : 16;
    const unsigned char *p = from;
    unsigned char *q = to;

    // The decoder writes through the uncached alias. Discard stale lines
    // before reading through the cache, then publish only the display copy.
    InvalidDCache((void *)p, (void *)(p + rows * stride));
    for (int y = 0; y < rows; y++) for (int x = 0; x < cols; x++, p += 384, q += 384) {
        const unsigned char *left = x ? p - 384 : border;
        const unsigned char *right = x + 1 < cols ? p + 384 : border;
        const unsigned char *above = (y ? p - stride : border) + 256 - step;
        const unsigned char *below = y + 1 < rows ? p + stride : border;

        denoise_block(q, p, left, right, above, below, step);
    }
    SyncDCache(to, q);
}
