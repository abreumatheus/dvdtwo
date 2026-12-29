/* Descrambles DVD-Video sectors (CSS) for a PS2 DVD player. Written only from:
 * [H] Charles M. Hannum, "A Mathematical Description of the CSS Cipher",
 *     https://www.cs.cmu.edu/~dst/DeCSS/Gallery/hannum-pal.html
 * [S] Frank A. Stevenson, "Cryptanalysis of Contents Scrambling System", section 2,
 *     https://www.cs.cmu.edu/~dst/DeCSS/FrankStevenson/analysis.html
 * MIT License, Copyright (c) 2026 Matheus Abreu. See LICENSE. */
#include <string.h>
#include "css.h"

static unsigned char pal[256]; /* p[] of [H], generated from its equations */
static unsigned char hl[256];  /* the l step's new byte from l' (see lstep), generated */

static void make_tables(void) {
    unsigned i, a, b, c, d, e, f, g, h, A, B, C, D, E, F, G, H;
    for (i = 0; i < 256; i++) { /* [H]: a is the lowest input bit, A the lowest output bit */
        a = i & 1; b = i >> 1 & 1; c = i >> 2 & 1; d = i >> 3 & 1;
        e = i >> 4 & 1; f = i >> 5 & 1; g = i >> 6 & 1; h = i >> 7 & 1;
        A = !(a & b) ^ d; B = !(e & f) ^ g; C = !(A & B) ^ f; D = !(A & B) ^ b;
        E = !(a & b) ^ c; F = !(e | f) ^ h; G = !(E & F) ^ a; H = !(E | F) ^ e;
        pal[i] = (unsigned char)(A | B << 1 | C << 2 | D << 3 | E << 4 | F << 5 | G << 6 | H << 7);
        hl[i] = (unsigned char)(i ^ i << 3 ^ i << 6);
    }
}

static unsigned rev(unsigned b) { /* r() of [H]: reverses the bits of a byte */
    unsigned r = 0, i;
    for (i = 0; i < 8; i++) r |= (b >> i & 1) << (7 - i);
    return r;
}

/* l[127] and m[127] of [H], from key k and seed s[84..88] */
static void start(const unsigned char *k, const unsigned char *s, unsigned *l, unsigned *m) {
    unsigned t[5], n;
    for (n = 0; n < 5; n++) t[n] = rev(k[n] ^ s[84 + n]); /* k'[n] */
    *l = t[1] | 1 << 8 | t[0] << 9;
    *m = t[4] | t[3] << 8 | (t[2] & 0x1f) << 16 | 1 << 21 | (t[2] & 0xe0) << 17;
}

/* l[n] from l[n-1] ([H]), returns l[n] >> 9. Of l'[n-1] << 9, << 12, << 15, kept to 17 bits,
 * only the low 8 bits t of l'[n-1] remain, as (t ^ t << 3 ^ t << 6) & 0xff = hl[t] at bit 9,
 * and l[n-1] >> 8 fills bits 0 to 8. */
static unsigned lstep(unsigned *l) {
    unsigned t = hl[(*l ^ *l >> 14) & 0xff];
    *l = *l >> 8 | t << 9;
    return t;
}

/* m[n] from m[n-1] ([H]), returns m[n] >> 17: the low 8 bits of m'[n-1] */
static unsigned mstep(unsigned *m) {
    unsigned t = (*m ^ *m >> 3 ^ *m >> 4 ^ *m >> 12) & 0xff;
    *m = *m >> 8 | t << 17;
    return t;
}

/* s'[n] = p[s[n]] ^ x[n] for n = 128 .. end-1 ([H]) */
static void descramble(unsigned char *s, const unsigned char *k, int end) {
    unsigned l, m, x = 0;
    int n;
    start(k, s, &l, &m);
    for (n = 128; n < end; n++) {
        x = (lstep(&l) ^ 0xff) + mstep(&m) + (x >> 8); /* x[n]; ! inverts 8 bits */
        s[n] = pal[s[n]] ^ (unsigned char)x;
    }
}

#define W 24       /* a guess covers plaintext bytes 128 .. 128+W-1: value v[i], known bits k[i] */
#define BITS 48    /* known bits a guess must give besides the 3 bytes the attack starts from */
#define ATTACKS 32 /* attack units per search at most; each unit gives a false key with chance 2^-32 or less */

/* m[n-1] from m[n]: m[n] bits 0..16 are m[n-1] bits 8..24, and bit i of m[n] >> 17 is
 * m_i ^ m_i+3 ^ m_i+4 ^ m_i+12 of m[n-1], solved for i = 7 down to 0 */
