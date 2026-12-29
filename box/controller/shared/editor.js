// SPDX-License-Identifier: GPL-3.0-or-later
// The AC Sim editor: sounds, knobs and switches, on/off and MIDI channel. Used by both
// the web and the mobile page; the layout follows the screen width.
import {EditorState} from './state.js';
import {openDevice} from './device.js';
import {target} from './target.js';
import {GROUPS, NAME_LEN, PARAMS, SOUNDS, formatValue, fromTravel, snap, toTravel} from './protocol.js';

const SVG = 'http://www.w3.org/2000/svg';
const START = -135, SWEEP = 270;   // the knob's travel, degrees from 12 o'clock

function el(tag, cls, text) {
  const e = document.createElement(tag);
  if (cls) e.className = cls;
  if (text != null) e.textContent = text;
  return e;
}

function svg(tag, attrs) {
  const e = document.createElementNS(SVG, tag);
  for (const [k, v] of Object.entries(attrs)) e.setAttribute(k, v);
  return e;
}

function polar(deg, r) {
  const a = (deg - 90) * Math.PI / 180;
  return [50 + r * Math.cos(a), 50 + r * Math.sin(a)];
}

function arcPath(r) {
  const [x0, y0] = polar(START, r), [x1, y1] = polar(START + SWEEP, r);
  return `M ${x0.toFixed(2)} ${y0.toFixed(2)} A ${r} ${r} 0 1 1 ${x1.toFixed(2)} ${y1.toFixed(2)}`;
}

class Knob {
  constructor(state, p) {
    this.state = state;
    this.p = p;
    const d = PARAMS[p];
    this.root = el('div', 'knob');
    this.root.tabIndex = 0;
    this.root.title = `${d.about}. Double-click for the default.`;
    this.root.setAttribute('role', 'slider');
    this.root.setAttribute('aria-label', d.about);
    this.root.setAttribute('aria-valuemin', d.min);
    this.root.setAttribute('aria-valuemax', d.max);
    const s = svg('svg', {viewBox: '0 0 100 100', 'aria-hidden': 'true'});
    s.append(svg('path', {d: arcPath(40), class: 'knob-track', pathLength: 100}));
    this.arc = svg('path', {d: arcPath(40), class: 'knob-arc', pathLength: 100});
    s.append(this.arc);
    s.append(svg('circle', {cx: 50, cy: 50, r: 29, class: 'knob-cap'}));
    this.pointer = svg('line', {x1: 50, y1: 30, x2: 50, y2: 23, class: 'knob-pointer'});
    s.append(this.pointer);
    this.num = el('span', 'knob-num');
    const value = el('div', 'knob-value');
    value.append(this.num, el('span', 'knob-unit', d.unit));
    const face = el('div', 'knob-face');
    face.append(s, value);
    this.root.append(face, el('div', 'knob-label', d.name));
    this.#bind();
  }

