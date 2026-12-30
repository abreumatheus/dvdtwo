// See ac3dec.h. Section and table numbers are those of ATSC A/52B (2005), from which all of this is written.
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "ac3dec.h"

#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))

// 7.2.3: Tables 7.6 to 7.11, 7.14, 7.15 (48 kHz) and 7.16, taken from the text of the standard
static const short slowdec[4] = {0x0f, 0x11, 0x13, 0x15}, fastdec[4] = {0x3f, 0x53, 0x67, 0x7b};
static const short slowgain[4] = {0x540, 0x4d8, 0x478, 0x410}, dbpbtab[4] = {0x000, 0x700, 0x900, 0xb00};
static const short floortab[8] = {0x2f0, 0x2b0, 0x270, 0x230, 0x1f0, 0x170, 0x0f0, -0x800};  // 0xf800, as a signed 16-bit value
static const short fastgain[8] = {0x080, 0x100, 0x180, 0x200, 0x280, 0x300, 0x380, 0x400};
static const unsigned char latab[256] = {
    64, 63, 62, 61, 60, 59, 58, 57, 56, 55, 54, 53, 52, 52, 51, 50, 49, 48, 47, 47,
    46, 45, 44, 44, 43, 42, 41, 41, 40, 39, 38, 38, 37, 36, 36, 35, 35, 34, 33, 33,
    32, 32, 31, 30, 30, 29, 29, 28, 28, 27, 27, 26, 26, 25, 25, 24, 24, 23, 23, 22,
    22, 21, 21, 21, 20, 20, 19, 19, 19, 18, 18, 18, 17, 17, 17, 16, 16, 16, 15, 15,
    15, 14, 14, 14, 13, 13, 13, 13, 12, 12, 12, 12, 11, 11, 11, 11, 10, 10, 10, 10,
    10, 9, 9, 9, 9, 9, 8, 8, 8, 8, 8, 8, 7, 7, 7, 7, 7, 7, 6, 6,
    6, 6, 6, 6, 6, 6, 5, 5, 5, 5, 5, 5, 5, 5, 4, 4, 4, 4, 4, 4,
    4, 4, 4, 4, 4, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 2,
    2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1,  // the rest are 0
};
static const short hth[50] = {
    1232, 1232, 1088, 1024, 992, 960, 944, 944, 928, 928, 928, 928, 928, 912, 912, 912, 896, 896, 880, 880,
    864, 864, 848, 848, 832, 832, 816, 800, 784, 768, 752, 752, 752, 752, 768, 784, 832, 912, 992, 1056,
    1120, 1168, 1184, 1120, 1088, 1088, 1312, 2048, 2112, 2112,
};
static const unsigned char baptab[64] = {
    0, 1, 1, 1, 1, 1, 2, 2, 3, 3, 3, 4, 4, 5, 5, 6, 6, 6, 6, 7, 7, 7, 7, 8, 8, 8, 8, 9, 9, 9, 9, 10,
    10, 10, 10, 11, 11, 11, 11, 12, 12, 12, 12, 13, 13, 13, 13, 14, 14, 14, 14, 14, 14, 14, 14, 15, 15, 15, 15, 15, 15, 15, 15, 15,
};
static const unsigned char qbits[16] = {0, 0, 0, 3, 0, 4, 5, 6, 7, 8, 9, 10, 11, 12, 14, 16};  // Table 7.18, for bap 3 and up

// Made at the first ac3dec_init(): Table 7.12 and 7.13 from the band widths; the window of Table 7.33 from its formula (a
// Kaiser-Bessel derived window, alpha 5), which matches the table to its 5 decimals; the twiddles of 7.9.4; the quantizers of
// Tables 7.19 to 7.23; and 2 to the power -n
static signed char delta_exp[125][3];
static unsigned char bndtab[51], masktab[256], rev128[128], rev64[64];
#define ALIGNED __attribute__((aligned(16)))
static float window[256], wcos[64], wsin[64], scale[48];
static float xcos1[128] ALIGNED, xsin1[128] ALIGNED, xcos2[64] ALIGNED, xsin2[64] ALIGNED;
static float twr[124] ALIGNED, twi[124] ALIGNED;  // the twiddles of each FFT stage of 8 points and more, one after another
static float q7[8], q15[16], g1[32][3], g2[128][3], g4[128][2];  // and the groups of bap 1, 2 and 4, ungrouped (7.3.5)

