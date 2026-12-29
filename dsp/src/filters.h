// SPDX-License-Identifier: GPL-3.0-or-later
// filters.h: the filters and followers of AC Sim. They run over a short block at a time, which
// keeps their state in registers.
#ifndef FILTERS_H
#define FILTERS_H

#include <stdint.h>

#include <resona/blocks/common.h>

constexpr uint32_t kChunk = 16;     // the most frames any stage gets in one call

// Runs any second-order section (a Biquad or the SDK's EqBand) over a block; `in` may be `out`.
template <typename Section>
void filter(Section &f, const float *in, float *out, uint32_t n)
{
    const float b0 = f.b0, b1 = f.b1, b2 = f.b2, a1 = f.a1, a2 = f.a2;
    float z1 = f.z1, z2 = f.z2;
    for (uint32_t i = 0; i < n; ++i) {
        const float x = in[i];
        const float y = b0 * x + z1;
        z1 = resona::blocks::flush(b1 * x - a1 * y + z2);
        z2 = resona::blocks::flush(b2 * x - a2 * y);
        out[i] = y;
    }
    f.z1 = z1;
    f.z2 = z2;
}

// Second-order low-pass or high-pass.
struct Biquad {
    float b0, b1, b2, a1, a2, z1, z2;
    void design(float hz, float q, bool high);
    void reset() { z1 = z2 = 0.0f; }
};

// Peak follower with separate attack and release.
struct Follower {
    float level, att, rel;
    void set(float attack_ms, float release_ms);
    void reset() { level = 0.0f; }
    float process(float x)
    {
        const float a = resona::blocks::absf(x);
        const float c = a > level ? att : rel;
        level = resona::blocks::flush(c * level + (1.0f - c) * a);
        return level;
    }
};

#endif
