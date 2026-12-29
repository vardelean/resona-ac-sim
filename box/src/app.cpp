// SPDX-License-Identifier: GPL-3.0-or-later
// AC Sim App: the Resona Box as a dedicated acoustic guitar simulator.
//
//   - runs the AC Sim pack (org.vard.ac-sim, built from ../dsp) in the App's own effect graph:
//     Guitar -> AC Sim -> Output; USB and Bluetooth play through
//   - two screens: a list of eight presets, and a panel with the playing preset's controls, four
//     to a page
//   - changes are heard at once but stored only by a save (double click, or in the editor);
//     until then the preset's name has a star. Choosing another preset drops them
//   - PICKUP belongs to the guitar, so all presets share it; it, on/off and the last preset used
//     are saved automatically
//   - MIDI (USB, Bluetooth, MIDI jack): Program Change chooses the sound, CCs set the controls,
//     on the Box's MIDI channel; a MIDI page shows the channel and the map
//   - an editor (web page or phone) speaks the SysEx protocol below and is sent the state
//     whenever it changes
//   - without the pack installed, plays the guitar dry and says why on the screen
//
// Encoder 1 (SELECTOR, top):
//   list:  turn = move through the presets and MIDI, click = choose, hold = back to the panel
//   MIDI page: turn = MIDI channel, click or hold = back to the list
//   panel: turn = choose a control (pages follow), or change it while editing
//          click = start / finish editing, double click = save the preset, hold = open the list
// Encoder 2 (footswitch): press = effect on/off (bypass), as the switch goes down;
//   turn = change the chosen control directly (panel), move through the list, or the channel
#include <resona/platform.h>
#include <resona/ui.h>
#include <resona/effects.hpp>

// The pack's parameter table (names, ranges, defaults, units): one source of truth.
#include "../../dsp/src/params.h"

