# AC Sim: Acoustic Guitar Simulator for RESONA BOX

![AC Sim](dsp/images/cover.png)

AC Sim gives an electric guitar with magnetic pickups a steel-string acoustic sound. It runs on the
LIVTRA RESONA BOX and is made for playing live: clear strums, even notes and few knobs.

It comes in three parts:

- **AC Sim** (`dsp/`), the Sound Module: the sound itself. It works on its own as a preset on the Box.
- **AC Sim App** (`box/`), optional: turns the Box into a dedicated acoustic simulator with eight presets,
  large controls and MIDI. It needs the Sound Module.
- **AC Sim Editor** (`box/controller/`): the App's controls on a computer or phone screen. Open it in Chrome
  or Edge with the Box connected by USB: **https://vardelean.github.io/resona-ac-sim/**
  (add `?demo=1` to try it without a Box).

## Best results: use a low-impedance source

Drive the Box from a guitar with active electronics, from a buffer, clean booster or preamp, or from an
amp's effects loop. Passive pickups plugged straight into the Box lose highs, and those highs are what
makes an acoustic sound clear.

## The sound

The signal passes through these stages, in this order:

1. **Pickup:** reshapes the magnetic pickup towards the clear, quick sound of a piezo bridge pickup.
   PICKUP selects humbucker (HB) or single coil (SC); AIR and PRESENCE set the top end.
2. **Body:** MODEL selects one of three acoustic bodies, WARM, WOODY or BRIGHT, or none. BODY goes from
   thin to full.
3. **Limiter:** LIMIT turns down the loudest strums and picks and leaves quieter notes alone.
4. **Chorus:** speed, depth and mix. Off by default.
5. **Reverb:** a plate or a small room, with decay and mix.

The bodies are filters and short echoes designed for this project. No recorded impulse responses are used.

Every control is explained in [dsp/README.md](dsp/README.md). The App, its presets and its MIDI messages
are in [box/README.md](box/README.md).

## Installing

Install the Sound Module first, then the App if you want it, with LIVTRA Creator Lab. To build them
yourself, see below.

While the App is installed it replaces the Box's usual screens, including presets and the factory chain.
Installing the factory App brings them back.

## Repository structure

```
dsp/      Sound Module (org.vard.ac-sim)
          src/dsp.cpp       the pickup stage, the limiter and the whole chain
          src/body.cpp      the acoustic bodies
          src/chorus.cpp    the chorus
          src/reverb.cpp    the reverb
box/      Box App (org.vard.ac-sim-app)
          src/app.cpp       presets, control panel and MIDI
          controller/       the AC Sim Editor (web and mobile)
LICENSE
```

## Building from source

```sh
cd dsp
resona-lab build .
resona-lab check .
resona-lab pack build .        # -> dsp/build/org-vard-ac-sim.rpk

cd ../box
resona-lab app build .         # -> box/build/org-vard-ac-sim-app.rpk
```

Requires LIVTRA Creator Lab with the Resona SDK 1.0.0 (Platform API 1, RBX1 target).

## License

GPL-3.0. See [LICENSE](LICENSE). Built against the Resona SDK (GPL-3.0).
