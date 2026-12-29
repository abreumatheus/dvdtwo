// scale.c with the arithmetic of the graphics chip, against the same filters in floating point
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "../src/dvd/scale.h"

static int clamp(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }

int main(void)
{
    static const int sizes[][2] = {{720, 960}, {704, 960}, {352, 960}, {720, 720}, {480, 1080}, {576, 1080}, {240, 1080}, {288, 1080}, {720, 960}};  // the last one with scale_columns()
    static const char *const names[] = {"Lanczos", "sharp", "smooth"};
    int method, k, x, i, kind;
    for (method = 0; method < SCALE_METHODS; method++) for (k = 0; k < 9; k++) {
        int from = sizes[k][0], to = sizes[k][1], count = 0, plain = 0, used = 0;
        double error = 0, off = 0, turned = 0;
        for (kind = 0; kind < 258; kind++) {  // plain areas of each brightness, hard edges, noise
            static int in[1024];
            for (x = 0; x < from; x++) in[x] = kind < 256 ? kind : kind == 256 ? (x / 7 & 1) * 255 : rand() & 255;
            for (x = 0; x < to; x++) {
                unsigned char w[SCALE_STEPS];
                double ideal = 0, centre = (x + 0.5) * from / to - 0.5;
                int d = 0, n = 0, base = floor(centre);  // n: the same with the negative
                if (k < 8) scale_weights(w, centre - base, method);
                else scale_columns(w, x, method);
                for (i = 0; i < SCALE_STEPS; i++) {
                    int at = base + scale_steps[i].tap, s = in[at < 0 ? 0 : at >= from ? from - 1 : at];
                    double v = w[i] / 128.0;
                    assert(w[i] <= 128);
                    if (w[i]) used |= 1 << i;
                    switch (scale_steps[i].op) {
                    case SCALE_SET: assert(!i && w[i] == 128); d = ideal = s; n = 255 - s; break;
                    case SCALE_TOWARDS: d = clamp(d + ((s - d) * w[i] >> 7)); n = clamp(n + ((255 - s - n) * w[i] >> 7)); ideal += (s - ideal) * v; break;
                    case SCALE_AWAY: d = clamp(d + ((d - s) * w[i] >> 7)); n = clamp(n + ((n - 255 + s) * w[i] >> 7)); ideal += (ideal - s) * v; break;
                    }
                }
                ideal = ideal < 0 ? 0 : ideal > 255 ? 255 : ideal;
                if (kind < 256) { if (abs(d - kind) > plain) plain = abs(d - kind); if (abs(255 - n - kind) > plain) plain = abs(255 - n - kind); }
                else { error += (d - ideal) * (d - ideal); off += d - ideal; turned += 255 - n - ideal; count++; }
            }
        }
        printf("%-7s %3d to %4d: %d steps, plain areas within %d, edges and noise %+.2f on average, %+.2f by the negative, %.2f rms\n",
               names[method], from, to, __builtin_popcount(used), plain, off / count, turned / count, sqrt(error / count));
        assert(!plain && sqrt(error / count) < 4 && fabs(off + turned) / count < 0.3);
    }
    // On screen, with the blur of the two read circuits, detail must keep its contrast. Plain Lanczos leaves 73% of the finest of these
    for (i = 1; i <= 3; i++) {
        double f = i * 0.125, blur = pow(cos(M_PI * 0.375 * f), 2), left[2] = {0, 0};
        for (x = 0; x < 4; x++) for (k = 0; k < 2; k++) {
            unsigned char w[SCALE_STEPS];
            double centre = (x + 0.5) * 0.75 - 0.5, re = 0, im = 0;
            int s;
            if (k) scale_columns(w, x, SCALE_LANCZOS); else scale_weights(w, centre - floor(centre), SCALE_LANCZOS);
            for (s = 0; s < SCALE_STEPS; s++) {
                double v = w[s] / 128.0 * (scale_steps[s].op == SCALE_AWAY ? -1 : 1), a = 2 * M_PI * f * (scale_steps[s].tap - (centre - floor(centre)));
                re += (cos(a) - re) * v; im += (sin(a) - im) * v;
            }
            left[k] += hypot(re, im) * blur / 4;
        }
        printf("detail of %d/4 of the finest, across: %.0f%% of its contrast, %.0f%% without the tuning\n", i, left[1] * 100, left[0] * 100);
        assert(left[1] > 0.85 && left[1] < 1.05);
    }
    puts("ok");
    return 0;
}
