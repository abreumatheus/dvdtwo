#include <math.h>
#include "scale.h"

const typeof(scale_steps[0]) scale_steps[SCALE_STEPS] = {
    {0, SCALE_SET}, {1, SCALE_TOWARDS}, {-2, SCALE_TOWARDS}, {3, SCALE_TOWARDS}, {-1, SCALE_AWAY}, {2, SCALE_AWAY},
};

static float kernel(float x, int method)
{
    const float pi = 3.14159265f;
    x = fabsf(x);
    if (method == SCALE_SMOOTH) return x < 1 ? 1 - x : 0;
    if (method == SCALE_SHARP) return x < 1 ? (x - 2) * x * x + 1 : x < 2 ? ((-x + 5) * x - 8) * x + 4 : 0;  // cubic, a = -1
    if (x < 1e-4f) return 1;
    return x < 3 ? 3 * sinf(pi * x) * sinf(pi * x / 3) / (pi * pi * x * x) : 0;
}

static void steps(unsigned char weight[SCALE_STEPS], const float k[6])  // k: of taps -2 to 3
{
    float sum = 0;
    int i;
    for (i = 0; i < SCALE_STEPS; i++) {
        float w = k[scale_steps[i].tap + 2];
        sum += w;
        weight[i] = (int)(fabsf(w) / sum * 128 + 0.5f);
    }
}

void scale_weights(unsigned char weight[SCALE_STEPS], float offset, int method)
{
    float k[6];
    int i;
    for (i = 0; i < 6; i++) k[i] = kernel(i - 2 - offset, method);
    steps(weight, k);
}

void scale_columns(unsigned char weight[SCALE_STEPS], int x, int method)
{
    // For 1/8 and 3/8 past a texel; 5/8 and 7/8 are their mirror images. These six come closest to the exact shift divided by
    // the blur, cos(pi * 0.375 * f) squared, for f up to 0.35 of a texel (least squares: hd_check.py works them out).
    // Past that there is more noise to gain than detail
    static const float tuned[2][6] = {{0.0341f, -0.1508f, 1.0616f, 0.0907f, -0.0540f, 0.0183f}, {0.0591f, -0.2188f, 0.8187f, 0.4611f, -0.1710f, 0.0508f}};
    float centre = (x + 0.5f) * 0.75f - 0.5f, offset = centre - floorf(centre), k[6];
    int i, mirror = offset > 0.5f, near = (mirror ? 1 - offset : offset) < 0.25f;
    if (method != SCALE_LANCZOS) { scale_weights(weight, offset, method); return; }
    for (i = 0; i < 6; i++) k[i] = tuned[!near][mirror ? 5 - i : i];
    steps(weight, k);
}
