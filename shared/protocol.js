// SPDX-License-Identifier: GPL-3.0-or-later
// The AC Sim App's editor protocol (SysEx) and what the editor needs to know about the controls.
// Keep in step with ../../src/app.cpp and ../../../dsp/src/params.h.
//
//   F0 7D 41 53 <version> <command> <data...> F7
//   editor -> box: 01 hello | 02 p v0 v1 v2 (set) | 03 s (sound) | 04 b (on) | 05 c (channel)
//                  06 c... (rename the playing sound) | 07 (save it)
//   box -> editor: 10 s on ch edited, then every parameter as v0 v1 v2 ((value - min) x 100, 7 bits each)
//                  11 the names of all sounds, 12 characters each

export const SX_ID = [0x7d, 0x41, 0x53];
export const SX_VERSION = 2;
export const CMD = Object.freeze({
  hello: 0x01, set: 0x02, sound: 0x03, on: 0x04, channel: 0x05, rename: 0x06, save: 0x07, state: 0x10, names: 0x11});

export const NAME_LEN = 12;
export const SOUNDS = ['STAGE', 'STRUMMING', 'FINGERPICK', 'WOODY ROOM', 'WARM', 'CHORUS', 'AMBIENT', 'DRY'];

const percent = (name, def, about) => ({name, min: 0, max: 100, def, unit: '%', decimals: 0, step: 1, wheel: 1, about});
const choice = (name, def, options, about) => ({name, min: 0, max: options.length - 1, def, unit: '', step: 1, options, about});

// The parameters, in the order of params.h. step: a knob's resolution; wheel: one notch of the
// mouse wheel or an arrow key; options: a choice instead of a knob; log: logarithmic travel.
export const PARAMS = [
  choice('Pickup', 0, ['HB', 'SC'], 'HB: humbucker. SC: single coil. Shared by all presets.'),
  percent('Limiter', 50, 'Turns down the loudest peaks'),
  choice('Model', 3, ['Off', 'Warm', 'Woody', 'Bright'], 'The acoustic body'),
  percent('Body', 50, 'Thin at 0, neutral at 50, full at 100'),
  {name: 'Presence', min: -8, max: 8, def: 4, unit: 'dB', decimals: 1, step: 0.5, wheel: 0.5, about: 'Around 3 kHz'},
  percent('Air', 60, 'From the plain pickup to the full acoustic top end'),
  {name: 'Speed', min: 0.1, max: 5, def: 0.6, unit: 'Hz', decimals: 1, step: 0.1, wheel: 0.1, log: true, about: 'Chorus speed'},
  percent('Depth', 40, 'Chorus depth'),
  percent('Mix', 0, 'Chorus amount: 0 is off, 50 equal parts, 100 chorus only'),
  choice('Type', 0, ['Plate', 'Room'], 'The reverb'),
  percent('Decay', 50, 'Reverb length: 50 is its natural time'),
  percent('Mix', 15, 'Reverb amount: 0 is off'),
  {name: 'Level', min: -24, max: 12, def: 0, unit: 'dB', decimals: 1, step: 0.5, wheel: 0.5, about: 'Output level of this preset'},
];

// How the editor groups them.
export const GROUPS = [
  {name: 'Guitar', params: [0, 1]},
  {name: 'Acoustic body', params: [2, 3, 4, 5]},
  {name: 'Chorus', params: [6, 7, 8]},
  {name: 'Reverb', params: [9, 10, 11]},
  {name: 'Output', params: [12]},
];

const frame = (cmd, data = []) => [0xf0, ...SX_ID, SX_VERSION, cmd, ...data, 0xf7];
const pack = (p, v) => {
  const u = Math.max(0, Math.round((v - PARAMS[p].min) * 100));
  return [u & 0x7f, (u >> 7) & 0x7f, (u >> 14) & 0x7f];
};
const unpack = (p, b, o) => PARAMS[p].min + (b[o] | (b[o + 1] << 7) | (b[o + 2] << 14)) / 100;

// Names as the box keeps them: capitals, plain ASCII, 12 characters.
export const cleanName = s => s.toUpperCase().replace(/[^ -~]/g, '').slice(0, NAME_LEN).trim();
const codes = s => Array.from(s, c => c.charCodeAt(0) & 0x7f);

export const encodeHello = () => frame(CMD.hello);
export const encodeSet = (p, value) => frame(CMD.set, [p, ...pack(p, value)]);
export const encodeSound = s => frame(CMD.sound, [s & 0x7f]);
export const encodeOn = on => frame(CMD.on, [on ? 1 : 0]);
export const encodeChannel = ch => frame(CMD.channel, [Math.max(0, Math.min(16, ch))]);
export const encodeRename = name => frame(CMD.rename, codes(cleanName(name)));
export const encodeSave = () => frame(CMD.save);
export const encodeState = s =>
  frame(CMD.state, [s.sound, s.on ? 1 : 0, s.channel, s.edited ? 1 : 0, ...PARAMS.flatMap((_, p) => pack(p, s.values[p]))]);
export const encodeNames = names => frame(CMD.names, names.flatMap(n => codes(n.padEnd(NAME_LEN).slice(0, NAME_LEN))));

const isOurs = b => b.length >= 7 && b[0] === 0xf0 && b[b.length - 1] === 0xf7 &&
  SX_ID.every((v, i) => b[1 + i] === v) && b[4] === SX_VERSION;

// A message from the box: {state} or {names}, or null for anything else.
export function decodeAnswer(b) {
  if (!isOurs(b)) return null;
  if (b[5] === CMD.state && b.length >= 11 + 3 * PARAMS.length) {
    return {state: {sound: b[6], on: b[7] !== 0, channel: b[8], edited: b[9] !== 0,
      values: PARAMS.map((_, p) => unpack(p, b, 10 + 3 * p))}};
  }
  if (b[5] === CMD.names && b.length >= 7 + SOUNDS.length * NAME_LEN) {
    return {names: SOUNDS.map((_, i) =>
      String.fromCharCode(...b.slice(6 + i * NAME_LEN, 6 + (i + 1) * NAME_LEN)).trimEnd())};
  }
  return null;
}

// A message to the box, for the demo: {cmd, data}, or null.
export function decodeRequest(b) {
  if (!isOurs(b)) return null;
  const data = Array.from(b.slice(6, b.length - 1));
  return {cmd: b[5], data, value: b[5] === CMD.set && PARAMS[data[0]] ? unpack(data[0], data, 1) : 0};
}

// A value on its control's grid and within its range.
export function snap(p, v) {
  const d = PARAMS[p];
  const n = Math.round(v / d.step) * d.step;
  return Number(Math.max(d.min, Math.min(d.max, n)).toFixed(2));
}

// Knob travel 0..1 <-> value, and the value as text.
export function toTravel(p, v) {
  const d = PARAMS[p];
  const t = d.log ? Math.log(v / d.min) / Math.log(d.max / d.min) : (v - d.min) / (d.max - d.min);
  return Math.max(0, Math.min(1, t));
}
export function fromTravel(p, t) {
  const d = PARAMS[p];
  t = Math.max(0, Math.min(1, t));
  return snap(p, d.log ? d.min * Math.pow(d.max / d.min, t) : d.min + t * (d.max - d.min));
}
export const formatValue = (p, v) => PARAMS[p].options ? PARAMS[p].options[v] : v.toFixed(PARAMS[p].decimals);