static void make_tables(void)
{
    static int ready;
    int b, n, k, at = 0;
    float kaiser[257], sum = 0, acc = 0;
    if (ready) return;
    for (b = 0; b < 50; b++) {  // bands of 1 up to 28, then 7 of 3, 6 of 6, 4 of 12 and 5 of 24 (Table 7.12)
        int size = b < 28 ? 1 : b < 35 ? 3 : b < 41 ? 6 : b < 45 ? 12 : 24;
        bndtab[b] = at;
        for (k = 0; k < size; k++) masktab[at++] = b;
    }
    bndtab[50] = at;  // 253; masktab is 0 from there, as in Table 7.13
    for (n = 0; n <= 256; n++) {  // I0(pi * alpha * sqrt(1 - (2n/256 - 1)^2)), as a series
        float x = 3.14159265f * 5 * sqrtf(1 - (2.0f * n / 256 - 1) * (2.0f * n / 256 - 1)) / 2, t = 1, s = 1;
        for (k = 1; k < 40; k++) { t *= x * x / ((float)k * k); s += t; }
        kaiser[n] = s;
        sum += s;
    }
    for (n = 0; n < 256; n++) { acc += kaiser[n]; window[n] = sqrtf(acc / sum); }
    for (k = 0; k < 128; k++) {
        xcos1[k] = -cosf(2 * 3.14159265f * (8 * k + 1) / (8 * 512));
        xsin1[k] = -sinf(2 * 3.14159265f * (8 * k + 1) / (8 * 512));
        rev128[k] = (k & 1) << 6 | (k & 2) << 4 | (k & 4) << 2 | (k & 8) | (k & 16) >> 2 | (k & 32) >> 4 | (k & 64) >> 6;
    }
    for (k = 0; k < 64; k++) {
        xcos2[k] = -cosf(2 * 3.14159265f * (8 * k + 1) / (4 * 512));
        xsin2[k] = -sinf(2 * 3.14159265f * (8 * k + 1) / (4 * 512));
        wcos[k] = cosf(2 * 3.14159265f * k / 128);
        wsin[k] = sinf(2 * 3.14159265f * k / 128);
        rev64[k] = rev128[k] >> 1;
    }
    for (b = 8, at = 0; b <= 128; at += b / 2, b *= 2)
        for (k = 0; k < b / 2; k++) { twr[at + k] = wcos[k * 128 / b]; twi[at + k] = wsin[k * 128 / b]; }
    for (n = 0; n < 48; n++) scale[n] = ldexpf(1, -n);
    for (n = 0; n < 7; n++) q7[n] = (n - 3) * 2 / 7.0f;
    for (n = 0; n < 15; n++) q15[n] = (n - 7) * 2 / 15.0f;
    for (n = 0; n < 27; n++) for (k = 0; k < 3; k++) g1[n][k] = (n / (k ? k == 1 ? 3 : 1 : 9) % 3 - 1) * 2 / 3.0f;
    for (n = 0; n < 125; n++) for (k = 0; k < 3; k++) {
        delta_exp[n][k] = n / (k ? k == 1 ? 5 : 1 : 25) % 5 - 2;
        g2[n][k] = delta_exp[n][k] * 2 / 5.0f;
    }
    for (n = 0; n < 121; n++) for (k = 0; k < 2; k++) g4[n][k] = ((k ? n % 11 : n / 11) - 5) * 2 / 11.0f;
    ready = 1;
}

void ac3dec_init(ac3dec_t *d)
{
    make_tables();
    memset(d, 0, sizeof *d);
    d->seed = 1;
    d->dither = d->drc = 1;
}

// Every field fits in 16 bits. Make overlapping big-endian windows once per
// frame so each read on the little-endian R5900 takes one aligned word load.
// Malformed frames read zeros after the last word and fail the block length check.
typedef struct { unsigned word[AC3_MAX / 2 + 1], at, end; } bits_t;

static void begin(bits_t *b, const unsigned char *f, unsigned size)
{
    unsigned i, w = 0;
    b->at = 40;  // syncword, crc1, fscod and frmsizecod
    b->end = size / 2;
    b->word[b->end] = 0;
    for (i = b->end; i; i--) {
        w = (w >> 16) | ((unsigned)f[2 * i - 2] << 24) | (f[2 * i - 1] << 16);
        b->word[i - 1] = w;
    }
}

static inline unsigned peek(const bits_t *b)
{
    unsigned i = b->at >> 4;
    return b->word[MIN(i, b->end)] << (b->at & 15);
}

static inline unsigned get(bits_t *b, int n)
{
    unsigned v = peek(b) >> (32 - n);
    b->at += n;
    return v;
}

// 7.1.3: groups of three differential exponents, each copied grpsize times. 0 if one leaves 0 to 24
static int exponents(bits_t *b, int absexp, int ngrps, int grpsize, unsigned char *exp)
{
    int g, i, j, prev = absexp, n = 0;
    if (absexp > 24) return 0;
    for (g = 0; g < ngrps; g++) {
        int v = get(b, 7);
        if (v >= 125) return 0;
        for (i = 0; i < 3; i++) {
            prev += delta_exp[v][i];
            if (prev < 0 || prev > 24) return 0;
            for (j = 0; j < grpsize; j++) exp[n++] = prev;
        }
    }
    return 1;
}

// 7.2.2
static int logadd(int a, int b)
{
    int c = a - b, address = MIN(abs(c) >> 1, 255);
    return (c >= 0 ? a : b) + latab[address];
}

static int calc_lowcomp(int a, int b0, int b1, int bin)
{
    if (bin < 7) {
        if (b0 + 256 == b1) a = 384;
        else if (b0 > b1) a = MAX(0, a - 64);
    } else if (bin < 20) {
        if (b0 + 256 == b1) a = 320;
        else if (b0 > b1) a = MAX(0, a - 64);
    } else a = MAX(0, a - 128);
    return a;
}

