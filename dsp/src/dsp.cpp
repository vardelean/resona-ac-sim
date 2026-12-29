// SPDX-License-Identifier: GPL-3.0-or-later
// dsp.cpp: magnetic pickup in, piezo-like signal out, blended with the original, then
// given an acoustic body, a peak limiter, a chorus and a reverb.
#include "dsp.h"

#include <resona/blocks/env.h>
#include <resona/math.h>

using resona::blocks::clampf;
using resona::blocks::kRate;

namespace {

constexpr float kSmooth = 0.002f;       // control smoothing, about 10 ms
constexpr float kGateSq = 1.0e-7f;      // added top fades out below about -70 dBFS
constexpr float kAirGain = 0.4f;        // level of the lifted top end
constexpr float kSnap = 1.056f;         // pick lift above 7 kHz
constexpr float kFadeStep = 1.0f / 256.0f;  // about 5 ms
constexpr uint32_t kSettle = 960u;          // 20 ms of silence while the filters settle
constexpr float kKnee = 12.0f;          // dB, the limiter's soft knee
constexpr float kGain = 1.2735f;        // +2.1 dB, the overall level
constexpr float kGlass = 0.516f;        // how much of the glassy band is held back

void band(resona::blocks::EqBand &b, float shape, float hz, float db, float q = 1.0f)
{
    b.init();
    b.set_shape(shape);
    b.set_q(q);
    b.set_freq(hz);
    b.set_gain(db);
}

// The two kinds of pickup. A single coil is weaker but already has much of the top end that a
// humbucker lacks, so it gets more gain, less lift and fewer added harmonics.
struct Pickup {
    float gain, top_db, presence_hz, presence_db, air;
};
constexpr Pickup kPickup[kPickups] = {
    {1.0f, 12.0f, 3200.0f, 0.0f, 1.0f},
    {1.78f, 6.0f, 4800.0f, -7.0f, 0.4f},
};

void set_tone(Dsp &d)
{
    const Pickup &p = kPickup[d.single ? 1 : 0];
    d.trim = p.gain;
    d.top.set_gain(p.top_db);
    d.presence.set_freq(p.presence_hz);
    d.presence.set_gain(d.presence_knob + p.presence_db);
    d.air_to = d.air_knob * 0.02f * kAirGain * p.air;
}

}  // namespace

void Limiter::init()
{
    att = resona::blocks::Envelope::coef(0.3f);
    rel = resona::blocks::Envelope::coef(120.0f);
    set(0.0f);
    reset();
}

void Limiter::reset()
{
    env = 0.0f;
    target = gain = 1.0f;
    tick = 0u;
}

void Limiter::set(float amount)
{
    thresh = -9.0f - 16.0f * amount;
    slope = 0.8f * clampf(amount * 5.0f, 0.0f, 1.0f);      // 5:1 from 20 %
    floor = resona_db_to_lin(thresh - 0.5f * kKnee);
}

float Limiter::reduce() const
{
    const float over = resona_lin_to_db(env) - thresh + 0.5f * kKnee;
    return resona_db_to_lin(-slope * (over < kKnee ? over * over / (2.0f * kKnee) : over - 0.5f * kKnee));
}

void Limiter::process(float *io, uint32_t n)
{
    float e = env, g = gain;
    for (uint32_t i = 0; i < n; ++i) {
        const float a = resona::blocks::absf(io[i]);
        const float c = a > e ? att : rel;
        e = resona::blocks::flush(c * e + (1.0f - c) * a);
        if ((tick++ & 7u) == 0u) {
            env = e;
            target = e > floor ? reduce() : 1.0f;
        }
        g += (target - g) * 0.1f;
        io[i] *= g;
    }
    env = e;
    gain = g;
}

void dsp_init(Dsp &d)
{
    band(d.low, 1.0f, 210.0f, -7.0f);
    band(d.box, 0.0f, 250.0f, -3.5f, 1.2f);
    band(d.mid, 2.0f, 800.0f, 6.5f);
    d.rumble.design(95.0f, 0.8f, true);
    band(d.top, 2.0f, 6800.0f, 12.0f);
    band(d.presence, 0.0f, 3200.0f, 0.0f, 0.8f);
    d.smooth_top.design(17000.0f, 0.7071f, false);
    d.band_hp.design(2200.0f, 0.7071f, true);
    d.band_lp.design(5000.0f, 0.7071f, false);
    d.air_hp.design(6500.0f, 0.7071f, true);
    d.air_lp.design(18000.0f, 0.7071f, false);
    d.band_env.set(0.3f, 15.0f);
    d.band_hold.set(0.3f, 1500.0f);
    d.snap_hp.design(7000.0f, 0.7071f, true);
    d.glass_hp.design(2300.0f, 0.6f, true);
    d.glass_lp.design(7000.0f, 0.6f, false);
    band(d.full, 0.0f, 170.0f, 0.0f, 0.6f);
    band(d.quack, 0.0f, 1500.0f, 0.0f, 0.6f);
    d.snap_fast.set(0.3f, 12.0f);
    d.snap_slow.set(25.0f, 60.0f);
    d.glass_fast.set(0.4f, 40.0f);
    d.glass_slow.set(250.0f, 1200.0f);
    d.body.init();
    d.chorus.init();
    d.verb.init();
    d.limit.init();
    d.air_knob = 50.0f;
    d.presence_knob = 0.0f;
    d.single = d.single_to = false;
    d.trim = 1.0f;
    d.blend = d.blend_to = 0.7f;
    d.air = d.air_to = kAirGain;
    d.dry = d.dry_to = 1.0f;
    d.wet = d.wet_to = 0.0f;
    d.level = d.level_to = 1.0f;
    dsp_reset(d);
}

