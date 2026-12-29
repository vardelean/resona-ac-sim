// SPDX-License-Identifier: GPL-3.0-or-later
// reverb.cpp: early reflections and an 8-line feedback delay network at half the sample rate.
#include "reverb.h"

#include <resona/math.h>

using resona::blocks::flush;
using resona::blocks::kRate;

namespace {

constexpr float kHalf = 0.5f * kRate;
constexpr float kNorm = 0.353553391f;             // 1 / sqrt(8)
constexpr uint32_t kClearStep = 16u;
constexpr uint32_t kControl = 32u;                // ticks between steps of a moving DECAY
constexpr uint32_t kTicks = kChunk / 2u + 1u;     // the most ticks in one block
constexpr uint32_t kMoving = 4u;                  // lines whose length moves slowly

// Delay lengths at scale 1, samples at half rate.
constexpr float kLineLen[kVerbLines] = {393.5f, 504.5f, 606.5f, 726.5f, 833.5f, 939.5f, 1056.5f, 1194.5f};
constexpr float kDiffLen[kVerbDiffusers] = {56.5f, 86.5f, 120.5f, 183.5f};

struct Voice {
    float scale, diffusion;
    float f_low, f_high;                          // band edges, Hz
    float rt_low, rt_mid, rt_high;                // decay time per band, s
    float loop_cut;                               // high-pass in the loop, Hz
    float mod_ms, mod_hz[2];
    uint32_t taps;                                // early reflections: they feed the network
    float tap_ms[kVerbTaps], tap_g[kVerbTaps];
    float early_out, early_lp;
    float gain;
};

constexpr Voice kVoices[kVerbs] = {
    // a light, bright plate
    {1.34f, 0.60f, 800.0f, 4000.0f, 2.30f, 1.56f, 0.57f, 130.0f, 0.24f, {0.79f, 1.51f},
     0u, {}, {}, 0.0f, 9000.0f, 1.32f},
    // a lively small room
    {0.67f, 0.70f, 300.0f, 4000.0f, 0.80f, 0.82f, 0.68f, 30.0f, 0.15f, {0.71f, 1.37f},
     8u, {11.5f, 19.1f, 22.9f, 28.6f, 36.4f, 41.7f, 45.3f, 65.5f},
     {0.62f, -0.62f, 0.61f, -0.8f, 1.0f, -0.7f, 0.68f, -0.62f}, 0.3f, 7000.0f, 0.75f},
};

constexpr float kHalfBand[2][3] = {{0.06029739f, 0.41259072f, 0.77271565f},
                                   {0.21597144f, 0.60435863f, 0.92388614f}};

float one_pole(float hz) { return 1.0f - resona_expf(-2.0f * RESONA_PI * hz / kHalf); }

}  // namespace

void HalfBand::reset()
{
    for (uint32_t b = 0; b < 2u; ++b)
        for (uint32_t i = 0; i < 3u; ++i) x1[b][i] = y1[b][i] = 0.0f;
}

void HalfBand::branch(uint32_t which, const float *in, float *out, uint32_t n)
{
    for (uint32_t k = 0; k < 3u; ++k) {
        const float g = kHalfBand[which][k];
        float x0 = x1[which][k], y0 = y1[which][k];
        for (uint32_t i = 0; i < n; ++i) {
            const float x = in[i];
            y0 = flush(g * (x - y0) + x0);
            x0 = x;
            out[i] = y0;
        }
        x1[which][k] = x0;
        y1[which][k] = y0;
        in = out;
    }
}

void Verb::init()
{
    voice_to = 0u;
    decay = decay_to = 1.0f;
    load(0u);
    reset();
}