// The bit allocation of channel ch (0-4 fbw, 5 coupling, 6 lfe) for bins start to end - 1
static void allocate(ac3dec_t *d, int ch, int start, int end)
{
    const unsigned char *exp = d->exp[ch];
    unsigned char *bap = d->bap[ch];
    int sdecay = slowdec[d->sdcycod], fdecay = fastdec[d->fdcycod], sgain = slowgain[d->sgaincod];
    int dbknee = dbpbtab[d->dbpbcod], floor = floortab[d->floorcod], fgain = fastgain[d->fgaincod[ch]];
    int snroffset = ((d->csnroffst - 15) * 16 + d->fsnroffst[ch]) * 4;
    int psd[256], bndpsd[51], excite[51], mask[51], bin, i, j, k, lastbin, lowcomp = 0, fastleak = 0, slowleak = 0;
    int bndstrt, bndend, begin, seg, band;
    if (ch == 5) {
        fastleak = (d->cplfleak << 8) + 768;
        slowleak = (d->cplsleak << 8) + 768;
    }
    // 7.2.2.2, 7.2.2.3
    for (bin = start; bin < end; bin++) psd[bin] = 3072 - (exp[bin] << 7);
    j = start;
    k = masktab[start];
    do {
        lastbin = MIN(bndtab[k + 1], end);
        bndpsd[k] = psd[j++];
        for (; j < lastbin; j++) bndpsd[k] = logadd(bndpsd[k], psd[j]);
        k++;
    } while (end > lastbin);
    // 7.2.2.4
    bndstrt = masktab[start];
    bndend = masktab[end - 1] + 1;
    if (bndstrt == 0) {  // fbw and lfe channels
        lowcomp = calc_lowcomp(lowcomp, bndpsd[0], bndpsd[1], 0);
        excite[0] = bndpsd[0] - fgain - lowcomp;
        lowcomp = calc_lowcomp(lowcomp, bndpsd[1], bndpsd[2], 1);
        excite[1] = bndpsd[1] - fgain - lowcomp;
        begin = 7;
        for (bin = 2; bin < 7; bin++) {
            int lfe_end = bndend == 7 && bin == 6;  // the last bin of the lfe channel
            if (!lfe_end) lowcomp = calc_lowcomp(lowcomp, bndpsd[bin], bndpsd[bin + 1], bin);
            fastleak = bndpsd[bin] - fgain;
            slowleak = bndpsd[bin] - sgain;
            excite[bin] = fastleak - lowcomp;
            if (!lfe_end && bndpsd[bin] <= bndpsd[bin + 1]) {
                begin = bin + 1;
                break;
            }
        }
        for (bin = begin; bin < MIN(bndend, 22); bin++) {
            if (bndend != 7 || bin != 6) lowcomp = calc_lowcomp(lowcomp, bndpsd[bin], bndpsd[bin + 1], bin);
            fastleak = MAX(fastleak - fdecay, bndpsd[bin] - fgain);
            slowleak = MAX(slowleak - sdecay, bndpsd[bin] - sgain);
            excite[bin] = MAX(fastleak - lowcomp, slowleak);
        }
        begin = 22;
    } else begin = bndstrt;  // coupling channel
    for (bin = begin; bin < bndend; bin++) {
        fastleak = MAX(fastleak - fdecay, bndpsd[bin] - fgain);
        slowleak = MAX(slowleak - sdecay, bndpsd[bin] - sgain);
        excite[bin] = MAX(fastleak, slowleak);
    }
    // 7.2.2.5
    for (bin = bndstrt; bin < bndend; bin++) {
        if (bndpsd[bin] < dbknee) excite[bin] += (dbknee - bndpsd[bin]) >> 2;
        mask[bin] = MAX(excite[bin], hth[bin]);
    }
    // 7.2.2.6
    if (ch < 6 && d->deltbae[ch] == 1) {
        band = 0;
        for (seg = 0; seg <= d->deltnseg[ch]; seg++) {
            int delta = (d->deltba[ch][seg] >= 4 ? d->deltba[ch][seg] - 3 : d->deltba[ch][seg] - 4) * 128;
            band += d->deltoffst[ch][seg];
            for (k = 0; k < d->deltlen[ch][seg] && band < 50; k++) mask[band++] += delta;
        }
    }
    // 7.2.2.7
    i = start;
    j = masktab[start];
    do {
        int m = mask[j] - snroffset - floor;
        lastbin = MIN(bndtab[j + 1], end);
        if (m < 0) m = 0;
        m = (m & 0x1fe0) + floor;
        for (; i < lastbin; i++) {
            int address = (psd[i] - m) >> 5;
            bap[i] = baptab[MIN(63, MAX(0, address))];
        }
        j++;
    } while (end > lastbin);
}

// 7.3: mantissas, and the groups of bap 1, 2 and 4, which carry on from one channel to the next within a block
typedef struct { int n1, n2, n4; const float *m1, *m2, *m4; } groups_t;

static inline __attribute__((always_inline)) float mantissa(bits_t *b, groups_t *g, int bap, int e)
{
    // Unused group codes index zero-filled rows.
    switch (bap) {
    case 1:
        if (!g->n1) {
            g->m1 = g1[get(b, 5)];
            g->n1 = 3;
        }
        return g->m1[3 - g->n1--] * scale[e];
    case 2:
        if (!g->n2) {
            g->m2 = g2[get(b, 7)];
            g->n2 = 3;
        }
        return g->m2[3 - g->n2--] * scale[e];
    case 3: return q7[get(b, 3)] * scale[e];  // the invalid code 7 is 0
    case 4:
        if (!g->n4) {
            g->m4 = g4[get(b, 7)];
            g->n4 = 2;
        }
        return g->m4[2 - g->n4--] * scale[e];
    case 5: return q15[get(b, 4)] * scale[e];  // and code 15
    default: {
        int q = qbits[bap];
        int v = (int)peek(b) >> (32 - q);
        b->at += q;
        return (float)v * scale[q - 1 + e];  // two's complement fraction
    }
    }
}

