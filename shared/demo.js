// SPDX-License-Identifier: GPL-3.0-or-later
// ?demo=1: a pretend AC Sim box in the page, speaking the same SysEx as the real one.
import {CMD, PARAMS, SOUNDS, cleanName, decodeRequest, encodeNames, encodeState, snap} from './protocol.js';

// The factory sounds, in the order of PARAMS without the pickup; as in app.cpp.
const FACTORY = [
  [50, 3, 50, 4, 60, 0.6, 40, 0, 0, 50, 15, 0], [65, 3, 40, 3, 60, 0.6, 40, 0, 0, 35, 12, 1.5],
  [35, 3, 55, 4, 65, 0.6, 40, 0, 0, 75, 22, -0.5], [50, 2, 50, 4, 60, 0.6, 40, 0, 1, 50, 18, -0.5],
  [50, 1, 55, 3, 55, 0.6, 40, 0, 0, 50, 15, -1.5], [50, 3, 50, 4, 60, 0.4, 80, 35, 0, 55, 18, 0.5],
  [50, 3, 50, 3, 60, 0.4, 60, 20, 0, 100, 35, 0], [50, 3, 50, 4, 60, 0.6, 40, 0, 0, 50, 0, 0]];

export function openDemo(onMessage) {
  const sounds = FACTORY.map(f => [0, ...f]), names = [...SOUNDS];
  const box = {sound: 0, on: true, channel: 0, pickup: 0};
  let live = [...sounds[0]];
  const edited = () => live.some((v, p) => p > 0 && v !== sounds[box.sound][p]);
  const answer = bytes => setTimeout(() => onMessage(new Uint8Array(bytes)), 15);
  return {
    transport: 'demo',
    async send(bytes) {
      const r = decodeRequest(bytes);
      if (!r) return;
      const [first] = r.data;
      if (r.cmd === CMD.hello) answer(encodeNames(names));
      else if (r.cmd === CMD.set && PARAMS[first]) {
        if (first === 0) box.pickup = snap(0, r.value);
        else live[first] = snap(first, r.value);
      } else if (r.cmd === CMD.sound && first < SOUNDS.length) {
        box.sound = first;
        live = [...sounds[first]];
      } else if (r.cmd === CMD.save) sounds[box.sound] = [...live];
      else if (r.cmd === CMD.on) box.on = first !== 0;
      else if (r.cmd === CMD.channel) box.channel = Math.min(16, first);
      else if (r.cmd === CMD.rename) {
        names[box.sound] = cleanName(String.fromCharCode(...r.data)) || names[box.sound];
        answer(encodeNames(names));
      }
      answer(encodeState({...box, edited: edited(), values: [box.pickup, ...live.slice(1)]}));
    },
    close() {},
  };
}
