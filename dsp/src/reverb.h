// SPDX-License-Identifier: GPL-3.0-or-later
// reverb.h: a light reverb with two voices and a decay control. It runs at half the sample rate.
#ifndef REVERB_H
#define REVERB_H

#include <stdint.h>

#include "filters.h"
#include "params.h"

constexpr uint32_t kVerbLines = 8;
constexpr uint32_t kVerbDiffusers = 4;
constexpr uint32_t kVerbTaps = 8;
constexpr uint32_t kVerbPool = 9100;      // delay memory, samples at half rate

// A delay line in a slice of the pool.
struct VerbRing {
    float *buf;
    uint32_t size, at;
    float back(uint32_t k) const { return buf[at >= k ? at - k : at + size - k]; }   // 1 <= k <= size
    uint32_t next(uint32_t i) const { return i + 1u < size ? i + 1u : 0u; }
    void write(float x)
    {
        buf[at] = x;
        at = next(at);
    }
};

// Half-band filter: two chains of three all-passes, each run once per two samples.
struct HalfBand {
    float x1[2][3], y1[2][3];
    void reset();
    void branch(uint32_t which, const float *in, float *out, uint32_t n);
};

struct Verb {
    struct Line {
        VerbRing ring;
        float low, high;                // filter states
        float g_mid, k_low, k_high;     // loss per pass in three bands
        Biquad cut;
    };
    float pool[kVerbPool];
    VerbRing input, diff[kVerbDiffusers];
    Line line[kVerbLines];
    uint32_t tap[kVerbTaps];
    float a_low, a_high, a_early, early;
    float osc_c[2], osc_s[2], rot_c[2], rot_s[2], depth;
    float base[kVerbLines];
    Biquad wet_cut;
    HalfBand down, up;
    float held, pending;                // the pair of samples in progress
    bool odd;
    float gate;
    float decay, decay_to, trim;        // decay time factor, and the level that goes with it
    uint32_t count;                     // ticks since DECAY last moved
    uint32_t voice, voice_to, clearing; // samples of the pool still to clear

    void init();
    void reset();
    void set_voice(uint32_t v) { voice_to = v < kVerbs ? v : kVerbs - 1u; }
    void set_decay(float factor) { decay_to = factor; }     // 1: the voice's own decay time
    void process(const float *in, float *out, uint32_t n);  // the wet signal only; n up to kChunk

private:
    void load(uint32_t v);
    void set_losses();
    void clear_filters();
    void ticks(float *io, uint32_t n);          // the reverb itself, at half rate
};

#endif
