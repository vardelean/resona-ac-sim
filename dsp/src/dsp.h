// SPDX-License-Identifier: GPL-3.0-or-later
// dsp.h: the state of AC Sim, and the entry points main.cpp calls.
#ifndef DSP_H
#define DSP_H

#include <stdint.h>

#include <resona/blocks/common.h>
#include <resona/blocks/eq.h>

#include "body.h"
#include "chorus.h"
#include "filters.h"
#include "params.h"
#include "reverb.h"

// Soft-knee peak limiter: turns down the peaks and leaves everything below them alone. The gain
// is never raised, so notes decay naturally.
struct Limiter {
    float env, att, rel;
    float thresh, slope;    // dB, and dB of reduction per dB above the knee
    float floor;            // envelope below which nothing happens
    float target, gain;
    uint32_t tick;
    void init();
    void reset();
    void set(float amount);     // 0..1, 0 is off
    float reduce() const;       // the gain for the present envelope
    void process(float *io, uint32_t n);
};

struct Dsp {
    // tone
    resona::blocks::EqBand low, box, mid, top, presence;
    Biquad rumble, smooth_top;
    // exciter
    Biquad band_hp, band_lp, air_hp, air_lp;
    Follower band_env, band_hold;
    // pick attack
    Biquad snap_hp, glass_hp, glass_lp;
    Follower snap_fast, snap_slow, glass_fast, glass_slow;
    // dynamics
    Limiter limit;
    Body body;
    resona::blocks::EqBand full, quack;
    Ensemble chorus;
    Verb verb;
    // smoothed controls: current value and target
    float blend, blend_to;
    float air, air_to;
    float dry, dry_to;
    float wet, wet_to;
    float level, level_to;
    float trim;
    // settings that PICKUP combines with
    float air_knob, presence_knob;
    // the pickup in use and the one wanted; the sound fades out and in around a change
    bool single, single_to;
    float fade;
    uint32_t hold;
};

void dsp_init(Dsp &d);                                  // once, when the module loads
void dsp_reset(Dsp &d);                                 // clear the signal history, keep the settings
void dsp_param(Dsp &d, uint32_t index, float value);    // a parameter changed (also once at start)
void dsp_process(Dsp &d, const float *in, float *out, uint32_t frames);

#endif
