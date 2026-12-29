// SPDX-License-Identifier: GPL-3.0-or-later
// chorus.cpp: an ensemble-like chorus for a mono signal.
#include "chorus.h"

#include <resona/math.h>

using resona::blocks::flush;
using resona::blocks::kRate;

namespace {
constexpr float kMs = 0.001f * kRate;
constexpr float kBase[Ensemble::kCopies] = {12.0f * kMs, 18.5f * kMs, 26.0f * kMs};
constexpr float kRatio[Ensemble::kCopies] = {1.0f, 0.83f, 1.19f};       // unrelated speeds
constexpr float kSign[Ensemble::kCopies] = {0.577f, -0.577f, 0.577f};
constexpr uint32_t kPass[Ensemble::kScatter] = {81u, 113u, 229u, 149u, 251u, 97u, 197u};     // 1.7 to 5.2 ms
constexpr float kPassGain = 0.6f;
}  // namespace

void Ensemble::init()
{
    bass_a = 1.0f - resona_expf(-2.0f * RESONA_PI * 180.0f / kRate);
    soft_a = 1.0f - resona_expf(-2.0f * RESONA_PI * 6000.0f / kRate);
    depth_knob = 0.4f;
    set_speed(0.6f);
    set_mix(0.0f);
    reset();
}

void Ensemble::reset()
{
    for (uint32_t i = 0; i < kSpan; ++i) line[i] = 0.0f;
    for (uint32_t i = 0; i < kSmall; ++i) pass[0][i] = 0.0f;
    clear_copies();
    at = 0u;
    bass = soft = 0.0f;
    c[0] = 1.0f;   s[0] = 0.0f;                 // a third of a turn apart
    c[1] = -0.5f;  s[1] = 0.8660254f;
    c[2] = -0.5f;  s[2] = -0.8660254f;
    depth = depth_to;
    dry = dry_to;
    wet = wet_to;
}

void Ensemble::clear_copies()
{
    for (uint32_t k = 1u; k < kScatter; ++k)
        for (uint32_t i = 0; i < kSmall; ++i) pass[k][i] = 0.0f;
    resting = true;
}

void Ensemble::set_speed(float hertz)
{
    hz = hertz;
    for (uint32_t i = 0; i < kCopies; ++i) {
        const float w = 2.0f * RESONA_PI * hz * kRatio[i] / kRate;
        rot_c[i] = resona_cosf(w);
        rot_s[i] = resona_sinf(w);
    }
    set_swing();
}

void Ensemble::set_depth(float x)
{
    depth_knob = x;
    set_swing();
}

// Less swing at high speed, or the pitch would wobble far more.
void Ensemble::set_swing() { depth_to = 4.5f * kMs * depth_knob / (1.0f + 1.2f * hz); }

void Ensemble::set_mix(float x)
{
    const float d = x < 0.5f ? 1.0f : 2.0f - 2.0f * x;
    const float w = x < 0.5f ? 2.0f * x : 1.0f;
    const float even = 1.0f / resona_sqrtf(d * d + w * w);
    dry_to = d * even;
    wet_to = w * even;
}

// One all-pass over a block; every delay in kPass is longer than a block.
void Ensemble::scatter(uint32_t k, float *io, uint32_t n)
{
    float *const p = pass[k];
    for (uint32_t i = 0; i < n; ++i) {
        const float z = p[(at + i - kPass[k]) & (kSmall - 1u)];
        const float w = flush(io[i] + kPassGain * z);
        p[(at + i) & (kSmall - 1u)] = w;
        io[i] = z - kPassGain * w;
    }
}

void Ensemble::process(float *io, uint32_t n)
{
    constexpr float kSmooth = 0.001f;
    float low[kChunk], in[kChunk], copies[kChunk];
    for (uint32_t i = 0; i < n; ++i) {
        bass = flush(bass + bass_a * (io[i] - bass));   // the bass always stays direct
        low[i] = bass;
        soft = flush(soft + soft_a * (io[i] - bass - soft));
        in[i] = soft;
        copies[i] = 0.0f;
    }
    scatter(0u, in, n);
    for (uint32_t i = 0; i < n; ++i) line[(at + i) & (kSpan - 1u)] = in[i];

    if (wet_to == 0.0f && wet < 1.0e-5f) {
        wet = 0.0f;
        if (!resting) clear_copies();
    } else {
        resting = false;
        const float from = depth;
        for (uint32_t k = 0; k < kCopies; ++k) {
            const float rc = rot_c[k], rs = rot_s[k];
            float cc = c[k], ss = s[k], y[kChunk];
            depth = from;
            for (uint32_t i = 0; i < n; ++i) {
                depth += (depth_to - depth) * kSmooth;
                const float cn = cc * rc - ss * rs;
                const float sn = ss * rc + cc * rs;
                const float even = 1.5f - 0.5f * (cn * cn + sn * sn);
                cc = cn * even;
                ss = sn * even;
                const float d = kBase[k] + depth * ss;
                const uint32_t whole = static_cast<uint32_t>(d), p = at + i - whole;
                const float a = line[p & (kSpan - 1u)], b = line[(p - 1u) & (kSpan - 1u)];
                y[i] = a + (b - a) * (d - static_cast<float>(whole));
            }
            c[k] = cc;
            s[k] = ss;
            scatter(1u + 2u * k, y, n);
            scatter(2u + 2u * k, y, n);
            for (uint32_t i = 0; i < n; ++i) copies[i] += kSign[k] * y[i];
        }
    }
    at = (at + n) & (kSpan - 1u);

    for (uint32_t i = 0; i < n; ++i) {
        dry += (dry_to - dry) * kSmooth;
        wet += (wet_to - wet) * kSmooth;
        io[i] = low[i] + (io[i] - low[i]) * dry + copies[i] * wet;
    }
}