namespace {

const resona_platform *P;
resona::Effects g_fx;
resona_effect_handle g_sim;

constexpr const char *kPackId = "org.vard.ac-sim";
// Used only when several versions of the pack are installed and the plain ID is ambiguous.
// Keep it equal to "version" in ../dsp/resona.project.json.
constexpr const char *kPackVersion = "1.0.0";

constexpr uint32_t kTimerSave = 1;
constexpr uint32_t kSaveDelayMs = 1500;      // write storage once the knob has rested
constexpr uint32_t kStoreMagic = 0x41435349;  // 'ACSI'
constexpr uint32_t kStoreVersion = 1;

// The sounds: starting points at about the same loudness. In the order of params.h, without PICKUP.
constexpr uint32_t kSounds = 8;
constexpr uint32_t kNameLen = 12;
struct Preset { const char *name; float value[P_COUNT - 1]; };
//                LIMIT MODEL BODY PRESENCE AIR | CHORUS speed depth mix | REVERB type decay mix | LEVEL
const Preset kPresets[kSounds] = {
    {"STAGE",      {50, 3, 50, 4, 60, 0.6f, 40, 0, 0, 50, 15, 0}},
    {"STRUMMING",  {65, 3, 40, 3, 60, 0.6f, 40, 0, 0, 35, 12, 1.5f}},
    {"FINGERPICK", {35, 3, 55, 4, 65, 0.6f, 40, 0, 0, 75, 22, -0.5f}},
    {"WOODY ROOM", {50, 2, 50, 4, 60, 0.6f, 40, 0, 1, 50, 18, -0.5f}},
    {"WARM",       {50, 1, 55, 3, 55, 0.6f, 40, 0, 0, 50, 15, -1.5f}},
    {"CHORUS",     {50, 3, 50, 4, 60, 0.4f, 80, 35, 0, 55, 18, 0.5f}},
    {"AMBIENT",    {50, 3, 50, 3, 60, 0.4f, 60, 20, 0, 100, 35, 0}},
    {"DRY",        {50, 3, 50, 4, 60, 0.6f, 40, 0, 0, 50, 0, 0}},
};

// The list: the presets, then the MIDI page.
constexpr uint32_t kMidiItem = kSounds;
constexpr uint32_t kItems = kMidiItem + 1;
constexpr uint32_t kGroups = 2;
const char *const kGroupName[kGroups] = {"PRESETS", "SETUP"};
const uint8_t kGroupFirst[kGroups + 1] = {0, kMidiItem, kItems};
constexpr uint32_t kSavedMs = 2000;      // how long the SAVED popup stays

// Encoder 1 clicks, timed here: the firmware's own double click also fires when one short push
// bounces. Times are from the last accepted click.
constexpr uint32_t kBounceMs = 80;       // a click sooner than this is the same push: ignored
constexpr uint32_t kDoubleMs = 350;      // a click up to this late makes a double click

// MIDI: one CC per control from kCcFirst, in the order of params.h, then on/off and the sound.
constexpr uint8_t kCcFirst = 14;
constexpr uint8_t kCcOnOff = kCcFirst + P_COUNT;       // 64-127 on, 0-63 bypass
constexpr uint8_t kCcSound = kCcOnOff + 1;             // 0-7: the sound, in list order

// Editor protocol, SysEx: F0 7D 41 53 <version> <command> <data...> F7 (7D: non-commercial ID).
//   editor -> box: 01 hello (the box answers with the names and the state, and keeps the editor
//                     informed)
//                  02 p v0 v1 v2: set parameter p (0..12, the order of params.h) of the playing
//                     sound to min + v / 100, v = v0 | v1 << 7 | v2 << 14
//                  03 s: sound s (0..7)   04 b: on (1) / bypass (0)   05 c: MIDI channel (0 = omni)
//                  06 c...: rename the playing sound, up to 12 ASCII characters
//                  07: save the playing sound
//   box -> editor: 10 s on ch edited, then parameters 0..12 of the playing sound as v0 v1 v2 each
//                  11: the names of all sounds, 12 characters each, padded with spaces
constexpr uint8_t kSxId[3] = {0x7D, 0x41, 0x53};   // 'A' 'S'
constexpr uint8_t kSxVersion = 2;
constexpr uint8_t kSxHello = 0x01, kSxSet = 0x02, kSxSound = 0x03, kSxOn = 0x04, kSxChannel = 0x05,
                  kSxRename = 0x06, kSxSave = 0x07;
constexpr uint8_t kSxState = 0x10, kSxNames = 0x11;
constexpr uint32_t kSxHead = 6;          // F0, ID, version, command
constexpr uint32_t kSxStateLen = kSxHead + 4 + 3 * P_COUNT + 1;
constexpr uint32_t kSxNamesLen = kSxHead + kSounds * kNameLen + 1;
constexpr uint32_t kSxIntervalMs = 33;   // at most this often, while something changes

// The panel: the controls in the order of params.h, four to a page.
constexpr uint32_t kPerPage = 4;
constexpr uint32_t kPages = (P_COUNT + kPerPage - 1) / kPerPage;

const char *const kLabel[P_COUNT] = {
    "PICKUP", "LIMITER", "MODEL", "BODY", "PRESENCE", "AIR", "CHORUS SPEED", "CHORUS DEPTH", "CHORUS MIX",
    "REVERB TYPE", "REVERB DECAY", "REVERB MIX", "LEVEL"};

// How far one detent moves each parameter, in its own units, and the decimals shown.
const float kStep[P_COUNT] = {1, 1, 1, 1, 0.5f, 1, 0.1f, 1, 1, 1, 1, 1, 0.5f};
const uint8_t kDecimals[P_COUNT] = {0, 0, 0, 0, 1, 0, 1, 0, 0, 0, 0, 0, 1};

struct Saved {
    uint32_t magic, version;
    float value[kSounds][P_COUNT];      // the stored presets (P_PICKUP unused)
    float pickup;
    char name[kSounds][kNameLen + 1];
    uint8_t sound, on, slot;
};

enum Screen : int { kPanel, kList, kMidi };

struct State {
    Saved s;
    float live[P_COUNT];    // the playing preset as it sounds now, saved or not (P_PICKUP unused)
    uint32_t popup_ms;      // time left for the popup with the result of a save
    int save_error;         // that result
    uint32_t click_ms;      // when Encoder 1 was last clicked
    int clicked;            // click_ms is valid
    int click_first;        // that click may be the first of a double click
    int owned;              // the App owns audio (effects_begin succeeded)
    int ready;              // AC Sim runs in the graph
    int error;              // why not, when not ready
    int screen;             // kPanel, kList or kMidi
    int editing;            // panel: Encoder 1 turns change the chosen control
    uint32_t cursor;        // list: the highlighted item
    int32_t scroll;         // list: the first entry shown
    int map[P_COUNT];       // our parameter -> the pack's parameter index
    int32_t midi_ch;        // the Box's MIDI channel: 0 = omni, 1..16
    int ed_active;          // an editor said hello: keep it informed
    uint32_t ed_port;       // where it is (RESONA_MIDI_*)
    int ed_pending;         // the state changed since it was last sent
    int ed_names;           // and so did the names
    uint32_t ed_wait_ms;    // time left before the next send
    int dirty;
};

// Colours, from the logo: amber for what you are touching, cyan for what is playing.
const uint16_t kBg = RESONA_RGB(8, 10, 16);
const uint16_t kTile = RESONA_RGB(20, 24, 34);
const uint16_t kTileSel = RESONA_RGB(34, 30, 22);
const uint16_t kTileEdit = RESONA_RGB(58, 42, 14);
const uint16_t kInk = RESONA_RGB(232, 227, 211);
const uint16_t kDim = RESONA_RGB(84, 90, 108);
const uint16_t kFaint = RESONA_RGB(44, 50, 64);
const uint16_t kTrack = RESONA_RGB(78, 88, 112);
const uint16_t kAmber = RESONA_RGB(255, 160, 0);
const uint16_t kCyan = RESONA_RGB(39, 206, 212);
const uint16_t kRed = RESONA_RGB(240, 70, 60);

constexpr int32_t kScreenW = 320, kScreenH = 172;
constexpr int32_t kHeaderH = 24;

bool streq(const char *a, const char *b)
{
    while (*a && *a == *b) { ++a; ++b; }
    return *a == *b;
}

float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
int32_t iround(float v) { return (int32_t)(v >= 0.0f ? v + 0.5f : v - 0.5f); }
bool finite(float v) { return v == v && v > -1e30f && v < 1e30f; }

// log2, good to about 0.001: only for the travel of CHORUS SPEED.
float log2f_small(float v)
{
    float e = 0.0f;
    while (v >= 2.0f) { v *= 0.5f; e += 1.0f; }
    while (v < 1.0f) { v *= 2.0f; e -= 1.0f; }
    const float x = v - 1.0f;
    return e + x * (1.4386f + x * (-0.6778f + x * (0.3218f - x * 0.0830f)));
}

float exp2f_small(float x)
{
    float r = 1.0f;
    while (x >= 1.0f) { r *= 2.0f; x -= 1.0f; }
    while (x < 0.0f) { r *= 0.5f; x += 1.0f; }
    return r * (1.0f + x * (0.6951786f + x * (0.2261485f + x * 0.0782764f)));
}

// The names of a choice, or null for a control with a range.
const char *const *choices(uint32_t p)
{
    return p == P_PICKUP ? kPickupNames : (p == P_MODEL ? kModelNames : (p == P_REV_TYPE ? kVerbNames : nullptr));
}

// The playing sound's setting of parameter p.
float &value(State *st, uint32_t p) { return p == P_PICKUP ? st->s.pickup : st->live[p]; }
float value(const State *st, uint32_t p) { return p == P_PICKUP ? st->s.pickup : st->live[p]; }

// Whether the playing preset differs from what is stored.
bool edited(const State *st)
{
    for (uint32_t p = 0; p < P_COUNT; ++p) {
        const float d = value(st, p) - st->s.value[st->s.sound][p];
        if (p != P_PICKUP && (d > 0.005f || d < -0.005f)) return true;
    }
    return false;
}

void recall(State *st)
{
    for (uint32_t p = 0; p < P_COUNT; ++p) st->live[p] = st->s.value[st->s.sound][p];
}

// Position of a value along its control's travel, 0..1 (CHORUS SPEED on a log scale), and back.
float travel(uint32_t p, float v)
{
    const float lo = kParams[p].min, hi = kParams[p].max;
    return clampf(p == P_CHO_SPEED ? log2f_small(v / lo) / log2f_small(hi / lo) : (v - lo) / (hi - lo), 0.0f, 1.0f);
}

float from_travel(uint32_t p, float t)
{
    const float lo = kParams[p].min, hi = kParams[p].max;
    return clampf(p == P_CHO_SPEED ? lo * exp2f_small(t * log2f_small(hi / lo)) : lo + t * (hi - lo), lo, hi);
}

// A setting within its range; a choice is a whole number.
float valid(uint32_t p, float v)
{
    if (!finite(v)) return kParams[p].def;
    v = clampf(v, kParams[p].min, kParams[p].max);
    return choices(p) ? (float)iround(v) : v;
}

// Names are plain capitals: what the Box's screen shows best.
void set_name(char *to, const char *from, uint32_t len)
{
    uint32_t n = 0;
    for (; n < len && n < kNameLen && from[n]; ++n) {
        const char c = from[n];
        to[n] = c >= 'a' && c <= 'z' ? (char)(c - 'a' + 'A') : (c >= ' ' && c <= '~' ? c : ' ');
    }
    while (n > 0 && to[n - 1] == ' ') --n;
    while (n <= kNameLen) to[n++] = 0;
}

// "3 FINGERPICK": numbered as Program Change counts them.
void numbered_name(const State *st, uint32_t m, char *out, uint32_t cap)
{
    P->format(out, cap, "%d %s", (int)(m + 1), st->s.name[m]);
}

// ---------------------------------------------------------------------------------------------
// Sound

void send_param(State *st, uint32_t p)
{
    if (!st->ready || st->map[p] < 0) return;
    P->effect_param_set(g_sim, (uint32_t)st->map[p], value(st, p));
}

void send_all(State *st)
{
    for (uint32_t p = 0; p < P_COUNT; ++p) send_param(st, p);
}

// Guitar through AC Sim when it runs and is on; otherwise dry. USB and Bluetooth always play.
int route(State *st)
{
    if (!st->owned) return RESONA_ERR_STATE;
    const bool wet = st->ready && st->s.on;
    const uint32_t src = wet ? (uint32_t)g_sim : resona::Effects::Guitar;
    g_fx.clear_routes();
    if (wet) g_fx.connect(resona::Effects::Guitar, g_sim, 1.0f, 0, 0);
    g_fx.output(src);
    g_fx.capture(src);
    g_fx.connect(resona::Effects::Usb, resona::Effects::Output, 1.0f, 0, 0);
    g_fx.connect(resona::Effects::Usb, resona::Effects::Output, 1.0f, 1, 1);
    g_fx.connect(resona::Effects::Bluetooth, resona::Effects::Output, 1.0f, 0, 0);
    g_fx.connect(resona::Effects::Bluetooth, resona::Effects::Output, 1.0f, 1, 1);
    const int rc = g_fx.commit();
    if (rc) P->log("ac sim app: graph commit failed");
    return rc;
}

void map_params(State *st)
{
    resona_effect_info info = {};
    info.version = RESONA_EFFECTS_VERSION;
    info.size = sizeof info;
    const uint32_t count = g_fx.info(g_sim, &info) == RESONA_OK ? info.param_count : 0u;
    for (uint32_t i = 0; i < P_COUNT; ++i) {
        st->map[i] = -1;
        for (uint32_t j = 0; j < count && j < 32u; ++j) {
            resona_effect_param pi;
            if (g_fx.param_info(g_sim, j, &pi) == RESONA_OK && streq(pi.name, kParams[i].name)) {
                st->map[i] = (int)j;
                break;
            }
        }
        if (st->map[i] < 0 && count == P_COUNT) st->map[i] = (int)i;  // same table, same order
    }
}

void setup_audio(State *st)
{
    if (!st->owned) {
        const int rc = g_fx.begin(P);
        if (rc) { st->error = rc; return; }
        st->owned = 1;
    }
    if (!g_sim) {
        g_fx.clear_error();
        g_sim = g_fx.pack(kPackId);
        if (!g_sim && g_fx.error() == RESONA_ERR_PACK_AMBIGUOUS) {
            g_fx.clear_error();
            g_sim = g_fx.pack(kPackId, kPackVersion);
        }
        if (!g_sim) st->error = g_fx.error();
        g_fx.clear_error();
    }
    st->ready = g_sim != 0;
    if (st->ready) {
        st->error = 0;
        map_params(st);
        send_all(st);
    }
    const int rc = route(st);
    if (rc && st->ready) { st->ready = 0; st->error = rc; route(st); }
    P->log(st->ready ? "ac sim app: AC Sim running" : "ac sim app: AC Sim pack not available, dry");
}

// ---------------------------------------------------------------------------------------------
// Storage

void defaults(Saved &s)
{
    s.magic = kStoreMagic;
    s.version = kStoreVersion;
    for (uint32_t m = 0; m < kSounds; ++m) {
        for (uint32_t p = 1; p < P_COUNT; ++p) s.value[m][p] = kPresets[m].value[p - 1];
        s.value[m][P_PICKUP] = 0.0f;
        set_name(s.name[m], kPresets[m].name, kNameLen);
    }
    s.pickup = kParams[P_PICKUP].def;
    s.sound = 0;
    s.on = 1;
    s.slot = P_MODEL;
}

void load(State *st)
{
    Saved s;
    if (P->app_store_read(0, &s, sizeof s) != RESONA_OK || s.magic != kStoreMagic ||
        s.version != kStoreVersion) {
        defaults(st->s);
        return;
    }
    for (uint32_t m = 0; m < kSounds; ++m) {
        for (uint32_t p = 0; p < P_COUNT; ++p) s.value[m][p] = valid(p, s.value[m][p]);
        char name[kNameLen + 1];
        set_name(name, s.name[m], kNameLen);
        set_name(s.name[m], name[0] ? name : kPresets[m].name, kNameLen);
    }
    s.pickup = valid(P_PICKUP, s.pickup);
    if (s.sound >= kSounds) s.sound = 0;
    s.on = s.on ? 1 : 0;
    if (s.slot >= P_COUNT) s.slot = 0;
    st->s = s;
}

void save_later() { P->timer_start(kTimerSave, kSaveDelayMs, 1); }

// Save: the playing preset's settings become the stored ones.
void save_preset(State *st)
{
    const Saved before = st->s;
    for (uint32_t p = 0; p < P_COUNT; ++p) {
        if (p != P_PICKUP) st->s.value[st->s.sound][p] = st->live[p];
    }
    st->save_error = P->app_store_write(0, &st->s, sizeof st->s);
    if (st->save_error != RESONA_OK) st->s = before;    // still edited
    st->popup_ms = kSavedMs;
}

// ---------------------------------------------------------------------------------------------
// Drawing

void text_center(const resona_ui *ui, int32_t cx, int32_t y, uint32_t scale, uint16_t c, const char *t)
{
    ui->text(ui->ctx, cx - resona_ui_text_width(scale, t) / 2, y, scale, c, t);
}

// "50", "-1.5", "BRIGHT": the value as text, without float formatting.
void format_value(uint32_t p, float v, char *out, uint32_t cap)
{
    if (choices(p)) { P->format(out, cap, "%s", choices(p)[iround(v)]); return; }
    if (kDecimals[p] == 0) { P->format(out, cap, "%d", (int)iround(v)); return; }
    const int32_t n = iround(v * 10.0f), a = n < 0 ? -n : n;
    P->format(out, cap, "%s%d.%d", n < 0 ? "-" : "", (int)(a / 10), (int)(a % 10));
}

// The status chip at the top right: ON, BYPASS, NO PACK, or PREVIEW. Lab's preview cannot load
// packs and answers UNSUPPORTED; the Box answers PACK_ID when the Sound Module is missing.
bool previewing(const State *st) { return !st->ready && st->error == RESONA_ERR_UNSUPPORTED; }

void draw_chip(const State *st, const resona_ui *ui)
{
    const bool preview = previewing(st);
    const char *chip = preview ? "PREVIEW" : (!st->ready ? "NO PACK" : (st->s.on ? "ON" : "BYPASS"));
    const uint16_t cc = preview ? kDim : (!st->ready ? kRed : (st->s.on ? kCyan : kDim));
    ui->rect(ui->ctx, 248, 4, 68, 16, cc);
    text_center(ui, 282, 9, 1, kBg, chip);
}

void upper(char *s)
{
    for (; *s; ++s) if (*s >= 'a' && *s <= 'z') *s = (char)(*s - 'a' + 'A');
}

// When the pack is not running: one line at the bottom saying why.
void draw_problem(const State *st, const resona_ui *ui)
{
    if (st->ready) return;
    char msg[64];
    const bool preview = previewing(st);
    if (preview) {
        P->format(msg, sizeof msg, "LAB PREVIEW: THE EFFECT ITSELF RUNS ON THE BOX");
    } else if (st->error == RESONA_ERR_PACK_ID) {
        P->format(msg, sizeof msg, "INSTALL THE AC SIM SOUND MODULE (%s)", kPackId);
    } else {
        P->format(msg, sizeof msg, "AC SIM PACK: %s", resona_error_string(st->error));
    }
    upper(msg);
    ui->rect(ui->ctx, 0, kScreenH - 11, kScreenW, 11, kBg);
    ui->text(ui->ctx, 6, kScreenH - 9, 1, preview ? kDim : kRed, msg);
}

// A small downward chevron: "this title opens a list".
void draw_chevron(const resona_ui *ui, int32_t x, int32_t y, uint16_t c)
{
    for (int32_t k = 0; k < 4; ++k) ui->rect(ui->ctx, x + k, y + k, 9 - 2 * k, 1, c);
}

// --- Panel ---------------------------------------------------------------------------------

constexpr int32_t kTileW = 158, kTileH = 71;
constexpr int32_t kTextW = 106;            // room for name and value, left of the ring
constexpr int32_t kRingX = 132, kRingY = 46, kRingR = 17;

void draw_tile(const State *st, const resona_ui *ui, uint32_t slot)
{
    const uint32_t p = slot;
    const uint32_t at = slot % kPerPage;
    const int32_t x = 1 + (int32_t)(at % 2) * 160, y = kHeaderH + 1 + (int32_t)(at / 2) * 73;
    const bool sel = slot == st->s.slot;
    const bool edit = sel && st->editing;
    const uint16_t acc = st->s.on ? (sel ? kAmber : kCyan) : kDim;
    const uint16_t ink = edit ? kAmber : (st->s.on ? kInk : kDim);
    const float v = value(st, p);

    ui->rect(ui->ctx, x, y, kTileW, kTileH, edit ? kTileEdit : (sel ? kTileSel : kTile));
    if (sel) resona_ui_frame(ui, x, y, kTileW, kTileH, edit ? 3 : 2, kAmber);
    ui->text(ui->ctx, x + 8, y + 8, 2, sel ? kAmber : kDim, kLabel[p]);

    if (choices(p)) {
        char name[16];
        format_value(p, v, name, sizeof name);
        ui->text(ui->ctx, x + 8, y + 34, 3, ink, name);
        return;
    }

    // A ring of dots from 7 to 5 o'clock, lit up to the value.
    const uint32_t lit = 1u + (uint32_t)iround(travel(p, v) * 16.0f);
    const int32_t cx = x + kRingX, cy = y + kRingY;
    const uint32_t dot = sel ? 5u : 4u;
    resona_ui_dots(ui, cx, cy, kRingR, kRingR, -135, 270, 17, 17, dot, kTrack);
    resona_ui_dots(ui, cx, cy, kRingR, kRingR, -135, 270, 17, lit, dot, acc);

    // The value, large, with its unit beside it (smaller when a long value needs the room).
    char buf[16];
    format_value(p, v, buf, sizeof buf);
    const char *unit = kParams[p].unit;
    const int32_t vy = y + 34, wv = resona_ui_text_width(3, buf);
    ui->text(ui->ctx, x + 8, vy, 3, ink, buf);
    if (unit[0]) {
        const uint32_t us = wv + 4 + resona_ui_text_width(2, unit) <= kTextW ? 2u : 1u;
        ui->text(ui->ctx, x + 8 + wv + 4, vy + 21 - 7 * (int32_t)us, us, kDim, unit);
    }
}

void draw_panel(const State *st, const resona_ui *ui)
{
    // Title: the preset's number and name, a star while it is edited, and a chevron as on a
    // drop-down.
    char name[kNameLen + 8];
    numbered_name(st, st->s.sound, name, sizeof name - 1);
    if (edited(st)) {
        uint32_t n = 0;
        while (name[n]) ++n;
        name[n] = '*';
        name[n + 1] = 0;
    }
    ui->text(ui->ctx, 8, 5, 2, kAmber, name);
    draw_chevron(ui, 8 + resona_ui_text_width(2, name) + 7, 10, kAmber);

    const uint32_t page = st->s.slot / kPerPage;
    for (uint32_t pg = 0; pg < kPages; ++pg) {
        ui->rect(ui->ctx, 208 + (int32_t)pg * 10, 9, 6, 6, pg == page ? kAmber : kFaint);
    }
    for (uint32_t i = page * kPerPage; i < (page + 1) * kPerPage && i < P_COUNT; ++i) draw_tile(st, ui, i);
}

// --- List ----------------------------------------------------------------------------------

// The list's rows: a heading before each group, then its items. It scrolls by whole rows.
constexpr int32_t kRowH = 24, kHeadH = 18;
constexpr int32_t kListTop = kHeaderH + 2;
constexpr uint32_t kEntries = kGroups + kItems;

// Entry e of the list: a heading (returns -1 - group) or an item (returns its index).
int32_t entry(uint32_t e)
{
    for (uint32_t g = 0; g < kGroups; ++g) {
        if (e == 0) return -1 - (int32_t)g;
        --e;
        const uint32_t n = kGroupFirst[g + 1] - kGroupFirst[g];
        if (e < n) return (int32_t)(kGroupFirst[g] + e);
        e -= n;
    }
    return 0;
}

uint32_t entry_of(uint32_t m)
{
    uint32_t g = 0;
    while (g + 1 < kGroups && m >= kGroupFirst[g + 1]) ++g;
    return m + g + 1;
}

int32_t entry_h(uint32_t e) { return entry(e) < 0 ? kHeadH : kRowH; }

// The list ends above the bottom line when that line says the pack is missing.
int32_t list_bottom(const State *st) { return st->ready ? kScreenH : kScreenH - 12; }

// Scroll so the highlighted row is in view, with its group's heading when it is the first one.
void scroll_to_cursor(State *st)
{
    const uint32_t ec = entry_of(st->cursor);
    const uint32_t want = entry(ec - 1) < 0 ? ec - 1 : ec;
    if (want < (uint32_t)st->scroll) st->scroll = (int32_t)want;
    for (;;) {
        int32_t y = kListTop;
        for (uint32_t e = (uint32_t)st->scroll; e <= ec; ++e) y += entry_h(e);
        if (y <= list_bottom(st)) break;
        ++st->scroll;
    }
}

void draw_list(const State *st, const resona_ui *ui)
{
    ui->text(ui->ctx, 8, 5, 2, kAmber, "AC SIM");
    int32_t y = kListTop;
    uint32_t e = (uint32_t)st->scroll;
    for (; e < kEntries && y + entry_h(e) <= list_bottom(st); y += entry_h(e), ++e) {
        const int32_t id = entry(e);
        if (id < 0) {
            const char *name = kGroupName[-1 - id];
            const int32_t ty = y + 7;
            ui->text(ui->ctx, 10, ty, 1, kDim, name);
            const int32_t lx = 10 + resona_ui_text_width(1, name) + 6;
            ui->rect(ui->ctx, lx, ty + 3, 300 - lx, 1, kFaint);
            continue;
        }
        const uint32_t m = (uint32_t)id;
        const bool cur = m == st->cursor;
        const bool playing = m == st->s.sound;
        char name[kNameLen + 8];
        if (m == kMidiItem) P->format(name, sizeof name, "MIDI");
        else numbered_name(st, m, name, sizeof name);
        if (cur) {
            ui->rect(ui->ctx, 4, y + 1, 302, kRowH - 2, kTileSel);
            resona_ui_frame(ui, 4, y + 1, 302, kRowH - 2, 2, kAmber);
        }
        // The sound that is playing: a cyan dot.
        if (playing) resona_ui_ellipse_fill(ui, 18, y + kRowH / 2, 4, 4, st->s.on ? kCyan : kDim);
        ui->text(ui->ctx, 32, y + 5, 2, cur ? kAmber : (playing ? kInk : kTrack), name);
    }

    // Scroll bar on the right: where the visible rows sit in the whole list.
    const int32_t h = list_bottom(st) - kListTop;
    const int32_t t0 = kListTop + h * st->scroll / (int32_t)kEntries;
    const int32_t t1 = kListTop + h * (int32_t)e / (int32_t)kEntries;
    ui->rect(ui->ctx, 312, kListTop, 3, h, kFaint);
    ui->rect(ui->ctx, 312, t0, 3, t1 - t0, kAmber);
}

// --- MIDI page -----------------------------------------------------------------------------

void draw_midi(const State *st, const resona_ui *ui)
{
    ui->text(ui->ctx, 8, 5, 2, kAmber, "MIDI");

    // The channel: the one thing to change here.
    const int32_t y = kHeaderH + 1;
    ui->rect(ui->ctx, 1, y, 318, 42, kTileSel);
    resona_ui_frame(ui, 1, y, 318, 42, 2, kAmber);
    ui->text(ui->ctx, 10, y + 15, 2, kAmber, "CHANNEL");
    char buf[8];
    if (st->midi_ch == 0) P->format(buf, sizeof buf, "OMNI");
    else P->format(buf, sizeof buf, "%d", (int)st->midi_ch);
    ui->text(ui->ctx, 110, y + 10, 3, kInk, buf);
    ui->text(ui->ctx, 214, y + 18, 1, kDim, "TURN TO CHANGE");

    // The map, for reference.
    char line[40];
    ui->text(ui->ctx, 10, y + 48, 1, kInk, "PROGRAM 1-8");
    ui->text(ui->ctx, 100, y + 48, 1, kDim, "CHOOSES THE PRESET");
    for (uint32_t k = 0; k < P_COUNT + 2; ++k) {
        const int32_t x = k < 8 ? 10 : 165, yy = y + 60 + (int32_t)(k % 8) * 10;
        P->format(line, sizeof line, "CC%d", (int)(kCcFirst + k));
        ui->text(ui->ctx, x, yy, 1, kInk, line);
        ui->text(ui->ctx, x + 30, yy, 1, kDim,
                 k < P_COUNT ? kLabel[k] : (k == P_COUNT ? "ON/OFF (64+ ON)" : "PRESET 0-7"));
    }
}

// After a save: a popup over the middle of the screen.
void draw_popup(const State *st, const resona_ui *ui)
{
    const uint16_t c = st->save_error ? kRed : kAmber;
    ui->rect(ui->ctx, 24, 38, 272, 98, kBg);
    ui->rect(ui->ctx, 28, 42, 264, 90, kTile);
    resona_ui_frame(ui, 28, 42, 264, 90, 3, c);
    char name[kNameLen + 8];
    numbered_name(st, st->s.sound, name, sizeof name);
    text_center(ui, kScreenW / 2, 58, 2, kInk, name);
    text_center(ui, kScreenW / 2, 88, st->save_error ? 3 : 4, c, st->save_error ? "NOT SAVED" : "SAVED");
}

void draw(State *st)
{
    uint16_t *px;
    uint32_t stride;
    resona_ui *ui = P->screen_begin(&px, &stride);
    if (!ui) return;

    ui->clear(ui->ctx, kBg);
    if (st->screen == kList) draw_list(st, ui);
    else if (st->screen == kMidi) draw_midi(st, ui);
    else draw_panel(st, ui);
    draw_chip(st, ui);
    draw_problem(st, ui);
    if (st->popup_ms) draw_popup(st, ui);
    P->screen_present(0, 0, 0, 0);
    st->dirty = 0;
}

// ---------------------------------------------------------------------------------------------
// Input

void set_led(const State *st)
{
    P->led_set(st->editing && st->screen == kPanel ? RESONA_LED_EDIT
                                                   : (st->s.on ? RESONA_LED_OFF : RESONA_LED_BYPASS));
}

void adjust(State *st, int32_t detents)
{
    const uint32_t p = st->s.slot;
    const float step = kStep[p];
    const float snapped = (float)iround(value(st, p) / step) * step;   // onto the step grid
    value(st, p) = valid(p, snapped + (float)detents * step);
    send_param(st, p);
    if (p == P_PICKUP) save_later();
}

void choose_slot(State *st, int32_t detents)
{
    const int32_t n = (int32_t)st->s.slot + detents;
    st->s.slot = (uint8_t)(n < 0 ? 0 : (n >= (int32_t)P_COUNT ? (int32_t)P_COUNT - 1 : n));
    save_later();
}

void move_cursor(State *st, int32_t detents)
{
    const int32_t n = (int32_t)st->cursor + detents;
    st->cursor = (uint32_t)(n < 0 ? 0 : (n >= (int32_t)kItems ? kItems - 1 : n));
    scroll_to_cursor(st);
}

void open_list(State *st)
{
    st->screen = kList;
    st->editing = 0;
    st->cursor = st->s.sound;
    st->scroll = 0;
    scroll_to_cursor(st);
}

// Play a preset as it is stored. The playing one too: that drops its changes.
void set_sound(State *st, uint32_t m)
{
    if (m >= kSounds) return;
    st->s.sound = (uint8_t)m;
    recall(st);
    send_all(st);
    save_later();
}

// The list's push: a preset opens its panel, MIDI its page. Pushing the playing preset only goes
// back to it, changes and all.
void choose_item(State *st, uint32_t i)
{
    if (i == kMidiItem) {
        st->screen = kMidi;
        return;
    }
    if (i != st->s.sound) set_sound(st, i);
    st->screen = kPanel;
}

void set_channel(State *st, int32_t ch)
{
    ch = ch < 0 ? 0 : (ch > 16 ? 16 : ch);
    if (ch != st->midi_ch && P->setting_set(RESONA_SETTING_MIDI_CHANNEL, ch) == RESONA_OK) st->midi_ch = ch;
}

void change_channel(State *st, int32_t detents) { set_channel(st, st->midi_ch + detents); }

void read_channel(State *st)
{
    int32_t v = 0;
    st->midi_ch = P->setting_get(RESONA_SETTING_MIDI_CHANNEL, &v) == RESONA_OK && v >= 0 && v <= 16 ? v : 0;
}

void set_on(State *st, int on)
{
    if ((st->s.on != 0) == (on != 0)) return;
    st->s.on = on ? 1 : 0;
    route(st);
    save_later();
}

void toggle_bypass(State *st) { set_on(st, !st->s.on); }

// --- Editor (SysEx) ---------------------------------------------------------------------

uint32_t sysex_head(uint8_t *b, uint8_t command)
{
    b[0] = 0xF0;
    for (uint32_t k = 0; k < 3; ++k) b[1 + k] = kSxId[k];
    b[4] = kSxVersion;
    b[5] = command;
    return kSxHead;
}

void send_editor(State *st, const uint8_t *b, uint32_t n)
{
    if (P->midi_send(st->ed_port, b, n) != RESONA_OK) st->ed_active = 0;   // gone: stop sending
}

void send_names(State *st)
{
    uint8_t b[kSxNamesLen];
    uint32_t n = sysex_head(b, kSxNames);
    for (uint32_t m = 0; m < kSounds; ++m) {
        bool end = false;
        for (uint32_t k = 0; k < kNameLen; ++k) {
            end = end || !st->s.name[m][k];
            b[n++] = end ? ' ' : (uint8_t)st->s.name[m][k];
        }
    }
    b[n++] = 0xF7;
    st->ed_names = 0;
    send_editor(st, b, n);
}

void send_state(State *st)
{
    uint8_t b[kSxStateLen];
    uint32_t n = sysex_head(b, kSxState);
    b[n++] = st->s.sound;
    b[n++] = st->s.on;
    b[n++] = (uint8_t)st->midi_ch;
    b[n++] = edited(st) ? 1 : 0;
    for (uint32_t p = 0; p < P_COUNT; ++p) {
        const uint32_t u = (uint32_t)iround((value(st, p) - kParams[p].min) * 100.0f);
        b[n++] = (uint8_t)(u & 0x7F);
        b[n++] = (uint8_t)((u >> 7) & 0x7F);
        b[n++] = (uint8_t)((u >> 14) & 0x7F);
    }
    b[n++] = 0xF7;
    st->ed_pending = 0;
    st->ed_wait_ms = kSxIntervalMs;
    send_editor(st, b, n);
}

void handle_sysex(State *st, uint32_t port, const uint8_t *m, uint32_t len)
{
    if (len < 7 || m[len - 1] != 0xF7 || m[1] != kSxId[0] || m[2] != kSxId[1] || m[3] != kSxId[2] ||
        m[4] != kSxVersion) {
        return;
    }
    const uint8_t *d = m + 6;
    const uint32_t n = len - 7;   // data bytes
    switch (m[5]) {
    case kSxHello:
        st->ed_active = 1;
        st->ed_port = port;
        send_names(st);
        send_state(st);
        return;
    case kSxSet:
        if (n >= 4 && d[0] < P_COUNT) {
            const uint32_t p = d[0];
            const float v = (float)((uint32_t)d[1] | (uint32_t)d[2] << 7 | (uint32_t)d[3] << 14) * 0.01f;
            value(st, p) = valid(p, kParams[p].min + v);
            send_param(st, p);
            if (p == P_PICKUP) save_later();
        }
        break;
    case kSxSound:
        if (n >= 1) set_sound(st, d[0]);
        break;
    case kSxOn:
        if (n >= 1) set_on(st, d[0] != 0);
        break;
    case kSxChannel:
        if (n >= 1) set_channel(st, d[0]);
        break;
    case kSxRename: {
        char name[kNameLen + 1];
        set_name(name, reinterpret_cast<const char *>(d), n);
        if (name[0]) {
            set_name(st->s.name[st->s.sound], name, kNameLen);
            save_later();
        }
        st->ed_names = 1;
        break;
    }
    case kSxSave:
        save_preset(st);
        break;
    default:
        return;
    }
    st->ed_active = 1;
    st->ed_port = port;
    st->ed_pending = 1;   // the answer: the state as it now is
    set_led(st);
    st->dirty = 1;
}

// A MIDI message on our channel: Program Change, or one of our CCs.
void handle_midi(State *st, const uint8_t *m, uint32_t len)
{
    if (len < 2 || m[0] < 0x80 || m[0] >= 0xF0) return;   // channel messages only
    if (st->midi_ch != 0 && (int32_t)(m[0] & 0x0F) + 1 != st->midi_ch) return;
    const uint32_t type = m[0] & 0xF0u;
    if (type == 0xC0) {
        set_sound(st, m[1]);
    } else if (type == 0xB0 && len >= 3) {
        const uint32_t cc = m[1], v = m[2];
        if (cc >= kCcFirst && cc < kCcFirst + P_COUNT) {
            const uint32_t p = cc - kCcFirst;
            const uint32_t count = (uint32_t)kParams[p].max + 1u;      // of a choice
            value(st, p) = choices(p) ? (float)(v * count / 128u) : from_travel(p, (float)v / 127.0f);
            send_param(st, p);
            if (p == P_PICKUP) save_later();
        } else if (cc == kCcOnOff) {
            set_on(st, v >= 64);
        } else if (cc == kCcSound) {
            set_sound(st, v);
        } else {
            return;
        }
    } else {
        return;
    }
    set_led(st);
    st->dirty = 1;
}

void handle_input(State *st, const resona_event &in)
{
    // The first click of a double click acts at once: a save ends editing anyway.
    bool second = false;
    if (in.input == RESONA_INPUT_SELECTOR && in.kind == RESONA_EVENT_CLICK) {
        const uint32_t now = P->millis();
        const uint32_t gap = now - st->click_ms;
        if (st->clicked && gap < kBounceMs) return;
        second = st->click_first && gap <= kDoubleMs;
        st->clicked = 1;
        st->click_ms = now;
        st->click_first = st->screen == kPanel && !second;
    } else {
        st->click_first = 0;    // anything in between: not a double click
    }
    st->popup_ms = 0;   // any input dismisses the popup
    if (in.input == RESONA_INPUT_SELECTOR) {
        if (st->screen == kList) {
            if (in.kind == RESONA_EVENT_TURN) move_cursor(st, in.value);
            else if (in.kind == RESONA_EVENT_CLICK) choose_item(st, st->cursor);
            else if (in.kind == RESONA_EVENT_LONG) st->screen = kPanel;
        } else if (st->screen == kMidi) {
            if (in.kind == RESONA_EVENT_TURN) change_channel(st, in.value);
            else if (in.kind == RESONA_EVENT_CLICK || in.kind == RESONA_EVENT_LONG) st->screen = kList;
        } else {
            if (in.kind == RESONA_EVENT_TURN) {
                if (st->editing) adjust(st, in.value);
                else choose_slot(st, in.value);
            } else if (in.kind == RESONA_EVENT_CLICK && second) {
                st->editing = 0;
                save_preset(st);
            } else if (in.kind == RESONA_EVENT_CLICK) {
                st->editing = !st->editing;
            } else if (in.kind == RESONA_EVENT_LONG) {
                open_list(st);
            }
        }
    } else if (in.input == RESONA_INPUT_CUSTOMIZE) {
        if (in.kind == RESONA_EVENT_CLICK) {
            toggle_bypass(st);
        } else if (in.kind == RESONA_EVENT_TURN) {
            if (st->screen == kList) move_cursor(st, in.value);
            else if (st->screen == kMidi) change_channel(st, in.value);
            else adjust(st, in.value);
        }
    }
    set_led(st);
    st->dirty = 1;
}

// ---------------------------------------------------------------------------------------------
// The App

int init(void *state, const resona_platform *platform)
{
    State *st = static_cast<State *>(state);
    P = platform;
    load(st);
    recall(st);
    // The footswitch acts as it goes down, like a stomp switch.
    P->input_config(RESONA_INPUT_CUSTOMIZE, RESONA_INPUT_PRESS_ON_DOWN);
    P->input_config(RESONA_INPUT_SELECTOR, 0);
    st->screen = kPanel;
    read_channel(st);
    setup_audio(st);
    set_led(st);
    st->dirty = 1;
    return 0;
}

void event(void *state, const resona_app_event *ev)
{
    State *st = static_cast<State *>(state);
    switch (ev->kind) {
    case RESONA_APP_EV_INPUT:
        handle_input(st, ev->u.input);
        break;
    case RESONA_APP_EV_MIDI:
        if (ev->u.midi.len > 0 && ev->u.midi.data[0] == 0xF0) {
            handle_sysex(st, ev->u.midi.port, ev->u.midi.data, ev->u.midi.len);
        } else {
            handle_midi(st, ev->u.midi.data, ev->u.midi.len);
        }
        break;
    case RESONA_APP_EV_TIMER:
        if (ev->u.timer.id == kTimerSave) P->app_store_write(0, &st->s, sizeof st->s);
        break;
    case RESONA_APP_EV_CHANGED:
        // The pack was installed while we run: pick it up.
        if (ev->u.changed.what == RESONA_CHANGED_MODELS && !st->ready) setup_audio(st);
        if (ev->u.changed.what == RESONA_CHANGED_GLOBAL) read_channel(st);
        st->dirty = 1;
        break;
    default:
        break;
    }
}

void frame(void *state, uint32_t ms)
{
    State *st = static_cast<State *>(state);
    if (st->popup_ms) {
        st->popup_ms = st->popup_ms > ms ? st->popup_ms - ms : 0;
        if (st->popup_ms == 0) st->dirty = 1;
    }
    // Anything that redraws the screen may have changed the state: tell the editor, at a
    // bounded rate.
    if (st->dirty && st->ed_active) st->ed_pending = 1;
    st->ed_wait_ms = st->ed_wait_ms > ms ? st->ed_wait_ms - ms : 0;
    if (st->ed_active && st->ed_wait_ms == 0) {
        if (st->ed_names) send_names(st);
        if (st->ed_pending) send_state(st);
    }
    if (st->dirty) draw(st);
}

const resona_app kApp = {
    RESONA_PLATFORM_VERSION, sizeof(resona_app),
    RESONA_APP_ID, RESONA_APP_NAME, RESONA_APP_VERSION, /* from resona.project.json */
    sizeof(State), 0,
    init, event, frame,
};

}  // namespace

extern "C" const resona_app *resona_app_get(void) { return &kApp; }