void Verb::load(uint32_t v)
{
    voice = v;
    const Voice &w = kVoices[v];
    float *p = pool;
    const auto slice = [&p](VerbRing &r, uint32_t n) {
        r.buf = p;
        r.size = n;
        r.at = 0u;
        p += n;
    };
    uint32_t longest = 1u;
    for (uint32_t i = 0; i < w.taps; ++i) {
        tap[i] = 1u + static_cast<uint32_t>(w.tap_ms[i] * 0.001f * kHalf);
        if (tap[i] > longest) longest = tap[i];
    }
    slice(input, longest);
    for (uint32_t i = 0; i < kVerbDiffusers; ++i) slice(diff[i], static_cast<uint32_t>(kDiffLen[i] * w.scale + 0.5f));
    depth = w.mod_ms * 0.001f * kHalf;
    a_low = one_pole(w.f_low);
    a_high = one_pole(w.f_high);
    a_early = one_pole(w.early_lp);
    for (uint32_t i = 0; i < kVerbLines; ++i) {
        Line &l = line[i];
        const float len = kLineLen[i] * w.scale;
        base[i] = len;
        slice(l.ring, static_cast<uint32_t>(len + 0.5f) + (i < kMoving ? static_cast<uint32_t>(depth) + 4u : 0u));
        // Biquad designs for the full rate, so the frequency is doubled here.
        l.cut.design(2.0f * w.loop_cut * resona_sqrtf(resona_sqrtf(kLineLen[i] * (1.0f / 782.0f))), 0.7071f, true);
    }
    set_losses();
    wet_cut.design(200.0f, 0.7071f, true);        // 100 Hz at half rate
    for (uint32_t i = 0; i < 2u; ++i) {
        const float a = 2.0f * RESONA_PI * w.mod_hz[i] / kHalf;
        rot_c[i] = resona_cosf(a);
        rot_s[i] = resona_sinf(a);
    }
}

void Verb::set_losses()
{
    const Voice &w = kVoices[voice];
    for (uint32_t i = 0; i < kVerbLines; ++i) {
        const float per_pass = -9.96578428f * base[i] / (kHalf * decay);      // -60 dB in log2, over the decay time
        line[i].g_mid = resona_exp2f(per_pass / w.rt_mid);
        line[i].k_low = resona_exp2f(per_pass / w.rt_low) - line[i].g_mid;
        line[i].k_high = resona_exp2f(per_pass / w.rt_high) - line[i].g_mid;
    }
    trim = w.gain / resona_sqrtf(resona_sqrtf(decay));      // longer tails are louder: take half of it back
}

void Verb::clear_filters()
{
    for (uint32_t i = 0; i < kVerbLines; ++i) {
        line[i].low = line[i].high = 0.0f;
        line[i].cut.reset();
    }
    wet_cut.reset();
    down.reset();
    up.reset();
    early = held = pending = 0.0f;
    odd = false;
    osc_c[0] = 1.0f;  osc_s[0] = 0.0f;
    osc_c[1] = 0.0f;  osc_s[1] = 1.0f;
}

void Verb::reset()
{
    decay = decay_to;
    load(voice_to);
    for (uint32_t i = 0; i < kVerbPool; ++i) pool[i] = 0.0f;
    clear_filters();
    clearing = 0u;
    count = 0u;
    gate = 1.0f;
}

