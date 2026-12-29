// SPDX-License-Identifier: GPL-3.0-or-later
// ui.h: the screen and the two encoders.
#ifndef UI_H
#define UI_H

#include <resona/module.h>
#include <resona/ui.h>
#include <resona/widgets.h>

#include "params.h"

struct Screen {
    resona::ui::Knob knob[P_COUNT];   // one per parameter
    const char *title;
    uint8_t page, selected;           // the page shown, and the knob selected on it
    bool editing;                     // the last thing done was turning the selected knob
};

void screen_init(Screen &s, const char *title);
void screen_set(Screen &s, uint32_t index, float value);   // a parameter changed from outside
void screen_tick(Screen &s);                               // once a block: eases the animation
void screen_draw(const Screen &s, const resona_ui *ui);
int screen_event(Screen &s, const resona_event &e);        // the index of the parameter changed, or -1
float screen_value(const Screen &s, uint32_t index);

#endif