// 7.3.4: uniform between -0.707 and 0.707
static float dither(ac3dec_t *d)
{
    d->seed = d->seed * 1664525 + 1013904223;
    return (float)(int)d->seed * (0.707f / 2147483648.0f);
}

// One loop for both the independent and the shared coefficients. Keep the
// cursor and the dither state in registers across a run of up to 253 bins.
static void unpack(bits_t *b, groups_t *g, ac3dec_t *d, int ch, int start, int end, int noise, float *to)
{
    const unsigned char *exp = d->exp[ch], *bap = d->bap[ch];
    for (int bin = start; bin < end; bin++)
        to[bin] = bap[bin] ? mantissa(b, g, bap[bin], exp[bin]) : noise ? dither(d) * scale[exp[bin]] : 0;
}

// 7.9.4: complex inverse FFT of n points (128 or 64), input in bit-reversed order, without the 1/n. The first two stages
// need no multiplication; from the stage of 8 points on, the PS2 does four butterflies at a time on vector unit 0
static void ifft(float *re, float *im, int n)
{
    int size, i, j, at;
    for (i = 0; i < n; i += 4) {  // stages of 2 and 4 points: twiddles 1 and j
        float ar = re[i] + re[i + 1], ai = im[i] + im[i + 1], br = re[i] - re[i + 1], bi = im[i] - im[i + 1];
        float cr = re[i + 2] + re[i + 3], ci = im[i + 2] + im[i + 3], dr = re[i + 2] - re[i + 3], di = im[i + 2] - im[i + 3];
        re[i] = ar + cr; im[i] = ai + ci; re[i + 2] = ar - cr; im[i + 2] = ai - ci;
        re[i + 1] = br - di; im[i + 1] = bi + dr; re[i + 3] = br + di; im[i + 3] = bi - dr;
    }
    for (size = 8, at = 0; size <= n; at += size / 2, size <<= 1) {
        int half = size >> 1;
        for (i = 0; i < n; i += size)
            for (j = 0; j < half; j += 4) {
#ifdef _EE
                __asm__ volatile(
                    "lqc2 $vf1, 0(%0)\n lqc2 $vf2, 0(%1)\n lqc2 $vf3, 0(%2)\n lqc2 $vf4, 0(%3)\n lqc2 $vf5, 0(%4)\n lqc2 $vf6, 0(%5)\n"
                    "vmul.xyzw $vf7, $vf3, $vf5\n vmul.xyzw $vf9, $vf3, $vf6\n vmul.xyzw $vf8, $vf4, $vf6\n vmul.xyzw $vf10, $vf4, $vf5\n"
                    "vsub.xyzw $vf7, $vf7, $vf8\n vadd.xyzw $vf9, $vf9, $vf10\n"
                    "vsub.xyzw $vf11, $vf1, $vf7\n vadd.xyzw $vf1, $vf1, $vf7\n vsub.xyzw $vf12, $vf2, $vf9\n vadd.xyzw $vf2, $vf2, $vf9\n"
                    "sqc2 $vf1, 0(%0)\n sqc2 $vf2, 0(%1)\n sqc2 $vf11, 0(%2)\n sqc2 $vf12, 0(%3)\n"
                    :: "r"(re + i + j), "r"(im + i + j), "r"(re + i + j + half), "r"(im + i + j + half), "r"(twr + at + j), "r"(twi + at + j)
                    : "memory");
#else
                int k;
                for (k = j; k < j + 4; k++) {
                    float wr = twr[at + k], wi = twi[at + k], *ar = re + i + k, *ai = im + i + k;
                    float tr = ar[half] * wr - ai[half] * wi, ti = ar[half] * wi + ai[half] * wr;
                    ar[half] = *ar - tr; ai[half] = *ai - ti;
                    *ar += tr; *ai += ti;
                }
#endif
            }
    }
}

// y = z * (c + j s), four at a time on the PS2
static void twiddle(float *re, float *im, const float *c, const float *s, int n)
{
    int i;
    for (i = 0; i < n; i += 4) {
#ifdef _EE
        __asm__ volatile(
            "lqc2 $vf1, 0(%0)\n lqc2 $vf2, 0(%1)\n lqc2 $vf3, 0(%2)\n lqc2 $vf4, 0(%3)\n"
            "vmul.xyzw $vf5, $vf1, $vf3\n vmul.xyzw $vf6, $vf2, $vf4\n vmul.xyzw $vf7, $vf2, $vf3\n vmul.xyzw $vf8, $vf1, $vf4\n"
            "vsub.xyzw $vf5, $vf5, $vf6\n vadd.xyzw $vf7, $vf7, $vf8\n"
            "sqc2 $vf5, 0(%0)\n sqc2 $vf7, 0(%1)\n"
            :: "r"(re + i), "r"(im + i), "r"(c + i), "r"(s + i) : "memory");
#else
        int k;
        for (k = i; k < i + 4; k++) {
            float zr = re[k], zi = im[k];
            re[k] = zr * c[k] - zi * s[k];
            im[k] = zi * c[k] + zr * s[k];
        }
#endif
    }
}