static unsigned mback(unsigned m) {
    unsigned p = (m & 0x1ffff) << 8, b = m >> 17;
    int i;
    for (i = 7; i >= 0; i--) p |= ((b >> i ^ p >> (i + 3) ^ p >> (i + 4) ^ p >> (i + 12)) & 1) << i;
    return p;
}

/* l[n-1] from l[n]: l[n] bits 0..8 are l[n-1] bits 8..16, and l[n] >> 9 = hl[t] with t = (l ^ l >> 14) & 0xff
 * of l[n-1]. t = u ^ t << 3 ^ t << 6 (u = l[n] >> 9) is solved by two rounds from t = u, as each round fixes
 * three more bits from the bottom; then l = t ^ l >> 14 */
static unsigned lback(unsigned l) {
    unsigned u = l >> 9, h = l & 0x1ff, t = u;
    t = (u ^ t << 3 ^ t << 6) & 0xff;
    t = (u ^ t << 3 ^ t << 6) & 0xff;
    return h << 8 | (t ^ h >> 6);
}

/* 1 if l[127], m[127] give keystream z on every known bit k */
static int fits(unsigned l, unsigned m, const unsigned char *z, const unsigned char *k) {
    unsigned i, x = 0;
    for (i = 0; i < W; i++)
        if (((x = (lstep(&l) ^ 0xff) + mstep(&m) + (x >> 8)) ^ z[i]) & k[i]) return 0;
    return 1;
}

/* One pass of the attack below, with carry c0 into byte 128+j. Returns the number of start states found */
static unsigned pass(const unsigned char *z, const unsigned char *k, unsigned j, unsigned c0, unsigned *lo, unsigned *mo) {
    unsigned fix = j ? 0 : 0x100, l0, l, m, m3, c, a, b, e, i, x, found = 0;
    unsigned z0 = z[j], z1 = z[j + 1], z2 = z[j + 2], z3 = z[j + 3];
    for (l0 = fix; l0 < 0x20000; l0 = (l0 + 1) | fix) {
        /* the bytes of m: x - l byte - carry; the carry out is 1 when l byte + carry > x */
        l = l0;
        a = lstep(&l) ^ 0xff; m = (z0 - a - c0) & 0xff; c = a + c0 > z0;
        a = lstep(&l) ^ 0xff; m |= ((z1 - a - c) & 0xff) << 8; c = a + c > z1;
        a = lstep(&l) ^ 0xff; m |= ((z2 - a - c) & 0xff) << 16; c = a + c > z2;
        m3 = m <<= 1; /* m after byte j+2, but for bit 0 */
        /* Bit 0 is bit 24 of m before byte j: unknown. It only reaches bit 0 of the next m byte, so one
         * test covers both values: e is the bit that makes byte j+3 fit, if either does */
        a = lstep(&l) ^ 0xff;
        b = mstep(&m);
        if ((e = ((z3 - a - c) & 0xff) ^ b) > 1) continue;
        m ^= e << 17;
        for (i = j + 4, x = a + (b ^ e) + c; i < W; i++)
            if (((x = (lstep(&l) ^ 0xff) + mstep(&m) + (x >> 8)) ^ z[i]) & k[i]) break;
        if (i < W) continue;
        for (l = l0, i = 0; i < j; i++) l = lback(l);
        for (m = m3 | e, i = 0; i < j + 3; i++) m = mback(m);
        if (!(l >> 8 & 1) || !(m >> 21 & 1) || !fits(l, m, z, k)) continue; /* [H]: these bits are 1 */
        *lo = l; *mo = m; found++;
    }
    return found;
}

/* [S] section 2, from byte 128+j, with the formulas of [H]: guess l before that byte (16 bits at j = 0, as
 * bit 8 of l[127] is 1, else 17) and the carry into it (0 at j = 0: x[127] = 0), get the bytes of m from
 * x - l byte - carry for bytes j..j+2, test byte j+3 and the other known bits k of keystream z, then step
 * back to l[127] and m[127]. Bytes j..j+3 must be known in full. 1: exactly one start state fits */
static int attack(const unsigned char *z, const unsigned char *k, unsigned j, unsigned *lo, unsigned *mo) {
    return pass(z, k, j, 0, lo, mo) + (j ? pass(z, k, j, 1, lo, mo) : 0) == 1;
}

