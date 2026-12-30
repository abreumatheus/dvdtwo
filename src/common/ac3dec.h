// Dolby Digital to stereo, for a TV without a receiver: a minimal AC-3 decoder, written from ATSC A/52B (2005). No PS2 calls,
// so it is also tested on the Mac, against ffmpeg.
// All coding modes, coupling, rematrixing, block switching, delta bit allocation, dither and dynamic range control. The channels
// are mixed down to stereo (LoRo, A/52B 7.8.2) before the transform, which is linear, so only the two output channels are
// transformed. The LFE channel is left out of the mix, as 7.8 allows.
#ifndef AC3DEC_H
#define AC3DEC_H

#include "ac3.h"

typedef struct {
    // What a frame may take from the block before it
    int cplinu, chincpl[5], phsflginu, phsflg[18], cplbegf, cplendf, cplbndstrc[18], cplstrtmant, cplendmant;
    int endmant[5], nrematbd, rematflg[4], deltbae[6], deltnseg[6], deltoffst[6][8], deltlen[6][8], deltba[6][8];
    int sdcycod, fdcycod, sgaincod, dbpbcod, floorcod, csnroffst, fsnroffst[7], fgaincod[7], cplfleak, cplsleak;
    unsigned char exp[7][256], bap[7][256];  // fbw channels 0-4, coupling channel 5, LFE 6
    float cplco[5][18], dynrng[2];
    // Between frames: the second half of the last block of each output channel
    float delay[2][256] __attribute__((aligned(16)));
    unsigned seed;
    int dither, drc;  // dither for mantissas without bits, and dynamic range control: both on, as A/52B says by default
} ac3dec_t;

void ac3dec_init(ac3dec_t *d);

// Decodes one frame of 48 kHz Dolby Digital, which starts at frame and is ac3_size() bytes long, into AC3_SAMPLES pairs of
// 16-bit samples, left then right. 1: done. 0: it isn't a frame this decoder can play; out is silent
int ac3dec_frame(ac3dec_t *d, const unsigned char *frame, short *out);

#endif
