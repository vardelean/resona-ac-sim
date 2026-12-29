// SPDX-License-Identifier: GPL-3.0-or-later
// body.h: the acoustic body: a tone curve, a few low resonances and a short, dense cloud of echoes.
#ifndef BODY_H
#define BODY_H

#include <resona/blocks/common.h>
#include <resona/blocks/eq.h>

#include "filters.h"
#include "params.h"

constexpr uint32_t kModes = 6;
constexpr uint32_t kEchoes = 128;
constexpr uint32_t kEchoSpan = 2048;      // samples, a power of two

struct BodyMode { float hz, q, gain; };
struct BodyModel {
    float scale, modes;                 // resonance tuning and level
    float cut;                          // high-pass, Hz
    float low_hz, low_db, low_q;
    float scoop_hz, scoop_db, scoop_q;
    float pres_hz, pres_db, pres_q;
    float air_hz, air_db;
    float trim_db;                      // loudness match with the direct sound
};

struct BodyEcho { uint16_t delay; float gain; };

struct Body {
    struct Resonator { float b, a1, a2, y1, y2; };
    Biquad cut;
    resona::blocks::EqBand low, scoop, pres, air;
    Resonator mode[kModes];
    float line[2u * kEchoSpan];             // written twice, so echoes read without wrapping
    uint32_t at;
    float x1, x2, trim, gate;
    uint32_t model, model_to;

    void init();
    void reset();
    void load(uint32_t choice);
    void set_model(uint32_t choice) { model_to = choice > kModels ? kModels : choice; }
    void process(float *io, uint32_t n);    // n up to kChunk

private:
    void echoes(float *out, uint32_t n) const;
};

#endif
