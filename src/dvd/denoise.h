#ifndef DENOISE_H
#define DENOISE_H

// Separate, 64-byte aligned MPEG 4:2:0 buffers. Dimensions in 16x16 blocks.
// Both buffers belong to DMA outside this call. Pass cached addresses.
void denoise(void *to, const void *from, int cols, int rows, int fields);

#endif
