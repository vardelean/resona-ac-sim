# AC Sim

Turns the Resona Box into a dedicated acoustic guitar simulator for electric guitars. Pick one of
eight presets, adjust it with large controls, and save what you like. Over MIDI, Program
Change picks the preset and CCs set the controls, and the **AC Sim Editor** shows everything on a
computer or phone screen.

**Open the editor: https://vardelean.github.io/resona-ac-sim/** (add `?demo=1` to the address to try it
without a Box).

## Best results: use a low-impedance source

AC Sim sounds best from a guitar with active electronics, or with a buffer, clean booster or preamp
before the Box, or in an amp's effects loop. Passive pickups plugged straight into the Box lose highs.

## The presets

| No. | Preset | Starting point |
| --- | --- | --- |
| 1 | STAGE | The all-round sound: BRIGHT body, a little plate reverb |
| 2 | STRUMMING | Leaner body, firmer limiter, short reverb |
| 3 | FINGERPICK | Fuller body, more air, longer reverb |
| 4 | WOODY ROOM | WOODY body in a small room |
| 5 | WARM | WARM body, softer top |
| 6 | CHORUS | Slow, deep chorus |
| 7 | AMBIENT | Long reverb with a touch of chorus |
| 8 | DRY | No reverb, for use with your own |

They are only starting points: change and save them as you like, and rename them in the editor.

## How to use it

1. Install the **AC Sim** effect pack (`org.vard.ac-sim`, 1.0.0 or later) on your Box first. This App
   plays it. Without it the guitar plays dry and the screen says **NO PACK**.
2. Install this App. The Box starts in it, on the preset you used last.
3. Set **PICKUP** to HB (humbucker) or SC (single coil). It belongs to your guitar, so all presets share it.
4. **Choose a preset:** hold the top encoder (SELECTOR) to open the list, turn it, and push to choose.
5. **Adjust it:** turn the top encoder to pick a control. Push it, turn it to change the value, then push
   it again. Or turn the footswitch encoder: it changes the chosen control straight away.
6. **Save it:** a star after the preset's name, as in `1 STAGE*`, means it has changes that are not saved.
   Double-click the top encoder on the control panel to save it (the second click within about a third of a
   second). **SAVED** appears for two seconds.
7. Press the footswitch to switch the effect on or off.

This App replaces the Box's usual screens. While it is installed there is no preset browsing, no
settings pages and no factory chain. Installing another App, such as the factory App, brings them back.

A change is heard at once, but the preset itself stays as it was until you save. Choosing another preset,
or sending its Program Change again, drops unsaved changes; so does switching the Box off. PICKUP, on/off,
preset names and the preset you used last are saved automatically. USB and Bluetooth audio still play through to the output.

## Controls

| Control | Preset list | Control panel |
| --- | --- | --- |
| SELECTOR (top) turn | Move through the list | Pick a control; going past the fourth moves to the next page. While editing, change the value |
| SELECTOR push | Choose the highlighted preset | Start or finish editing the chosen control |
| SELECTOR double-click | | Save the preset |
| SELECTOR hold | Back to the panel | Open the preset list |
| Footswitch (ENC2) press | Effect on / off | Effect on / off |
| Footswitch (ENC2) turn | Move through the list | Change the chosen control |

| On screen | What it does | CC |
| --- | --- | --- |
| PICKUP | HB: humbucker. SC: single coil | 14 |
| LIMITER | Turns down the loudest strums and picks. 0 % is off | 15 |
| MODEL | The acoustic body: OFF, WARM, WOODY or BRIGHT | 16 |
| BODY | Thin at 0 %, neutral at 50 %, full at 100 % | 17 |
| PRESENCE | Cuts or lifts the sound around 3 kHz | 18 |
| AIR | From the plain pickup (0 %) to the full, airy acoustic top end (100 %) | 19 |
| CHORUS SPEED | 0.1 to 5 Hz | 20 |
| CHORUS DEPTH | How far the chorus detunes | 21 |
| CHORUS MIX | 0 % is off, 50 % is equal parts, 100 % is chorus only | 22 |
| REVERB TYPE | PLATE or ROOM | 23 |
| REVERB DECAY | How long the reverb rings; 50 % is its natural time | 24 |
| REVERB MIX | How much reverb. 0 % is off | 25 |
| LEVEL | Output level of this preset | 26 |

The status box at the top right shows **ON**, **BYPASS** or **NO PACK**.

## MIDI

The App listens on USB MIDI, Bluetooth MIDI and the MIDI jack (where your Box has one), on the Box's MIDI
channel. Set the channel (OMNI or 1–16) on the **MIDI** page at the end of the preset list.

| Message | What it does |
| --- | --- |
| Program Change 1–8 | Chooses the preset, in list order. If your controller counts from 0, Program 0 is the first preset |
| CC 14–26 | The controls, as in the table above. Values 0–127 cover each control's whole range |
| CC 27 | Effect on / off: 64–127 on, 0–63 bypass |
| CC 28 | Chooses the preset by value, 0–7 |

A control changed over MIDI is not saved until you save the preset, just as if you had turned the knob.

## Editor

**https://vardelean.github.io/resona-ac-sim/**

The AC Sim Editor shows the whole pedal: the presets as buttons, the controls as large knobs, on/off and
the MIDI channel. It follows the Box both ways. Click a preset's name to rename it (up to 12
characters), and **Save changes** to store it.

- **Computer:** connect the Box by USB and open the editor in Chrome or Edge. Click **Connect** and allow
  MIDI access. Close Resona Lab and other programs that use the Box's MIDI port first.
- **Phone:** open the editor in the companion app and connect the Box over Bluetooth there.

Drag a knob up or down (hold Shift for fine steps), or use the mouse wheel or arrow keys. Double-click a
knob for its default.

## Changes

- 1.0.0: Initial release.

## License

GPL-3.0. Source code: https://github.com/vardelean/resona-ac-sim. Built against the Resona SDK (GPL-3.0).