// n ticks of the network. Every line is much longer than a block, so each can be read for the
// whole block before anything is written back.
void Verb::ticks(float *io, uint32_t n)
{
    const Voice &w = kVoices[voice];
    count += n;
    if (count >= kControl) {
        count = 0u;
        if (decay != decay_to) {
            const float step = decay_to - decay;
            decay = resona_fabsf(step) < 0.002f ? decay_to : decay + 0.1f * step;
            set_losses();
        }
    }

    float first[kTicks];
    for (uint32_t t = 0; t < n; ++t) first[t] = 0.0f;
    if (w.taps) {
        for (uint32_t t = 0; t < n; ++t) {
            input.write(io[t]);
            float sum = 0.0f;
            for (uint32_t i = 0; i < w.taps; ++i) sum += w.tap_g[i] * input.back(tap[i]);
            early = flush(early + a_early * (sum - early));
            io[t] = first[t] = early;
        }
    }
    for (uint32_t i = 0; i < kVerbDiffusers; ++i) {
        VerbRing &r = diff[i];
        uint32_t at = r.at;
        for (uint32_t t = 0; t < n; ++t) {
            const float z = r.buf[at];
            const float v = flush(io[t] + w.diffusion * z);
            r.buf[at] = v;
            at = r.next(at);
            io[t] = z - w.diffusion * v;
        }
        r.at = at;
    }

    float move[kMoving][kTicks];
    for (uint32_t i = 0; i < 2u; ++i) {
        float cc = osc_c[i], ss = osc_s[i];
        for (uint32_t t = 0; t < n; ++t) {
            const float c = cc * rot_c[i] - ss * rot_s[i];
            const float s = ss * rot_c[i] + cc * rot_s[i];
            const float k = 1.5f - 0.5f * (c * c + s * s);
            move[i][t] = ss = s * k;
            move[2u + i][t] = cc = c * k;
        }
        osc_c[i] = cc;
        osc_s[i] = ss;
    }

    float o[kVerbLines][kTicks], wet[kTicks];
    for (uint32_t t = 0; t < n; ++t) wet[t] = 0.0f;
    for (uint32_t i = 0; i < kVerbLines; ++i) {
        Line &l = line[i];
        float *const y = o[i];
        VerbRing r = l.ring;
        if (i < kMoving) {      // 4-point interpolated read
            for (uint32_t t = 0; t < n; ++t) {
                const float d = base[i] + depth * move[i][t];
                const uint32_t k = static_cast<uint32_t>(d);
                const float f = d - static_cast<float>(k);
                const float ym = r.back(k - 1u), y0 = r.back(k), y1 = r.back(k + 1u), y2 = r.back(k + 2u);
                const float c1 = 0.5f * (y1 - ym);
                const float c2 = ym - 2.5f * y0 + 2.0f * y1 - 0.5f * y2;
                const float c3 = 0.5f * (y2 - ym) + 1.5f * (y0 - y1);
                y[t] = ((c3 * f + c2) * f + c1) * f + y0;
                r.at = r.next(r.at);
            }
        } else {
            for (uint32_t t = 0; t < n; ++t) {
                y[t] = r.buf[r.at];
                r.at = r.next(r.at);
            }
        }
        const float sign = (i & 1u) ? -1.0f : 1.0f;
        float low = l.low, high = l.high;
        for (uint32_t t = 0; t < n; ++t) {
            const float v = y[t];
            wet[t] += sign * v;
            low = flush(low + a_low * (v - low));
            high = flush(high + a_high * (v - high));
            y[t] = l.g_mid * v + l.k_low * low + l.k_high * (v - high);
        }
        l.low = low;
        l.high = high;
        filter(l.cut, y, y, n);
    }
    for (uint32_t h = 1u; h < kVerbLines; h <<= 1)      // Hadamard mix
        for (uint32_t i = 0; i < kVerbLines; i += h << 1)
            for (uint32_t j = i; j < i + h; ++j)
                for (uint32_t t = 0; t < n; ++t) {
                    const float a = o[j][t], b = o[j + h][t];
                    o[j][t] = a + b;
                    o[j + h][t] = a - b;
                }
    for (uint32_t i = 0; i < kVerbLines; ++i) {
        const float sign = (i & 2u) ? -1.0f : 1.0f;
        for (uint32_t t = 0; t < n; ++t) line[i].ring.write(flush(kNorm * (o[i][t] + sign * io[t])));
    }

    for (uint32_t t = 0; t < n; ++t) io[t] = (wet[t] * kNorm + w.early_out * first[t]) * trim;
    filter(wet_cut, io, io, n);
}

void Verb::process(const float *in, float *out, uint32_t n)
{
    // A new voice: fade out, clear the memory a little at a time, fade in.
    if (clearing) {
        for (uint32_t i = 0; i < n * kClearStep && clearing; ++i) pool[--clearing] = 0.0f;
        if (!clearing) {
            load(voice_to);
            clear_filters();
        }
        for (uint32_t i = 0; i < n; ++i) out[i] = 0.0f;
        return;
    }

    // Down to half rate, through the reverb, and up again.
    float now[kTicks], before[kTicks], wet[kTicks];
    uint32_t pairs = 0;
    bool second = odd;
    for (uint32_t i = 0; i < n; ++i, second = !second) {
        if (second) {
            now[pairs] = in[i];
            before[pairs++] = held;
        } else {
            held = in[i];
        }
    }
    down.branch(0u, now, now, pairs);
    down.branch(1u, before, before, pairs);
    for (uint32_t t = 0; t < pairs; ++t) wet[t] = 0.5f * (now[t] + before[t]);
    ticks(wet, pairs);
    up.branch(0u, wet, now, pairs);
    up.branch(1u, wet, before, pairs);

    const float step = voice != voice_to ? -0.001f : 0.001f;
    uint32_t t = 0;
    for (uint32_t i = 0; i < n; ++i, odd = !odd) {
        float y = pending;
        if (odd) {
            y = now[t];
            pending = before[t++];
        }
        gate = resona::blocks::clampf(gate + step, 0.0f, 1.0f);
        out[i] = y * gate;
    }
    if (voice != voice_to && gate <= 0.0f) clearing = kVerbPool;
}