  #nudge(steps) {
    this.state.setValue(this.p, snap(this.p, this.state.values[this.p] + steps * PARAMS[this.p].wheel));
  }

  #bind() {
    const {root, state, p} = this;
    let startY = 0, startT = 0, id = null;
    root.addEventListener('pointerdown', e => {
      if (!state.ready) return;
      id = e.pointerId;
      root.setPointerCapture(id);
      startY = e.clientY;
      startT = toTravel(p, state.values[p]);
      state.held.add(p);
      root.classList.add('active');
      root.focus({preventScroll: true});
      e.preventDefault();
    });
    root.addEventListener('pointermove', e => {
      if (e.pointerId !== id) return;
      const range = e.shiftKey ? 1200 : 220;   // pixels for the whole travel (Shift: fine)
      state.setValue(p, fromTravel(p, startT + (startY - e.clientY) / range));
    });
    const end = e => {
      if (e.pointerId !== id) return;
      id = null;
      state.held.delete(p);
      root.classList.remove('active');
    };
    root.addEventListener('pointerup', end);
    root.addEventListener('pointercancel', end);
    root.addEventListener('dblclick', () => state.ready && state.setValue(p, PARAMS[p].def));
    root.addEventListener('wheel', e => {
      if (!state.ready) return;
      e.preventDefault();
      this.#nudge(e.deltaY < 0 ? 1 : -1);
    }, {passive: false});
    root.addEventListener('keydown', e => {
      const steps = {ArrowUp: 1, ArrowRight: 1, ArrowDown: -1, ArrowLeft: -1, PageUp: 10, PageDown: -10}[e.key];
      if (!steps || !state.ready) return;
      e.preventDefault();
      this.#nudge(steps);
    });
  }

  render() {
    const {p} = this, v = this.state.values[p], t = toTravel(p, v), text = formatValue(p, v);
    this.num.textContent = text;
    this.arc.style.strokeDasharray = `${(t * 100).toFixed(2)} 200`;
    this.arc.style.visibility = t > 0 ? 'visible' : 'hidden';
    this.pointer.setAttribute('transform', `rotate(${(START + SWEEP * t).toFixed(1)} 50 50)`);
    this.root.setAttribute('aria-valuenow', v);
    this.root.setAttribute('aria-valuetext', `${text} ${PARAMS[p].unit}`.trim());
  }
}

// A choice: one button per option.
class Switch {
  constructor(state, p) {
    this.state = state;
    this.p = p;
    const d = PARAMS[p];
    this.root = el('div', 'switch');
    this.root.title = d.about;
    const row = el('div', 'switch-row');
    row.setAttribute('role', 'group');
    row.setAttribute('aria-label', d.about);
    this.buttons = d.options.map((name, v) => {
      const b = el('button', 'switch-option', name);
      b.type = 'button';
      b.addEventListener('click', () => state.setValue(p, v));
      row.append(b);
      return b;
    });
    this.root.append(row, el('div', 'knob-label', d.name));
  }

  render() {
    this.buttons.forEach((b, v) => {
      const chosen = v === this.state.values[this.p];
      b.classList.toggle('selected', chosen);
      b.setAttribute('aria-pressed', String(chosen));
      b.disabled = !this.state.ready;
    });
  }
}

