// A-weighting filter (aweight.c): the gain of steady sines against the standard curve.
#include <math.h>

#include "aweight.h"
#include "unity.h"

static float gain_db(float freq)
{
    aweight_t f;
    double in = 0, out = 0;

    aweight_reset(&f);
    for (int i = 0; i < 32000; i++) { // 2 s; the first second lets the filter settle
        const float x = sinf(2.0f * (float)M_PI * freq * (float)i / 16000.0f);
        const float y = aweight_step(&f, x);

        if (i >= 16000) {
            in += (double)x * x;
            out += (double)y * y;
        }
    }
    return (float)(10.0 * log10(out / in));
}

TEST_CASE("On sines from 63 Hz to 6.3 kHz: within 0.3 dB of the A-weighting table", "[aweight]")
{
    static const struct {
        float hz, db;
    } table[] = {
        {63, -26.2f}, {125, -16.1f}, {250, -8.6f}, {500, -3.2f}, {1000, 0.0f}, {2000, 1.2f}, {4000, 1.0f}, {6300, -0.1f},
    };

    for (size_t i = 0; i < sizeof(table) / sizeof(table[0]); i++) {
        TEST_ASSERT_FLOAT_WITHIN(0.3f, table[i].db, gain_db(table[i].hz));
    }
}