void dsp_reset(Dsp &d)
{
    d.low.reset();
    d.box.reset();
    d.mid.reset();
    d.top.reset();
    d.presence.reset();
    d.rumble.reset();
    d.smooth_top.reset();
    d.band_hp.reset();
    d.band_lp.reset();
    d.air_hp.reset();
    d.air_lp.reset();
    d.snap_hp.reset();
    d.glass_hp.reset();
    d.glass_lp.reset();
    d.full.reset();
    d.quack.reset();
    d.band_env.reset();
    d.band_hold.reset();
    d.snap_fast.reset();
    d.snap_slow.reset();
    d.glass_fast.reset();
    d.glass_slow.reset();
    d.limit.reset();
    d.body.reset();
    d.chorus.reset();
    d.verb.reset();
    d.single = d.single_to;
    set_tone(d);
    d.blend = d.blend_to;
    d.air = d.air_to;
    d.dry = d.dry_to;
    d.wet = d.wet_to;
    d.level = d.level_to;
    d.fade = 1.0f;
    d.hold = 0u;
}

void dsp_param(Dsp &d, uint32_t index, float value)
{
    switch (index) {
    case P_PRESENCE:
        d.presence_knob = value;
        set_tone(d);
        break;
    case P_AIR:   // the plain pickup at 0, three quarters piezo at 60, all piezo at 100
        d.blend_to = value < 60.0f ? value * 0.0125f : 0.75f + (value - 60.0f) * 0.00625f;
        d.air_knob = value;
        set_tone(d);
        break;
    case P_LIMIT:
        d.limit.set(clampf(value * 0.01f, 0.0f, 1.0f));
        break;
    case P_MODEL:
        d.body.set_model(static_cast<uint32_t>(clampf(value, 0.0f, static_cast<float>(kModels)) + 0.5f));
        break;
    case P_BODY:
    {   // thin and forward at 0, neutral at 50, full and round at 100
        const float c = value * 0.02f - 1.0f;
        d.full.set_gain(c > 0.0f ? 6.0f * c : 8.0f * c);
        d.quack.set_gain(-3.5f * c);
    }
        break;
    case P_REV_TYPE:
        d.verb.set_voice(static_cast<uint32_t>(clampf(value, 0.0f, static_cast<float>(kVerbs - 1u)) + 0.5f));
        break;
    case P_DECAY:   // x0.4 at 0, the reverb's own time at 50, x2.5 at 100
        d.verb.set_decay(resona_exp2f((value - 50.0f) * 0.0264386f));
        break;
    case P_REV_MIX: {   // the direct sound stays almost whole until the last third
        const float m = clampf(value * 0.01f, 0.0f, 1.0f);
        d.wet_to = m;
        d.dry_to = 1.0f - m * m * m * resona_sqrtf(m);
        break;
    }
    case P_CHO_SPEED:
        d.chorus.set_speed(clampf(value, 0.1f, 5.0f));
        break;
    case P_CHO_DEPTH:
        d.chorus.set_depth(clampf(value * 0.01f, 0.0f, 1.0f));
        break;
    case P_CHO_MIX:
        d.chorus.set_mix(clampf(value * 0.01f, 0.0f, 1.0f));
        break;
    case P_LEVEL:
        d.level_to = resona_db_to_lin(value);
        break;
    case P_PICKUP:
        d.single_to = value >= 0.5f;
        break;
    default:
        break;
    }
}