export function mountEditor(root) {
  const state = new EditorState();
  const demo = new URLSearchParams(location.search).get('demo') === '1';

  // Header: logo, name, connection.
  const top = el('header', 'ac-top');
  const logo = el('img', 'ac-logo');
  logo.src = '../assets/icon.png';
  logo.alt = '';
  const brand = el('div', 'ac-brand');
  brand.append(el('h1', null, 'AC Sim'), el('span', 'ac-sub', 'Acoustic guitar editor'));
  const conn = el('div', 'ac-conn');
  const status = el('span', 'ac-status', 'Not connected');
  status.setAttribute('role', 'status');
  const connect = el('button', 'ac-button', 'Connect');
  connect.type = 'button';
  conn.append(status, connect);
  top.append(logo, brand, conn);

  // Sound selector, numbered as Program Change counts them.
  const sounds = el('section', 'ac-sounds');
  sounds.setAttribute('aria-label', 'Preset');
  const chips = SOUNDS.map((_, i) => {
    const b = el('button', 'ac-chip');
    b.type = 'button';
    const name = el('span');
    b.append(el('span', 'ac-chip-number', String(i + 1)), name);
    b.addEventListener('click', () => state.setSound(i));
    sounds.append(b);
    return {button: b, name};
  });

  // The panel: the sound's name (editable), on/off, and the controls by group.
  const panel = el('section', 'ac-panel');
  const head = el('div', 'ac-panel-head');
  const title = el('input', 'ac-title');
  title.maxLength = NAME_LEN;
  title.spellcheck = false;
  title.autocomplete = 'off';
  title.title = 'Click to rename this preset';
  title.setAttribute('aria-label', 'Name of this preset');
  title.addEventListener('keydown', e => {
    if (e.key === 'Escape') title.value = state.names[state.sound];
    if (e.key === 'Enter' || e.key === 'Escape') title.blur();
  });
  title.addEventListener('blur', () => state.ready && state.rename(title.value));
  const bypass = el('button', 'ac-bypass', 'On');
  bypass.type = 'button';
  bypass.addEventListener('click', () => state.setOn(!state.on));
  const save = el('button', 'ac-button ac-save', 'Save');
  save.type = 'button';
  save.addEventListener('click', () => state.save());
  const actions = el('div', 'ac-actions');
  actions.append(save, bypass);
  head.append(title, actions);
  const groups = el('div', 'ac-groups');
  const controls = [];
  for (const g of GROUPS) {
    const card = el('section', g.params.length > 3 ? 'ac-group wide' : 'ac-group');
    card.style.setProperty('--size', g.params.length);
    const row = el('div', 'ac-controls');
    for (const p of g.params) {
      const c = PARAMS[p].options ? new Switch(state, p) : new Knob(state, p);
      controls.push(c);
      row.append(c.root);
    }
    card.append(el('h2', null, g.name), row);
    groups.append(card);
  }
  panel.append(head, groups);

  // Footer: MIDI channel and a note.
  const foot = el('footer', 'ac-foot');
  const chLabel = el('label', 'ac-channel', 'MIDI channel ');
  const ch = el('select');
  ch.append(new Option('Omni', '0'));
  for (let c = 1; c <= 16; ++c) ch.append(new Option(String(c), String(c)));
  ch.addEventListener('change', () => state.setChannel(Number(ch.value)));
  chLabel.append(ch);
  foot.append(chLabel, el('span', 'ac-note', 'Changes are heard at once. Save keeps them; choosing another preset drops them.'));

  root.append(top, sounds, panel, foot);

  function render() {
    const ready = state.ready;
    root.classList.toggle('offline', !ready);
    root.classList.toggle('bypassed', ready && !state.on);
    chips.forEach(({button, name}, i) => {
      const chosen = i === state.sound;
      name.textContent = state.names[i] + (chosen && state.edited ? ' *' : '');
      button.classList.toggle('selected', chosen);
      button.setAttribute('aria-pressed', String(chosen));
      button.disabled = !ready;
    });
    if (document.activeElement !== title) title.value = state.names[state.sound];
    title.disabled = !ready;
    save.disabled = !ready || !state.edited;
    save.textContent = state.edited ? 'Save changes' : 'Saved';
    bypass.textContent = state.on ? 'On' : 'Bypass';
    bypass.classList.toggle('off', !state.on);
    bypass.disabled = !ready;
    bypass.setAttribute('aria-pressed', String(state.on));
    controls.forEach(c => c.render());
    ch.value = String(state.channel);
    ch.disabled = !ready;
  }
  state.addEventListener('change', render);
  state.addEventListener('error', e => { status.textContent = e.detail.message; });
  render();

  let opening = false, device = null;
  async function open() {
    if (opening || state.connected) return;
    opening = true;
    connect.disabled = true;
    status.textContent = 'Connecting…';
    try {
      device = await openDevice(target, b => state.receive(b), () => {
        state.disconnect();
        status.textContent = 'Disconnected';
        connect.hidden = !!window.CreatorHost;
      });
      await state.attach(device);
      status.textContent = device.transport === 'demo' ? 'Demo' : 'Connected';
      connect.hidden = true;
    } catch (e) {
      device?.close();
      state.disconnect();
      status.textContent = e.message;
    } finally {
      opening = false;
      connect.disabled = false;
    }
  }
  connect.addEventListener('click', open);

  if (window.CreatorHost) {
    // The companion app connects the Box; follow it.
    connect.hidden = true;
    window.addEventListener('creatorstatechange', e => {
      if (e.detail.connected) open();
      else { device?.close(); state.disconnect(); status.textContent = 'Connect your Box in the companion app.'; }
    });
    window.creator.connection().then(s => { if (s.connected) open(); });
  }
  if (demo) open();
}
