// SPDX-License-Identifier: GPL-3.0-or-later
// chorus.h: three slowly moving copies of the signal, scattered so they do not form a comb filter.
#ifndef CHORUS_H
#define CHORUS_H

#include <stdint.h>

#include "filters.h"

struct Ensemble {
    static constexpr uint32_t kSpan = 2048;     // samples, a power of two
    static constexpr uint32_t kCopies = 3;
    static constexpr uint32_t kScatter = 1u + 2u * kCopies;    // one shared, two per copy
    static constexpr uint32_t kSmall = 256;

    float line[kSpan];
    float pass[kScatter][kSmall];               // all-pass delays
    uint32_t at;
    float bass, soft;                           // filter states
    float bass_a, soft_a;
    float c[kCopies], s[kCopies], rot_c[kCopies], rot_s[kCopies];   // one oscillator per copy
    float hz, depth_knob;
    float depth, depth_to, dry, dry_to, wet, wet_to;
    bool resting;                               // the copies are off and their memory is clear

    void init();
    void reset();
    void set_speed(float hertz);
    void set_depth(float x);                    // 0 to 1
    void set_mix(float x);                      // 0: direct sound, 0.5: equal parts, 1: copies only
    void process(float *io, uint32_t n);        // n up to kChunk

private:
    void scatter(uint32_t k, float *io, uint32_t n);
    void set_swing();
    void clear_copies();
};

#endif
