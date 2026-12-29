// SPDX-License-Identifier: GPL-3.0-or-later
// params.h: the parameters of AC Sim, in one place.
#ifndef PARAMS_H
#define PARAMS_H

#include <stdint.h>

#include <resona/module.h>

// One name per parameter, in the order of kParams. Keep P_COUNT last.
enum Param : uint32_t {
    P_PICKUP,
    P_LIMIT,
    P_MODEL,
    P_BODY,
    P_PRESENCE,
    P_AIR,
    P_CHO_SPEED,
    P_CHO_DEPTH,
    P_CHO_MIX,
    P_REV_TYPE,
    P_DECAY,
    P_REV_MIX,
    P_LEVEL,
    P_COUNT,
};

// The names of the choices.
constexpr uint32_t kPickups = 2u;
const char *const kPickupNames[kPickups] = {"HB", "SC"};        // humbucker, single coil
constexpr uint32_t kModels = 3u;                                // MODEL 0 is no body
const char *const kModelNames[kModels + 1u] = {"OFF", "WARM", "WOODY", "BRIGHT"};
constexpr uint32_t kVerbs = 2u;
const char *const kVerbNames[kVerbs] = {"PLATE", "ROOM"};

// name (12 characters at most), minimum, maximum, default, unit
const resona_param kParams[P_COUNT] = {
    {"PICKUP", 0.0f, 1.0f, 0.0f, ""},         // a choice: kPickupNames
    {"LIMIT", 0.0f, 100.0f, 50.0f, "%"},
    {"MODEL", 0.0f, 3.0f, 3.0f, ""},          // a choice: kModelNames
    {"BODY", 0.0f, 100.0f, 50.0f, "%"},
    {"PRESENCE", -8.0f, 8.0f, 4.0f, "dB"},
    {"AIR", 0.0f, 100.0f, 60.0f, "%"},
    {"CHO SPEED", 0.1f, 5.0f, 0.6f, "Hz"},
    {"CHO DEPTH", 0.0f, 100.0f, 40.0f, "%"},
    {"CHO MIX", 0.0f, 100.0f, 0.0f, "%"},
    {"REV TYPE", 0.0f, 1.0f, 0.0f, ""},       // a choice: kVerbNames
    {"DECAY", 0.0f, 100.0f, 50.0f, "%"},
    {"REV MIX", 0.0f, 100.0f, 15.0f, "%"},
    {"LEVEL", -24.0f, 12.0f, 0.0f, "dB"},
};

#endif
