#include "ps.h"

int ps_pictures(const unsigned char *p, const unsigned char *end)
{
    int count = 0;
    while (end - p >= 4) {
        if (p[2] > 1) p += 3;
        else if (!p[2]) p++;
        else {
            count += !p[0] && !p[1] && !p[3];
            p += 3;
        }
    }
    return count;
}
