// SPDX-License-Identifier: GPL-3.0-or-later
// What the editor knows about the box. The box's messages are the truth; local changes show at
// once and are sent at most every SEND_MS, the latest value per control.
import {PARAMS, SOUNDS, cleanName, decodeAnswer, encodeChannel, encodeHello, encodeOn, encodeRename, encodeSave, encodeSet,
  encodeSound} from './protocol.js';

const SEND_MS = 25;
const HELLO_TIMEOUT_MS = 3000;

export class EditorState extends EventTarget {
  connected = false;
  ready = false;          // the box has answered with its state
  transport = null;
  sound = 0;
  on = true;
  channel = 0;
  edited = false;         // the playing sound has changes that are not saved
  names = [...SOUNDS];
  values = PARAMS.map(d => d.def);
  held = new Set();       // controls being dragged: the box's echo does not move them
  #queue = new Map();
  #timer = null;
  #hello = null;

  #changed() { this.dispatchEvent(new Event('change')); }

  receive(bytes) {
    const m = decodeAnswer(bytes);
    if (!m) return;
    if (m.names) this.names = m.names;
    if (m.state) {
      const {sound, on, channel, edited, values} = m.state;
      Object.assign(this, {sound, on, channel, edited});
      values.forEach((v, p) => { if (!this.held.has(p) && !this.#queue.has(p)) this.values[p] = v; });
      this.ready = true;
      this.#hello?.resolve();
      this.#hello = null;
    }
    this.#changed();
  }

  // Say hello and wait for the box's first state.
  async attach(transport) {
    this.transport = transport;
    this.connected = true;
    const answered = new Promise((resolve, reject) => {
      const timer = setTimeout(() => {
        this.#hello = null;
        reject(Error('The Box did not answer. Install the latest AC Sim App on it.'));
      }, HELLO_TIMEOUT_MS);
      this.#hello = {resolve: () => { clearTimeout(timer); resolve(); }};
    });
    await this.#send(encodeHello());
    return answered;
  }

  async #send(bytes) {
    if (!this.connected || !this.transport) return;
    try {
      await this.transport.send(bytes);
    } catch (e) {
      this.dispatchEvent(new CustomEvent('error', {detail: e}));
    }
  }

  #flush() {
    clearTimeout(this.#timer);
    this.#timer = null;
    for (const [p, v] of this.#queue) this.#send(encodeSet(p, v));
    this.#queue.clear();
  }

  setValue(p, v) {
    if (v === this.values[p]) return;
    this.values[p] = v;
    this.#queue.set(p, v);
    if (!this.#timer) this.#timer = setTimeout(() => this.#flush(), SEND_MS);
    this.#changed();
  }

  setSound(s) {
    if (s === this.sound) return;
    this.#flush();        // what is still waiting belongs to the sound we are leaving
    this.sound = s;
    this.#send(encodeSound(s));
    this.#changed();
  }

  rename(name) {
    const clean = cleanName(name);
    if (clean && clean !== this.names[this.sound]) {
      this.names[this.sound] = clean;
      this.#send(encodeRename(clean));
    }
    this.#changed();
  }

  save() {
    this.#flush();
    this.#send(encodeSave());
  }

  setOn(on) {
    this.on = on;
    this.#send(encodeOn(on));
    this.#changed();
  }

  setChannel(ch) {
    this.channel = ch;
    this.#send(encodeChannel(ch));
    this.#changed();
  }

  disconnect() {
    clearTimeout(this.#timer);
    this.#timer = null;
    this.#queue.clear();
    this.connected = false;
    this.ready = false;
    this.transport = null;
    this.#changed();
  }
}
