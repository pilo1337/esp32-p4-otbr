// A-weighting (IEC 61672) for 16 kHz samples: three biquads, within 0.1 dB of the standard curve from 20 Hz to 7 kHz
// (the third section fitted, since the bilinear transform bends the 12.2 kHz poles at this rate). Pure.
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    float z[3][2]; // transposed direct form II state per section
} aweight_t;

void aweight_reset(aweight_t *f);

/* One sample in, the A-weighted sample out (0 dB at 1 kHz). */
float aweight_step(aweight_t *f, float x);

#ifdef __cplusplus
}
#endif