// 7.9.4.1: adds the windowed 512 samples of a long block to x
static void imdct512(const float *X, float *x)
{
    float yr[128] ALIGNED, yi[128] ALIGNED;
    const float *w = window;
    int k, n;
    for (k = 0; k < 128; k++) {
        float a = X[255 - 2 * k], b = X[2 * k];
        yr[rev128[k]] = a * xcos1[k] - b * xsin1[k];
        yi[rev128[k]] = b * xcos1[k] + a * xsin1[k];
    }
    ifft(yr, yi, 128);
    twiddle(yr, yi, xcos1, xsin1, 128);
    for (n = 0; n < 64; n++) {
        x[2 * n] -= yi[64 + n] * w[2 * n];
        x[2 * n + 1] += yr[63 - n] * w[2 * n + 1];
        x[128 + 2 * n] -= yr[n] * w[128 + 2 * n];
        x[129 + 2 * n] += yi[127 - n] * w[129 + 2 * n];
        x[256 + 2 * n] -= yr[64 + n] * w[255 - 2 * n];
        x[257 + 2 * n] += yi[63 - n] * w[254 - 2 * n];
        x[384 + 2 * n] += yi[n] * w[127 - 2 * n];
        x[385 + 2 * n] -= yr[127 - n] * w[126 - 2 * n];
    }
}

// 7.9.4.2: the same for the two short transforms of a switched block
static void imdct256(const float *X, float *x)
{
    float yr[2][64] ALIGNED, yi[2][64] ALIGNED;
    const float *w = window;
    int k, n, t;
    for (t = 0; t < 2; t++) {
        for (k = 0; k < 64; k++) {  // X1[k] = X[2k], X2[k] = X[2k + 1]
            float a = X[2 * (127 - 2 * k) + t], b = X[2 * (2 * k) + t];
            yr[t][rev64[k]] = a * xcos2[k] - b * xsin2[k];
            yi[t][rev64[k]] = b * xcos2[k] + a * xsin2[k];
        }
        ifft(yr[t], yi[t], 64);
        twiddle(yr[t], yi[t], xcos2, xsin2, 64);
    }
    for (n = 0; n < 64; n++) {
        x[2 * n] -= yi[0][n] * w[2 * n];
        x[2 * n + 1] += yr[0][63 - n] * w[2 * n + 1];
        x[128 + 2 * n] -= yr[0][n] * w[128 + 2 * n];
        x[129 + 2 * n] += yi[0][63 - n] * w[129 + 2 * n];
        x[256 + 2 * n] -= yr[1][n] * w[255 - 2 * n];
        x[257 + 2 * n] += yi[1][63 - n] * w[254 - 2 * n];
        x[384 + 2 * n] += yi[1][n] * w[127 - 2 * n];
        x[385 + 2 * n] -= yr[1][63 - n] * w[126 - 2 * n];
    }
}

// 7.7.1.2: X0 X1 X2 . Y3 Y4 Y5 Y6 Y7 is 2^(X + 1) * 0.1Y (binary)
static float gain(unsigned v)
{
    int x = (int)(v << 24) >> 29;
    float y = (32 + (v & 31)) / 64.0f;
    return x + 1 >= 0 ? y * (float)(1 << (x + 1)) : y * scale[-(x + 1)];
}

// Window overlap and 16-bit stereo output. Keep the scalar path for callers
// with unaligned output. The player's sound slots start on quadword boundaries.
static void output(ac3dec_t *d, float x[2][512], short *out)
{
    int i, o;
#ifdef _EE
    if (!((unsigned)out & 15)) {
        static const float limits[4] ALIGNED = {65536, -32768, 32767, 0};
        __asm__ volatile("lqc2 $vf8, 0(%0)" :: "r"(limits) : "memory");
        for (i = 0; i < 256; i += 4) {
            // VU0 adds four samples per side and clips before truncation.
            // Interleave the two vectors of words and pack their low halves.
            __asm__ volatile(
                "lqc2 $vf1, 0(%0)\n lqc2 $vf2, 2048(%0)\n"
                "lqc2 $vf3, 0(%1)\n lqc2 $vf4, 1024(%1)\n"
                "lqc2 $vf5, 1024(%0)\n lqc2 $vf6, 3072(%0)\n"
                "vadd.xyzw $vf1, $vf1, $vf3\n vadd.xyzw $vf2, $vf2, $vf4\n"
                "sqc2 $vf5, 0(%1)\n sqc2 $vf6, 1024(%1)\n"
                "vmulx.xyzw $vf1, $vf1, $vf8x\n vmulx.xyzw $vf2, $vf2, $vf8x\n"
                "vmaxy.xyzw $vf1, $vf1, $vf8y\n vmaxy.xyzw $vf2, $vf2, $vf8y\n"
                "vminiz.xyzw $vf1, $vf1, $vf8z\n vminiz.xyzw $vf2, $vf2, $vf8z\n"
                "vftoi0.xyzw $vf1, $vf1\n vftoi0.xyzw $vf2, $vf2\n"
                "qmfc2 $8, $vf1\n qmfc2 $9, $vf2\n"
                "pextlw $10, $9, $8\n pextuw $9, $9, $8\n"
                "ppach $8, $9, $10\n sq $8, 0(%2)\n"
                :: "r"(x[0] + i), "r"(d->delay[0] + i), "r"(out + 2 * i)
                : "$8", "$9", "$10", "memory");
        }
        return;
    }
#endif
    for (o = 0; o < 2; o++)
        for (i = 0; i < 256; i++) {
            float s = 65536 * (x[o][i] + d->delay[o][i]);
            d->delay[o][i] = x[o][256 + i];
            out[i * 2 + o] = s >= 32767 ? 32767 : s <= -32768 ? -32768 : (short)s;
        }
}

