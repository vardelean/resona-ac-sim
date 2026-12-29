// SPDX-License-Identifier: GPL-3.0-or-later
// filters.cpp: filter design.
#include "filters.h"

#include <resona/blocks/env.h>
#include <resona/math.h>

void Biquad::design(float hz, float q, bool high)
{
    const float w = 2.0f * RESONA_PI * hz / resona::blocks::kRate;
    const float cs = resona_cosf(w), alpha = resona_sinf(w) / (2.0f * q);
    const float inv = 1.0f / (1.0f + alpha);
    b1 = (high ? -(1.0f + cs) : 1.0f - cs) * inv;
    b0 = b2 = (high ? -0.5f : 0.5f) * b1;
    a1 = -2.0f * cs * inv;
    a2 = (1.0f - alpha) * inv;
}

void Follower::set(float attack_ms, float release_ms)
{
    att = resona::blocks::Envelope::coef(attack_ms);
    rel = resona::blocks::Envelope::coef(release_ms);
}
