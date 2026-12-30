#include <math.h>
#include "scale.h"

const typeof(scale_steps[0]) scale_steps[SCALE_STEPS] = {
    {0, SCALE_SET}, {1, SCALE_TOWARDS}, {-2, SCALE_TOWARDS}, {3, SCALE_TOWARDS}, {-1, SCALE_AWAY}, {2, SCALE_AWAY},
    {-3, SCALE_AWAY}, {4, SCALE_AWAY},
};

static float kernel(float x, int method)
{
    const float pi = 3.14159265f;
    x = fabsf(x);
    if (method == SCALE_SMOOTH) return x < 1 ? 1 - x : 0;
    if (method == SCALE_SHARP) return x < 1 ? (x - 2) * x * x + 1 : x < 2 ? ((-x + 5) * x - 8) * x + 4 : 0;  // cubic, a = -1
    if (x < 1e-4f) return 1;
    if (method == SCALE_DETAIL) return x < 4 ? 4 * sinf(pi * x) * sinf(pi * x / 4) / (pi * pi * x * x) : 0;
    return x < 3 ? 3 * sinf(pi * x) * sinf(pi * x / 3) / (pi * pi * x * x) : 0;
}

static void steps(unsigned char weight[SCALE_STEPS], const float k[SCALE_STEPS])  // taps -3 to 4
{
    float sum = 0;
    int i;
    for (i = 0; i < SCALE_STEPS; i++) {
        float w = k[scale_steps[i].tap + 3];
        sum += w;
        weight[i] = (int)(fabsf(w) / sum * 128 + 0.5f);
    }
}

void scale_weights(unsigned char weight[SCALE_STEPS], float offset, int method)
{
    float k[SCALE_STEPS];
    int i;
    for (i = 0; i < SCALE_STEPS; i++) k[i] = kernel(i - 3 - offset, method);
    steps(weight, k);
}

void scale_rows(scale_row_t rows[SCALE_ROWS], int height, int odd, int kind, int method)
{
    // 480/540 = 8/9 and 576/540 = 16/15. After one period only the
    // source line changes. Sampling a single field halves the advance.
    int period = height == 480 ? 9 : 15, advance = (height == 480 ? 8 : 16) / (kind ? 2 : 1);
    int y;
    for (y = 0; y < period; y++) {
        float centre = (2 * y + odd + 0.5f) * height / 1080 - 0.5f;
        if (kind) centre = (centre - (kind - 1)) / 2;
        rows[y].base = (int)floorf(centre);
        scale_weights(rows[y].weight, centre - rows[y].base, method);
    }
    for (; y < SCALE_ROWS; y++) {
        rows[y] = rows[y - period];
        rows[y].base += advance;
    }
}

void scale_columns(unsigned char weight[SCALE_STEPS], int x, int method)
{
    // For 1/8 and 3/8 past a texel; 5/8 and 7/8 are their mirror images. These six come closest to the exact shift divided by
    // the blur, cos(pi * 0.375 * f) squared, for f up to 0.35 of a texel (least squares: hd_check.py works them out).
    // Past that there is more noise to gain than detail
    static const float tuned[2][SCALE_STEPS] = {
        {0, 0.0341f, -0.1508f, 1.0616f, 0.0907f, -0.0540f, 0.0183f, 0},
        {0, 0.0591f, -0.2188f, 0.8187f, 0.4611f, -0.1710f, 0.0508f, 0}
    };
    // Detail fits the response after scanout through 0.375 cycles per texel.
    // Limit the first halo at a step edge to 15.5% before GS quantisation.
    static const float detail[2][SCALE_STEPS] = {
        {-0.0160288f, 0.0559266f, -0.1688567f, 1.0781039f, 0.0878250f, -0.0561055f, 0.0294719f, -0.0103366f},
        {-0.0180607f, 0.0817619f, -0.2187018f, 0.8093203f, 0.4976209f, -0.2139472f, 0.1002905f, -0.0382839f}
    };
    float centre = (x + 0.5f) * 0.75f - 0.5f, offset = centre - floorf(centre), k[SCALE_STEPS];
    int i, mirror = offset > 0.5f, near = (mirror ? 1 - offset : offset) < 0.25f;
    const float *row = method == SCALE_DETAIL ? detail[!near] : tuned[!near];
    if (method != SCALE_LANCZOS && method != SCALE_DETAIL) { scale_weights(weight, offset, method); return; }
    for (i = 0; i < SCALE_STEPS; i++) k[i] = row[mirror ? SCALE_STEPS - 1 - i : i];
    steps(weight, k);
}
