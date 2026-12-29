// SPDX-License-Identifier: GPL-3.0-or-later
// ui.cpp: the screen. One knob per parameter, four to a page.
//
//   SELECTOR  turn: move the selection       click: next page
//   CUSTOMIZE turn: change the selected      click or long press: reset it
//
// The SDK's Form holds 12 knobs at most, so this file does the same job for any number.
#include "ui.h"

using namespace resona::ui;

namespace {

constexpr uint32_t kPerPage = 4u;
constexpr uint32_t kPages = (P_COUNT + kPerPage - 1u) / kPerPage;

int32_t knob_x(uint32_t i)
{
    return 46 + 76 * (int32_t)(i % kPerPage);
}

uint32_t knobs_on(uint32_t page)
{
    const uint32_t left = P_COUNT - page * kPerPage;
    return left < kPerPage ? left : kPerPage;
}

Mode mode_of(const Screen &s, uint32_t i)
{
    return i != s.selected ? Rest : (s.editing ? Editing : Selected);
}

// The chosen name in place of a knob's number.
void draw_name(const Screen &s, const resona_ui *ui, uint32_t param, const char *const *names, uint32_t count)
{
    if (s.page != param / kPerPage) {
        return;
    }
    const uint32_t choice = (uint32_t)(s.knob[param].value() + 0.5f);
    const char *const name = names[choice < count ? choice : count - 1u];
    uint32_t width = 0;
    for (; width < 12u && name[width]; ++width) {
    }
    const int32_t x = knob_x(param);
    ui->rect(ui->ctx, x - 36, 115, 72, 18, col::BG);
    ui->text(ui->ctx, x - (int32_t)width * 6, 117, 2, col::INK, name);
}

}  // namespace

void screen_init(Screen &s, const char *title)
{
    s.title = title;
    s.page = s.selected = 0u;
    s.editing = false;
    for (uint32_t i = 0; i < P_COUNT; ++i) {
        const resona_param &p = kParams[i];
        s.knob[i].init(knob_x(i), 84, p.name, p.min, p.max, p.def, p.unit);
        if (p.min > 0.0f && p.max >= 20.0f * p.min) {
            s.knob[i].log_scale();    // a wide positive range reads better on a log scale
        }
    }
    s.knob[P_MODEL].step(1.0f).decimals(0);
    s.knob[P_REV_TYPE].step(1.0f).decimals(0);
    s.knob[P_PICKUP].step(1.0f).decimals(0);
    for (uint32_t i = 0; i < P_COUNT; ++i) {
        s.knob[i].settle(mode_of(s, i));
    }
}

void screen_set(Screen &s, uint32_t index, float value)
{
    if (index < P_COUNT) {
        s.knob[index].set(value);
    }
}

void screen_tick(Screen &s)
{
    for (uint32_t i = 0; i < P_COUNT; ++i) {
        s.knob[i].tick(mode_of(s, i));
    }
}

void screen_draw(const Screen &s, const resona_ui *ui)
{
    const char counter[6] = {(char)('1' + s.page), ' ', '/', ' ', (char)('0' + kPages), 0};
    ui->clear(ui->ctx, col::BG);
    ui->text(ui->ctx, 8, 6, 2, col::INK, s.title);
    detail::text_r(ui, 312, 8, 1, col::MUTED, counter);
    detail::dotted_rule(ui, 28, col::GRID);
    for (uint32_t i = s.page * kPerPage; i < s.page * kPerPage + knobs_on(s.page); ++i) {
        s.knob[i].draw(ui, mode_of(s, i));
    }
    detail::dotted_rule(ui, 144, col::GRID);
    ui->text(ui->ctx, 8, 155, 1, col::MUTED, "TURN: SELECT");
    ui->text(ui->ctx, 120, 155, 1, col::MUTED, "PRESS: RESET");
    detail::text_r(ui, 312, 155, 1, col::MUTED, "CLICK: PAGE");
    draw_name(s, ui, P_MODEL, kModelNames, kModels + 1u);
    draw_name(s, ui, P_REV_TYPE, kVerbNames, kVerbs);
    draw_name(s, ui, P_PICKUP, kPickupNames, kPickups);
}

int screen_event(Screen &s, const resona_event &e)
{
    if (e.input == RESONA_INPUT_SELECTOR) {
        s.editing = false;
        if (e.kind == RESONA_EVENT_CLICK) {
            s.page = (uint8_t)((s.page + 1u) % kPages);
            s.selected = (uint8_t)(s.page * kPerPage);
        } else if (e.kind == RESONA_EVENT_TURN) {
            const int32_t n = (int32_t)knobs_on(s.page), first = (int32_t)(s.page * kPerPage);
            const int32_t at = ((int32_t)s.selected - first + e.value % n + n) % n;
            s.selected = (uint8_t)(first + at);
        }
        return -1;
    }
    if (e.input != RESONA_INPUT_CUSTOMIZE) {
        return -1;
    }
    if (e.kind == RESONA_EVENT_TURN) {
        s.editing = true;
        s.knob[s.selected].turn(e.value);
        return s.selected;
    }
    if (e.kind == RESONA_EVENT_CLICK || e.kind == RESONA_EVENT_LONG) {
        s.editing = false;
        s.knob[s.selected].reset();
        return s.selected;
    }
    return -1;
}

float screen_value(const Screen &s, uint32_t index)
{
    return s.knob[index].value();
}