/* Reverses the start of [H]: k'[] from l[127] and m[127], k[n] = r(k'[n]) ^ s[84+n] */
static void to_key(unsigned l, unsigned m, const unsigned char *s, unsigned char *k) {
    unsigned t[5], n;
    t[0] = l >> 9; t[1] = l & 0xff; t[2] = (m >> 16 & 0x1f) | (m >> 17 & 0xe0); t[3] = m >> 8 & 0xff; t[4] = m & 0xff;
    for (n = 0; n < 5; n++) k[n] = (unsigned char)(rev(t[n]) ^ s[84 + n]);
}

#define PERIODS 32 /* periods tried: 1 to 32 bytes */
#define REPEAT 8   /* at least the last 8 clear bytes, and a whole period, must equal the bytes one period before */

static int scrambled(const unsigned char *s) { return s[20 + (s[13] & 7)] & 0x30; }

/* Kind 1, repetition: the smallest period with which the clear bytes before 128 repeat, carried on 9 bytes */
static int repeats(const unsigned char *s, unsigned char *v, unsigned char *k) {
    int p, i;
    for (p = 1; p <= PERIODS; p++) {
        for (i = 128 - (p > REPEAT ? p : REPEAT); i < 128 && s[i] == s[i - p]; i++) continue;
        if (i < 128) continue;
        for (i = 0; i < 9; i++) v[i] = i < p ? s[128 + i - p] : v[i - p], k[i] = 0xff;
        return 1;
    }
    return 0;
}

/* Kind 2, staircase: before the run of equal bytes that ends at 127 come at least 3 runs, each one byte
 * longer than the one before and the same step higher (or lower). Carried on 9 bytes */
static int stairs(const unsigned char *s, unsigned char *v, unsigned char *k) {
    unsigned char val[4], c;
    int len[4], n, i = 127, left;
    for (n = 0; n < 4; n++)
        for (val[n] = s[i], len[n] = 0; i >= 0 && s[i] == val[n]; i--) len[n]++;
    c = (unsigned char)(val[0] - val[1]);
    for (n = 1; n < 3; n++)
        if ((unsigned char)(val[n] - val[n + 1]) != c || len[n] != len[n + 1] + 1) return 0;
    if (len[0] > len[1] + 1) return 0;
    for (n = len[1] + 1, left = n - len[0], i = 0; i < 9; i++, left--) {
        if (!left) left = ++n, val[0] = (unsigned char)(val[0] + c);
        v[i] = val[0]; k[i] = 0xff;
    }
    return 1;
}

/* Kind 3, GOP header: the start code 00 00 01 b8 among the clear bytes. In MPEG-2 video 4 bytes follow, the
 * last ending in 5 zero bits, then the first picture, an I-picture: 00 00 01 00 and 4 bytes, then its coding
 * extension 00 00 01 b5 8f ff (extension 8; the four f_codes of an I-picture are 15) */
static const unsigned char gopv[22] = {0, 0, 1, 0xb8, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 1, 0xb5, 0x8f, 0xff};
static const unsigned char gopk[22] = {255, 255, 255, 255, 0, 0, 0, 0x1f, 255, 255, 255, 255, 0, 0, 0, 0,
                                       255, 255, 255, 255, 255, 255};
static int gop(const unsigned char *s, unsigned char *v, unsigned char *k) {
    int g, i;
    for (g = 124; g > 128 - 22; g--)
        if (!s[g] && !s[g + 1] && s[g + 2] == 1 && s[g + 3] == 0xb8) break;
    if (g == 128 - 22) return 0;
    for (i = 128 - g; i < 22; i++) v[g + i - 128] = gopv[i], k[g + i - 128] = gopk[i];
    return 1;
}

/* Attack units guess k costs: 1 for an attack from byte 128 (2^16 guesses of l), 4 from further on (2^17
 * guesses and a carry), 0 if it gives too little. *j: the first of 4 bytes known in full */
static int cost(const unsigned char *k, unsigned *j) {
    unsigned i, b, bits = 0;
    for (*j = 0; *j + 3 < W && (k[*j] & k[*j + 1] & k[*j + 2] & k[*j + 3]) != 0xff; ++*j) continue;
    if (*j + 3 >= W) return 0;
    for (i = 0; i < W; i++)
        for (b = i < *j || i > *j + 2 ? k[i] : 0; b; b >>= 1) bits += b & 1;
    return bits < BITS ? 0 : *j ? 4 : 1;
}

