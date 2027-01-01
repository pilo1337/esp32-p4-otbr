// A-weighting filter, see aweight.h. Coefficients from the analog A-weighting poles (20.6, 107.7, 737.9 Hz) by the
// bilinear transform at 16 kHz; the 12.2 kHz section least-squares fitted to the standard curve up to 7 kHz.
#include "aweight.h"

static const float k_b[3][3] = {
    {1.0f, -2.0f, 1.0f},
    {1.0f, -2.0f, 1.0f},
    {1.0f, 0.8f, 0.16f},
};
static const float k_a[3][2] = { // a1, a2 (a0 = 1)
    {-1.983886757267979f, 0.9839516664158143f},
    {-1.7055096337052895f, 0.7159875753453994f},
    {0.65f, 0.083125f},
};
static const float k_gain = 0.9384142673545797f; // 0 dB at 1 kHz

void aweight_reset(aweight_t *f)
{
    for (int i = 0; i < 3; i++) {
        f->z[i][0] = 0.0f;
        f->z[i][1] = 0.0f;
    }
}

float aweight_step(aweight_t *f, float x)
{
    float v = x * k_gain;

    for (int i = 0; i < 3; i++) {
        const float y = k_b[i][0] * v + f->z[i][0];

        f->z[i][0] = k_b[i][1] * v - k_a[i][0] * y + f->z[i][1];
        f->z[i][1] = k_b[i][2] * v - k_a[i][1] * y;
        v = y;
    }
    return v;
}
