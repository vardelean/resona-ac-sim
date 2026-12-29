// SPDX-License-Identifier: GPL-3.0-or-later
// main.cpp: the glue between the module interface and your code. You rarely change it.
//
//   dsp.cpp    the algorithm: dsp_init, dsp_param, dsp_process
//   ui.cpp     the screen and the encoders
//   params.h   the parameters
#include <resona/math.h>
#include <resona/module.h>
#include <resona/parameters.h>
#include <resona/ui.h>

#include "dsp.h"
#include "ui.h"

namespace {

// How the host's own parameter page shows the values: PICKUP, MODEL and REV TYPE are lists of names.
struct ParamExt {
    resona_param_ext v[P_COUNT];
    constexpr ParamExt() : v{}
    {
        v[P_MODEL] = resona_param_ext{RESONA_PARAM_CHOICE, 0.0f, kModels + 1u, kModelNames};
        v[P_REV_TYPE] = resona_param_ext{RESONA_PARAM_CHOICE, 0.0f, kVerbs, kVerbNames};
        v[P_PICKUP] = resona_param_ext{RESONA_PARAM_CHOICE, 0.0f, kPickups, kPickupNames};
    }
};
constexpr ParamExt kParamExt{};

// The SDK's inbox holds 12 parameters, so there is one for each dozen.
constexpr uint32_t kInbox = RESONA_PARAMETER_INBOX_CAPACITY;
constexpr uint32_t kInboxes = (P_COUNT + kInbox - 1u) / kInbox;

struct State {
    Dsp dsp;
    resona_parameter_inbox changes[kInboxes];
    Screen screen;
};

void publish(State *st, uint32_t index, float value)
{
    resona_parameter_publish(&st->changes[index / kInbox], index % kInbox, value);
}

void init(void *s, const resona_host *)
{
    State *st = static_cast<State *>(s);
    for (uint32_t k = 0; k < kInboxes; ++k) {
        st->changes[k] = {};
    }
    dsp_init(st->dsp);
    screen_init(st->screen, "AC SIM");
    for (uint32_t i = 0; i < P_COUNT; ++i) {
        dsp_param(st->dsp, i, kParams[i].def);
    }
}

void reset(void *s)
{
    dsp_reset(static_cast<State *>(s)->dsp);
}

void set_param(void *s, uint32_t index, float value)
{
    State *st = static_cast<State *>(s);
    if (index < P_COUNT) {
        publish(st, index, value);
        screen_set(st->screen, index, value);
    }
}

void process(void *s, const float *const *inputs, float *const *outputs, uint32_t frames)
{
    const float *in = inputs[0];   // mono: one channel
    float *out = outputs[0];
    State *st = static_cast<State *>(s);
    for (uint32_t k = 0; k < kInboxes; ++k) {
        float values[kInbox];
        const uint32_t pending = resona_parameter_consume(&st->changes[k], values);
        for (uint32_t i = 0; i < kInbox; ++i) {
            if (pending & (1u << i)) {
                dsp_param(st->dsp, k * kInbox + i, values[i]);
            }
        }
    }
    dsp_process(st->dsp, in, out, frames);
    screen_tick(st->screen);
}

void ui_draw(void *s, const resona_ui *ui)
{
    screen_draw(static_cast<const State *>(s)->screen, ui);
}

void on_event(void *s, const resona_event *e)
{
    State *st = static_cast<State *>(s);
    const int changed = screen_event(st->screen, *e);
    if (changed >= 0 && changed < (int)P_COUNT) {
        publish(st, (uint32_t)changed, screen_value(st->screen, (uint32_t)changed));
    }
}

float get_param(const void *s, uint32_t index)
{
    const State *st = static_cast<const State *>(s);
    return index < (uint32_t)P_COUNT ? screen_value(st->screen, index) : 0.0f;
}

const resona_module kModule = {
    RESONA_MODULE_ABI, sizeof(resona_module),
    "org.vard.ac-sim", "AC Sim", "1.0.0",
    RESONA_LAYOUT_MONO, RESONA_RATE_48000,
    sizeof(State), P_COUNT, kParams, kParamExt.v,
    init, reset, set_param, process, ui_draw, on_event, get_param,
};

}  // namespace

extern "C" RESONA_EXPORT const resona_module *resona_module_get(void)
{
    return &kModule;
}
