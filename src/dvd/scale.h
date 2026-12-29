// How to resize a picture with a chip that can only do: colour = colour + (texture - colour) * weight / 128, or the other
// way round, with each result rounded down and cut off at 0 and 255. No PS2 calls: also tested on the Mac.
#ifndef SCALE_H
#define SCALE_H

enum { SCALE_LANCZOS, SCALE_SHARP, SCALE_SMOOTH, SCALE_METHODS };
enum { SCALE_SET, SCALE_TOWARDS, SCALE_AWAY };

// The steps, in order. As they only add differences, a plain area comes out exactly as it was, and black is black.
// Those that go away from a texel are last, so that nothing is cut off that a later step would bring back
#define SCALE_STEPS 6
extern const struct { signed char tap, op; } scale_steps[SCALE_STEPS];

// Weights of the steps, in 1/128, for a point this far (0 to 1) past the texel that is tap 0
void scale_weights(unsigned char weight[SCALE_STEPS], float offset, int method);

// The same for a column of the 960 that are made of 720. The chip shows each of them twice, half a pixel apart, which blurs
// them a little: here Lanczos is sharper by as much
void scale_columns(unsigned char weight[SCALE_STEPS], int x, int method);

#endif
