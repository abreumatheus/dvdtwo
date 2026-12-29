// Dolby Digital through an optical output: IEC 61937. Each frame lasts 1536 samples, and takes the place of as many
// samples of 16-bit stereo: 6144 bytes, of which those after the frame are zero.
#ifndef AC3_H
#define AC3_H

#define AC3_SAMPLES 1536
#define AC3_BURST 6144
#define AC3_MAX 2560  // bytes in a frame at 640 kbps, the most there is
#define AC3_HEAD 8    // bytes that go before the frame

int ac3_size(const unsigned char *frame);  // bytes in the frame that starts here, from its first 6; 0 if it isn't one at 48 kHz

// Writes the used part of the burst, and returns its size: AC3_HEAD + size
int ac3_burst(unsigned char *out, const unsigned char *frame, int size);

#endif