int ac3dec_frame(ac3dec_t *d, const unsigned char *frame, short *out)
{
    static bits_t b;
    static float coef[5][256] ALIGNED, cplv[256], X[2][2][256] ALIGNED, x[2][512] ALIGNED;
    static const float clevs[4] = {0.7071f, 0.5946f, 0.5f, 0.5946f}, slevs[4] = {0.7071f, 0.5f, 0, 0.5f};  // Tables 5.9, 5.10
    float mix[5][2] = {{0}}, clev, slev, norm = 1;
    int size = ac3_size(frame), acmod, nfchans, lfeon, cmixlev = 0, surmixlev = 0, blk, ch, bin, i, o;
    if (!size) goto mute;
    begin(&b, frame, size);
    // bsi, 5.3.2
    if (get(&b, 5) > 8) goto mute;  // bsid: later versions, as E-AC-3, are not for this decoder
    get(&b, 3);
    acmod = get(&b, 3);
    nfchans = "\2\1\2\3\3\4\4\5"[acmod];
    if ((acmod & 1) && acmod != 1) cmixlev = get(&b, 2);
    if (acmod & 4) surmixlev = get(&b, 2);
    if (acmod == 2) get(&b, 2);
    lfeon = get(&b, 1);
    for (i = 0; i < (acmod ? 1 : 2); i++) {  // dialnorm, compr, langcod, mixlevel and roomtyp, again for Ch2 in 1+1
        get(&b, 5);
        if (get(&b, 1)) get(&b, 8);
        if (get(&b, 1)) get(&b, 8);
        if (get(&b, 1)) get(&b, 7);
    }
    get(&b, 2);  // copyrightb, origbs
    if (get(&b, 1)) get(&b, 14);  // timecod1, or with bsid 6 the same number of bits of xbsi1 (Annex D)
    if (get(&b, 1)) get(&b, 14);
    if (get(&b, 1)) { unsigned bytes = get(&b, 6) + 1; b.at += bytes * 8; }
    // 7.8.2: LoRo, normalized so that no output can go over full scale
    clev = clevs[cmixlev];
    slev = slevs[surmixlev];
    switch (acmod) {
    case 0: mix[0][0] = mix[1][1] = 1; break;  // 1+1: Ch1 left, Ch2 right
    case 1: mix[0][0] = mix[0][1] = 0.7071f; break;
    case 2: mix[0][0] = mix[1][1] = 1; break;
    case 3: mix[0][0] = mix[2][1] = 1; mix[1][0] = mix[1][1] = clev; norm = 1 / (1 + clev); break;
    case 4: mix[0][0] = mix[1][1] = 1; mix[2][0] = mix[2][1] = 0.7071f * slev; norm = 1 / (1 + 0.7071f * slev); break;
    case 5: mix[0][0] = mix[2][1] = 1; mix[1][0] = mix[1][1] = clev; mix[3][0] = mix[3][1] = 0.7071f * slev;
            norm = 1 / (1 + clev + 0.7071f * slev); break;
    case 6: mix[0][0] = mix[1][1] = 1; mix[2][0] = mix[3][1] = slev; norm = 1 / (1 + slev); break;
    case 7: mix[0][0] = mix[2][1] = 1; mix[1][0] = mix[1][1] = clev; mix[3][0] = mix[4][1] = slev; norm = 1 / (1 + clev + slev); break;
    }
    for (ch = 0; ch < nfchans; ch++) mix[ch][0] *= norm, mix[ch][1] *= norm;

    for (blk = 0; blk < 6; blk++) {
        int blksw[5], dithflag[5], chexpstr[5], cplexpstr = 0, lfeexpstr = 0, got_cpl = 0, ncplsubnd = 0, used[2][2] = {{0}};
        int again = !blk;  // bit allocation: all channels again, as the parameters or the coupling changed
        groups_t g = {0};
        // 5.3.3: block switch, dither, dynamic range
        for (ch = 0; ch < nfchans; ch++) blksw[ch] = get(&b, 1);
        for (ch = 0; ch < nfchans; ch++) dithflag[ch] = get(&b, 1);
        for (i = 0; i < (acmod ? 1 : 2); i++) {
            if (get(&b, 1)) d->dynrng[i] = gain(get(&b, 8));
            else if (!blk) d->dynrng[i] = 1;
        }
        // coupling strategy
        if (get(&b, 1)) {
            again = 1;
            if ((d->cplinu = get(&b, 1))) {
                for (ch = 0; ch < nfchans; ch++) d->chincpl[ch] = get(&b, 1);
                if (acmod == 2) d->phsflginu = get(&b, 1);
                d->cplbegf = get(&b, 4);
                d->cplendf = get(&b, 4);
                if (3 + d->cplendf - d->cplbegf < 1) goto mute;
                d->cplbndstrc[0] = 0;
                for (i = 1; i < 3 + d->cplendf - d->cplbegf; i++) d->cplbndstrc[i] = get(&b, 1);
                d->cplstrtmant = d->cplbegf * 12 + 37;
                d->cplendmant = (d->cplendf + 3) * 12 + 37;
            } else for (ch = 0; ch < nfchans; ch++) d->chincpl[ch] = 0;
        } else if (!blk) goto mute;
        if (d->cplinu) {
            int any = 0;
            ncplsubnd = 3 + d->cplendf - d->cplbegf;
            // coupling coordinates, 7.4.3: one per band, which spans one or more sub-bands
            for (ch = 0; ch < nfchans; ch++) {
                if (!d->chincpl[ch] || !get(&b, 1)) continue;
                int mstr = get(&b, 2) * 3, s = 0;
                any = 1;
                while (s < ncplsubnd) {
                    int e = get(&b, 4), m = get(&b, 4);
                    float co = (e == 15 ? m / 16.0f : (m + 16) / 32.0f) * scale[e + mstr];
                    do d->cplco[ch][d->cplbegf + s++] = co; while (s < ncplsubnd && d->cplbndstrc[s]);
                }
            }
            if (acmod == 2 && d->phsflginu && any)
                for (i = 0; i < ncplsubnd;) {
                    int flag = get(&b, 1);
                    do d->phsflg[d->cplbegf + i++] = flag; while (i < ncplsubnd && d->cplbndstrc[i]);
                }
        }
        // rematrixing, 7.5
        if (acmod == 2) {
            if (get(&b, 1)) {
                d->nrematbd = !d->cplinu || d->cplbegf > 2 ? 4 : d->cplbegf > 0 ? 3 : 2;
                for (i = 0; i < d->nrematbd; i++) d->rematflg[i] = get(&b, 1);
            } else if (!blk) goto mute;
        }
        // exponents, 7.1
        if (d->cplinu) cplexpstr = get(&b, 2);
        for (ch = 0; ch < nfchans; ch++) chexpstr[ch] = get(&b, 2);
        if (lfeon) lfeexpstr = get(&b, 1);
        for (ch = 0; ch < nfchans; ch++) {
            if (d->chincpl[ch]) d->endmant[ch] = d->cplstrtmant;
            else if (chexpstr[ch]) {
                int bw = get(&b, 6);
                if (bw > 60) goto mute;
                d->endmant[ch] = (bw + 12) * 3 + 37;
            }
        }
        if (!blk && (!lfeexpstr && lfeon)) goto mute;
        if (d->cplinu && cplexpstr) {
            int grpsize = 1 << (cplexpstr - 1);
            if (!exponents(&b, get(&b, 4) << 1, (d->cplendmant - d->cplstrtmant) / (3 * grpsize), grpsize, d->exp[5] + d->cplstrtmant))
                goto mute;
        }
        for (ch = 0; ch < nfchans; ch++) {
            if (!chexpstr[ch]) {
                if (!blk) goto mute;
                continue;
            }
            int grpsize = 1 << (chexpstr[ch] - 1), end = d->endmant[ch];
            int ngrps = chexpstr[ch] == 1 ? (end - 1) / 3 : chexpstr[ch] == 2 ? (end - 1 + 3) / 6 : (end - 1 + 9) / 12;
            d->exp[ch][0] = get(&b, 4);
            if (!exponents(&b, d->exp[ch][0], ngrps, grpsize, d->exp[ch] + 1)) goto mute;
            get(&b, 2);  // gainrng: no use with floating point
        }
        if (lfeon && lfeexpstr) {
            d->exp[6][0] = get(&b, 4);
            if (!exponents(&b, d->exp[6][0], 2, 1, d->exp[6] + 1)) goto mute;
        }
        // bit allocation parameters, 7.2
        if (get(&b, 1)) {
            again = 1;
            d->sdcycod = get(&b, 2); d->fdcycod = get(&b, 2); d->sgaincod = get(&b, 2);
            d->dbpbcod = get(&b, 2); d->floorcod = get(&b, 3);
        } else if (!blk) goto mute;
        if (get(&b, 1)) {
            again = 1;
            d->csnroffst = get(&b, 6);
            if (d->cplinu) { d->fsnroffst[5] = get(&b, 4); d->fgaincod[5] = get(&b, 3); }
            for (ch = 0; ch < nfchans; ch++) { d->fsnroffst[ch] = get(&b, 4); d->fgaincod[ch] = get(&b, 3); }
            if (lfeon) { d->fsnroffst[6] = get(&b, 4); d->fgaincod[6] = get(&b, 3); }
        } else if (!blk) goto mute;
        if (d->cplinu) {
            if (get(&b, 1)) { d->cplfleak = get(&b, 3); d->cplsleak = get(&b, 3); again = 1; }
            else if (!blk) goto mute;
        }
        if (get(&b, 1)) {  // delta bit allocation: 0 reuse, 1 new, 2 none
            int news[6] = {0};
            again = 1;
            if (d->cplinu) { int v = get(&b, 2); if (v == 3) goto mute; if (v) d->deltbae[5] = v; news[5] = v == 1; }
            for (ch = 0; ch < nfchans; ch++) { int v = get(&b, 2); if (v == 3) goto mute; if (v) d->deltbae[ch] = v; news[ch] = v == 1; }
            for (i = 0; i < 6; i++) {
                int c = i ? i - 1 : 5;  // the coupling channel's segments come first
                if (!news[c]) continue;
                d->deltnseg[c] = get(&b, 3);
                for (o = 0; o <= d->deltnseg[c]; o++) {
                    d->deltoffst[c][o] = get(&b, 5); d->deltlen[c][o] = get(&b, 4); d->deltba[c][o] = get(&b, 3);
                }
            }
        } else if (!blk) for (i = 0; i < 6; i++) d->deltbae[i] = 2;
        if (get(&b, 1)) { unsigned bytes = get(&b, 9); b.at += bytes * 8; }  // skip field
        // the bit allocation itself. If all SNR offsets are 0, no mantissa has bits (7.2.2.1.1)
        {
            int zero = !d->csnroffst && (!d->cplinu || !d->fsnroffst[5]) && (!lfeon || !d->fsnroffst[6]);
            for (ch = 0; ch < nfchans; ch++) zero &= !d->fsnroffst[ch];
            if (zero) memset(d->bap, 0, sizeof d->bap);
            else {
                if (d->cplinu && (again || cplexpstr)) allocate(d, 5, d->cplstrtmant, d->cplendmant);
                for (ch = 0; ch < nfchans; ch++) if (again || chexpstr[ch]) allocate(d, ch, 0, d->endmant[ch]);
                if (lfeon && (again || lfeexpstr)) allocate(d, 6, 0, 7);
            }
        }
        // mantissas, 7.3, in the order of 5.3.3: each channel, the coupling channel after the first coupled one, then lfe
        for (ch = 0; ch < nfchans; ch++) {
            unpack(&b, &g, d, ch, 0, d->endmant[ch], dithflag[ch] && d->dither, coef[ch]);
            if (d->cplinu && d->chincpl[ch] && !got_cpl) {
                unpack(&b, &g, d, 5, d->cplstrtmant, d->cplendmant, 0, cplv);
                got_cpl = 1;
            }
        }
        if (lfeon) for (bin = 0; bin < 7; bin++) if (d->bap[6][bin]) mantissa(&b, &g, d->bap[6][bin], 0);  // read past: not in the mix
        if (b.at > (unsigned)size * 8) goto mute;
        // decoupling, 7.4.3, with dither for each channel where the coupling channel has no bits
        for (ch = 0; ch < nfchans; ch++) {
            int end = d->endmant[ch];
            if (d->chincpl[ch]) {
                int s, noise = dithflag[ch] && d->dither;
                for (s = d->cplbegf; s < d->cplendf + 3; s++) {
                    float co = d->cplco[ch][s] * 8;
                    if (acmod == 2 && ch == 1 && d->phsflginu && d->phsflg[s]) co = -co;
                    for (bin = 37 + 12 * s; bin < 49 + 12 * s; bin++)
                        coef[ch][bin] = (noise && !d->bap[5][bin] ? dither(d) * scale[d->exp[5][bin]] : cplv[bin]) * co;
                }
                end = d->cplendmant;
            }
            for (bin = end; bin < 256; bin++) coef[ch][bin] = 0;
        }
        // rematrixing, 7.5.4
        if (acmod == 2) {
            static const short lo[4] = {13, 25, 37, 61}, hi[4] = {25, 37, 61, 253};
            int top = MIN(d->endmant[0], d->endmant[1]);
            if (d->cplinu) top = d->cplstrtmant;
            for (i = 0; i < d->nrematbd; i++) {
                if (!d->rematflg[i]) continue;
                for (bin = lo[i]; bin < MIN(hi[i], top); bin++) {
                    float l = coef[0][bin], r = coef[1][bin];
                    coef[0][bin] = l + r;
                    coef[1][bin] = l - r;
                }
            }
        }
        // the mix, before the transform, apart for long and short blocks; then each output's transforms, and overlap/add
        memset(X, 0, sizeof X);
        for (ch = 0; ch < nfchans; ch++) {
            float k0 = d->drc ? d->dynrng[acmod == 0 && ch == 1] : 1;
            int end = d->chincpl[ch] ? d->cplendmant : d->endmant[ch];
            for (o = 0; o < 2; o++) {
                float k = mix[ch][o] * k0, *to = X[o][blksw[ch]];
                if (!mix[ch][o]) continue;
                used[o][blksw[ch]] = 1;
#ifdef _EE
                // Four independent vectors hide multiply latency. The tail of
                // coef is zero, and 256 bins is a whole number of cache lines.
                __asm__ volatile("qmtc2 %0, $vf9" :: "r"(k));
                for (bin = 0; bin < end; bin += 16)
                    __asm__ volatile(
                        "lqc2 $vf1, 0(%0)\n lqc2 $vf2, 16(%0)\n lqc2 $vf3, 32(%0)\n lqc2 $vf4, 48(%0)\n"
                        "vmulx.xyzw $vf1, $vf1, $vf9x\n vmulx.xyzw $vf2, $vf2, $vf9x\n"
                        "vmulx.xyzw $vf3, $vf3, $vf9x\n vmulx.xyzw $vf4, $vf4, $vf9x\n"
                        "lqc2 $vf5, 0(%1)\n lqc2 $vf6, 16(%1)\n lqc2 $vf7, 32(%1)\n lqc2 $vf8, 48(%1)\n"
                        "vadd.xyzw $vf1, $vf1, $vf5\n vadd.xyzw $vf2, $vf2, $vf6\n"
                        "vadd.xyzw $vf3, $vf3, $vf7\n vadd.xyzw $vf4, $vf4, $vf8\n"
                        "sqc2 $vf1, 0(%1)\n sqc2 $vf2, 16(%1)\n sqc2 $vf3, 32(%1)\n sqc2 $vf4, 48(%1)\n"
                        :: "r"(coef[ch] + bin), "r"(to + bin) : "memory");
#else
                for (bin = 0; bin < end; bin++) to[bin] += k * coef[ch][bin];
#endif
            }
        }
        memset(x, 0, sizeof x);
        for (o = 0; o < 2; o++) {
            if (used[o][0]) imdct512(X[o][0], x[o]);
            if (used[o][1]) imdct256(X[o][1], x[o]);
        }
        output(d, x, out + blk * 512);
    }
    return 1;
mute:
    memset(out, 0, AC3_SAMPLES * 4);
    memset(d->delay, 0, sizeof d->delay);
    return 0;
}