namespace {

// Up to kChunk frames through the whole chain.
void process_chunk(Dsp &d, const float *in, float *out, uint32_t n)
{
    // PICKUP: fade out, change the filters, let them settle, fade in.
    if (d.single != d.single_to && d.fade <= 0.0f) {
        d.single = d.single_to;
        set_tone(d);
        d.hold = kSettle;
    }
    const float fade_step = d.single != d.single_to ? -kFadeStep : (d.hold ? 0.0f : kFadeStep);
    d.hold = d.hold > n ? d.hold - n : 0u;

    float x[kChunk], a[kChunk], b[kChunk], p[kChunk], lift[kChunk], decay[kChunk], top[kChunk];
    for (uint32_t i = 0; i < n; ++i) x[i] = in[i] * d.trim;

    // Exciter: harmonics of the 2-5 kHz band. The band is normalised by its own envelope, so the
    // amount of new top follows the playing level instead of growing with it.
    filter(d.band_hp, x, b, n);
    filter(d.band_lp, b, b, n);
    {
        Follower env = d.band_env, hold = d.band_hold;
        for (uint32_t i = 0; i < n; ++i) {
            const float e = env.process(b[i]);
            const float u = clampf(b[i] / (e + 1.0e-6f), -1.5f, 1.5f);
            const float gate = e * e / (e * e + kGateSq);
            // The highs of a piezo die away faster than the note: follow the decay since the pick.
            const float r = clampf(1.4f * e / (hold.process(b[i]) + 1.0e-6f), 0.0f, 1.0f);
            lift[i] = r * gate;
            decay[i] = r * resona_sqrtf(r) * gate;
            top[i] = resona::blocks::flush((u * u + 0.7f * u * u * u) * e * decay[i]);
        }
        d.band_env = env;
        d.band_hold = hold;
    }
    filter(d.air_hp, top, top, n);
    filter(d.air_lp, top, top, n);

    // Tone. A piezo starts clear and then mellows, so the upper-mid and top lifts fade with the
    // note, which also keeps pauses quiet.
    filter(d.rumble, x, p, n);
    filter(d.low, p, p, n);
    filter(d.box, p, p, n);
    filter(d.mid, p, a, n);
    for (uint32_t i = 0; i < n; ++i) p[i] += (a[i] - p[i]) * lift[i];
    filter(d.top, p, a, n);
    for (uint32_t i = 0; i < n; ++i) p[i] += (a[i] - p[i]) * decay[i];
    filter(d.smooth_top, p, p, n);
    for (uint32_t i = 0; i < n; ++i) {
        d.air += (d.air_to - d.air) * kSmooth;
        p[i] += d.air * top[i];
    }
    filter(d.presence, p, p, n);

    // Pick attack: lift the top band while it is rising, and hold back the glassy 3-6 kHz for the
    // whole strum, as long as it is louder than its own recent average.
    filter(d.snap_hp, p, b, n);
    {
        Follower fast = d.snap_fast, slow = d.snap_slow;
        for (uint32_t i = 0; i < n; ++i) {
            const float now = fast.process(b[i]), mean = slow.process(b[i]);
            const float rise = clampf(now / (mean + 1.0e-5f) - 1.5f, 0.0f, 3.0f) * (1.0f / 3.0f);
            p[i] += b[i] * rise * kSnap;
        }
        d.snap_fast = fast;
        d.snap_slow = slow;
    }
    filter(d.glass_hp, p, b, n);
    filter(d.glass_lp, b, b, n);
    {
        Follower fast = d.glass_fast, slow = d.glass_slow;
        for (uint32_t i = 0; i < n; ++i) {
            const float now = fast.process(b[i]), mean = slow.process(b[i]);
            p[i] -= b[i] * kGlass * clampf(1.0f - 0.8f * mean / (now + 1.0e-5f), 0.0f, 1.0f);
        }
        d.glass_fast = fast;
        d.glass_slow = slow;
    }

    for (uint32_t i = 0; i < n; ++i) {
        d.blend += (d.blend_to - d.blend) * kSmooth;
        d.fade = clampf(d.fade + fade_step, 0.0f, 1.0f);
        x[i] = (x[i] + (p[i] - x[i]) * d.blend) * d.fade;
    }

    d.body.process(x, n);
    filter(d.full, x, x, n);
    filter(d.quack, x, x, n);
    d.limit.process(x, n);
    d.chorus.process(x, n);
    for (uint32_t i = 0; i < n; ++i) x[i] *= kGain;
    d.verb.process(x, a, n);
    for (uint32_t i = 0; i < n; ++i) {
        d.dry += (d.dry_to - d.dry) * kSmooth;
        d.wet += (d.wet_to - d.wet) * kSmooth;
        d.level += (d.level_to - d.level) * kSmooth;
        out[i] = resona::blocks::flush((x[i] * d.dry + a[i] * d.wet) * d.level);
    }
}

}  // namespace

void dsp_process(Dsp &d, const float *in, float *out, uint32_t frames)
{
    for (uint32_t at = 0; at < frames; at += kChunk) {
        const uint32_t left = frames - at;
        process_chunk(d, in + at, out + at, left < kChunk ? left : kChunk);
    }
}
