// SPDX-License-Identifier: GPL-3.0-or-later
// body.cpp: the acoustic body.
#include "body.h"
#include "body_tables.h"

#include <resona/math.h>

using resona::blocks::flush;
using resona::blocks::kRate;

constexpr float kWet = 0.8f;      // share of the body against the direct sound

void Body::init()
{
    cut.reset();
    low.init(); scoop.init(); pres.init(); air.init();
    air.set_shape(2.0f);
    model_to = kModels;
    load(kModels);
    reset();
}

void Body::load(uint32_t choice)
{
    model = choice;
    if (choice == 0u) return;
    const BodyModel &m = kBodyModels[choice - 1u];
    trim = resona_db_to_lin(m.trim_db);
    cut.design(m.cut, 0.75f, true);
    const auto bell = [](resona::blocks::EqBand &b, float hz, float db, float q) {
        b.freq = hz; b.gain = db; b.q = q;
        b.design();
    };
    bell(low, m.low_hz, m.low_db, m.low_q);
    bell(scoop, m.scoop_hz, m.scoop_db, m.scoop_q);
    bell(pres, m.pres_hz, m.pres_db, m.pres_q);
    bell(air, m.air_hz, m.air_db, 1.0f);
    for (uint32_t i = 0; i < kModes; ++i) {
        const float w = 2.0f * RESONA_PI * kBodyModes[i].hz * m.scale / kRate;
        const float alpha = resona_sinf(w) / (2.0f * kBodyModes[i].q);
        const float inv = 1.0f / (1.0f + alpha);
        mode[i].b = alpha * inv * kBodyModes[i].gain * m.modes;
        mode[i].a1 = 2.0f * resona_cosf(w) * inv;
        mode[i].a2 = (1.0f - alpha) * inv;
    }
}

void Body::reset()
{
    if (model != model_to) load(model_to);
    cut.reset(); low.reset(); scoop.reset(); pres.reset(); air.reset();
    for (uint32_t i = 0; i < kModes; ++i) mode[i].y1 = mode[i].y2 = 0.0f;
    for (uint32_t i = 0; i < 2u * kEchoSpan; ++i) line[i] = 0.0f;
    at = 0u;
    x1 = x2 = 0.0f;
    gate = model ? 1.0f : 0.0f;
}

// The sum of the echoes for n frames from `at` on. Eight frames at a time share each echo's delay
// and gain, which is several times faster than one by one.
void Body::echoes(float *out, uint32_t n) const
{
    const BodyEcho *const echo = kBodyEchoes[model ? model - 1u : 0u];
    const float *now = &line[at + kEchoSpan];
    uint32_t i = 0;
    for (; i + 8u <= n; i += 8u, now += 8) {
        float s0 = 0.0f, s1 = 0.0f, s2 = 0.0f, s3 = 0.0f, s4 = 0.0f, s5 = 0.0f, s6 = 0.0f, s7 = 0.0f;
        for (uint32_t k = 0; k < kEchoes; ++k) {
            const float *const p = now - echo[k].delay;
            const float g = echo[k].gain;
            s0 += p[0] * g; s1 += p[1] * g; s2 += p[2] * g; s3 += p[3] * g;
            s4 += p[4] * g; s5 += p[5] * g; s6 += p[6] * g; s7 += p[7] * g;
        }
        out[i] = s0; out[i + 1u] = s1; out[i + 2u] = s2; out[i + 3u] = s3;
        out[i + 4u] = s4; out[i + 5u] = s5; out[i + 6u] = s6; out[i + 7u] = s7;
    }
    for (; i < n; ++i, ++now) {
        float s = 0.0f;
        for (uint32_t k = 0; k < kEchoes; ++k) s += *(now - echo[k].delay) * echo[k].gain;
        out[i] = s;
    }
}

void Body::process(float *io, uint32_t n)
{
    // A new model is loaded only after the old one has faded out, so switching does not click.
    if (model != model_to && gate <= 0.0f) load(model_to);
    const float step = model != model_to ? -0.002f : (model ? 0.002f : 0.0f);

    float t[kChunk], wood[kChunk], cloud[kChunk];
    filter(cut, io, t, n);
    filter(low, t, t, n);
    filter(scoop, t, t, n);
    filter(pres, t, t, n);
    filter(air, t, t, n);

    float push[kChunk];     // drives the resonances
    for (uint32_t i = 0; i < n; ++i) {
        push[i] = t[i] - x2;
        x2 = x1;
        x1 = t[i];
        wood[i] = 0.0f;
    }
    for (uint32_t k = 0; k < kModes; ++k) {
        const float b = mode[k].b, a1 = mode[k].a1, a2 = mode[k].a2;
        float y1 = mode[k].y1, y2 = mode[k].y2;
        for (uint32_t i = 0; i < n; ++i) {
            const float y = flush(b * push[i] + a1 * y1 - a2 * y2);
            y2 = y1;
            y1 = y;
            wood[i] += y;
        }
        mode[k].y1 = y1;
        mode[k].y2 = y2;
    }

    for (uint32_t done = 0; done < n;) {
        const uint32_t room = kEchoSpan - at, part = n - done < room ? n - done : room;
        for (uint32_t i = 0; i < part; ++i) line[at + i] = line[at + kEchoSpan + i] = t[done + i];
        echoes(cloud + done, part);
        at = (at + part) & (kEchoSpan - 1u);
        done += part;
    }

    float g = gate;
    for (uint32_t i = 0; i < n; ++i) {
        g = resona::blocks::clampf(g + step, 0.0f, 1.0f);
        io[i] += ((t[i] * kDirect + wood[i] + cloud[i]) * trim - io[i]) * kWet * g;
    }
    gate = g;
}