/* Tries guess v, k on sector s. *left: attack units this search may still spend */
static int attempt(const unsigned char *s, const unsigned char *v, const unsigned char *k, unsigned char *key, int *left) {
    unsigned char z[W];
    unsigned i, j, l, m;
    int n = cost(k, &j);
    if (!n || *left < n) return 0;
    *left -= n;
    for (i = 0; i < W; i++) z[i] = pal[s[128 + i]] ^ v[i]; /* x[n] = p[s[n]] ^ s'[n] */
    if (!attack(z, k, j, &l, &m)) return 0;
    to_key(l, m, s, key);
    return 1;
}

/* Works out the key of a scrambled sector from its own bytes, trying each kind of guess */
static int key_from(const unsigned char *s, unsigned char *key, int *left) {
    static int (*const kind[3])(const unsigned char *, unsigned char *, unsigned char *) = {repeats, stairs, gop};
    unsigned char v[W], k[W];
    int n;
    if (!scrambled(s)) return 0;
    for (n = 0; n < 3; n++) {
        memset(v, 0, W);
        memset(k, 0, W);
        if (kind[n](s, v, k) && attempt(s, v, k, key, left)) return 1;
    }
    return 0;
}

#define GROUPS 200
#define CHUNK 16    /* sectors per read when reading ahead */
#define AHEAD 20000 /* sectors read ahead at most */

static struct {
    css_read_t read;
    void *arg;
    unsigned sectors;
    unsigned char have[GROUPS], key[GROUPS][5];
    unsigned from[GROUPS], to[GROUPS]; /* the last search that found no key looked at sectors from .. to-1 */
} d;
static unsigned char buf[CHUNK * 2048];

void css_close(void) { memset(&d, 0, sizeof d); }

int css_open(css_read_t read, void *arg, unsigned sectors) {
    css_close();
    if (!read || !sectors) return 0;
    make_tables();
    d.read = read; d.arg = arg; d.sectors = sectors;
    return 1;
}

enum { FAILED, NONE, FOUND }; /* search: a read failed, no key, a key */

#define BACK 4 /* a sector read backwards counts as 4 read forwards: the drive streams forwards, seeks backwards */

/* Tries sector s at lbn, then reads forwards up to hi - 1 and backwards down to lo: 512 sectors forwards,
 * 512 / BACK backwards, then twice as many each way, and so on, AHEAD sectors in all.
 * *from, *to: the sectors looked at */
static int search(const unsigned char *s, unsigned lbn, unsigned lo, unsigned hi, unsigned char *k,
                  unsigned *from, unsigned *to) {
    unsigned f = lbn + 1, b = lbn < hi ? lbn : hi, total = 0, stop, n, i, step = 512;
    int left = ATTACKS, fwd = 1;
    *from = b; *to = f;
    if (key_from(s, k, &left)) return FOUND;
    while (left && total < AHEAD && (f < hi || b > lo)) {
        for (stop = total + (fwd ? step : step / BACK); left && total < stop && total < AHEAD && (fwd ? f < hi : b > lo);
             total += n) {
            n = fwd ? hi - f : b - lo;
            if (n > CHUNK) n = CHUNK;
            if (n > AHEAD - total) n = AHEAD - total;
            if (!d.read(d.arg, fwd ? f : b - n, (int)n, buf)) return FAILED;
            if (fwd) f += n;
            else b -= n;
            *from = b; *to = f;
            for (i = 0; i < n; i++)
                if (key_from(buf + 2048 * i, k, &left)) return FOUND;
        }
        if (!fwd) step *= 2;
        fwd = !fwd;
    }
    return NONE;
}

int css_decrypt(unsigned char *s, unsigned lbn, int group, unsigned first, unsigned end) {
    unsigned hi, from, to;
    if (!d.read || group < 0 || group >= GROUPS || lbn < first || lbn >= end) return 0;
    if (!scrambled(s)) return 1;
    if (!d.have[group]) {
        hi = end < d.sectors ? end : d.sectors; /* never at or beyond end, nor beyond the disc */
        if (d.from[group] <= first && hi <= d.to[group]) return 0; /* looked at all of it before: nothing */
        switch (search(s, lbn, first, hi, d.key[group], &from, &to)) {
        case FAILED: return -1; /* nothing remembered: the next call searches again */
        case NONE: d.from[group] = from; d.to[group] = to; return 0;
        }
        d.have[group] = 1;
    }
    descramble(s, d.key[group], 2048);
    s[20 + (s[13] & 7)] &= 0xcf;
    return 1;
}
