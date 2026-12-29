// DTS through an optical output, like ac3.h. A frame lasts 512 samples: 2048 bytes
#ifndef DTS_H
#define DTS_H

#define DTS_SAMPLES 512
#define DTS_BURST 2048
#define DTS_MAX (DTS_BURST - 8)

int dts_size(const unsigned char *frame);  // bytes in the frame that starts here, from its first 8; 0 if it isn't one that fits

void dts_burst(unsigned char *out, const unsigned char *frame, int size);  // writes DTS_BURST bytes
void dts_silence(unsigned char *out);

#endif
