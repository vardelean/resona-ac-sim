# AC Sim

Makes an electric guitar with magnetic pickups sound like a steel-string acoustic guitar: string
clarity like a piezo bridge pickup, a choice of three acoustic bodies, a peak limiter, a gentle
chorus and a light reverb.

The separate **AC Sim** App adds eight presets, MIDI control and a web editor
(https://vardelean.github.io/resona-ac-sim/).

## Best results: use a low-impedance source

**AC Sim sounds best when a low-impedance signal drives the Resona Box.** Passive pickups plugged
straight into the Box lose highs, and those highs are what makes an acoustic sound clear. Use one of these:

- a guitar with active electronics or a built-in preamp;
- a buffer, clean booster or preamp pedal before the Box;
- the effects loop of an amp.

## How to use it

1. Install it on your Resona Box.
2. Select the neck pickup, with the guitar's volume and tone fully up.
3. Set PICKUP (the first knob): HB for humbuckers, SC for single coils.
4. Choose a MODEL and start from the default settings, which suit a neck pickup.
5. Set BODY for a thinner or fuller sound, then AIR for more or less acoustic clarity.
6. If the pick sounds too glassy, turn PRESENCE down first, then AIR.
7. Pick a REV TYPE and set REV MIX to taste, or to 0 % if you use another reverb after AC Sim. The
   default DECAY suits strumming; try it higher for fingerpicking.
8. Add chorus (pages 2 and 3) if you like: start with CHO MIX at about 25 %.

SELECTOR moves between the knobs; click it for the next page. CUSTOMIZE changes the selected knob;
a long press resets it.

## Controls

| Control | What it does |
| --- | --- |
| PICKUP | HB: humbuckers, strong with fewer highs. SC: single coils, weaker and brighter, so it adds level and fewer highs. |
| LIMIT | A soft peak limiter: turns down the loudest strums and picks and leaves quieter notes and decays alone. 0 % is off. |
| MODEL | The acoustic body: OFF, WARM, WOODY or BRIGHT. |
| BODY | 0 % is thin and forward, 50 % is neutral, 100 % is full and round. |
| PRESENCE | Cuts or lifts the piezo sound around 3 kHz. It has less effect at low AIR, and none at 0 %. |
| AIR | From the original pickup (0 %) to the full, airy piezo sound (100 %). |
| CHO SPEED | How fast the chorus moves, 0.1 to 5 Hz. |
| CHO DEPTH | How far the chorus detunes. |
| CHO MIX | How much chorus. 0 % is off, 50 % is equal parts, 100 % is chorus only. The bass always stays direct. |
| REV TYPE | The kind of reverb. PLATE: a light, bright plate. ROOM: a lively small room. |
| DECAY | How long the reverb rings. 50 % is its natural length: about 1.6 s for PLATE, 0.8 s for ROOM. 0 % is less than half of that, 100 % two and a half times. |
| REV MIX | How much reverb. 0 % is off. |
| LEVEL | Output level. |

## Changes

- 1.0.0: Initial release.

## License

GPL-3.0. Source code: https://github.com/vardelean/resona-ac-sim. Built against the Resona SDK (GPL-3.0).
