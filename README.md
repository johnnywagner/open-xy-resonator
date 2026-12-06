# Resonator

Struck and bowed resonant bodies: skins, strings, bells, glass, bars and bowls.

A synth for the OP-XY, built with the [Open-XY SDK](https://github.com/etcetc000/open-xy) (machine ID `resonator`).
Plain fixed-point C++, four controls, its own drawn screen in greys.

## Controls

| Control | What it does |
| --- | --- |
| body | Fifteen bodies, stepped, from close and clangy to far and pure: gong, gong-drum, drum, kettle, drum-string, string, bell, plate, glass, string-bar, bar, bowl, tube, marimba, tine. Every body's fundamental sits on the note. |
| color | A light on the body's modes: the fundamental at 00, climbing through the overtones to the top mode at 99. |
| texture | A clean, hard strike at 00 (a long ring); towards 99 a bow takes over and holds the modes. |
| warble | Each mode beats against a twin a few hertz away, deeper up to 70, then faster up to 99. |

It starts from a saved sound: the controls' defaults (Shift + M1) and the init preset's amp envelope and volume
(`machine.json` `presetDefaults`, `presets/default.json`).

## Known limits

- Stepped body: one body every few values; the knob doesn't glide between bodies.
- Velocity: the SDK doesn't pass a synth its note velocity yet, so every note plays at velocity 0.8. The machine already defines the optional `note()` hook ([etcetc000/open-xy#361](https://github.com/etcetc000/open-xy/pull/361)) and will follow velocity once the SDK calls it. The OP-XY's own velocity gain still sets the level.
- Level: the voice is rendered at full scale (declared `outputPeakQ31`), not the half scale the SDK suggests, to sit at the level of stock's engines.

## Where the code comes from

The machine is exported from its author's engine source, where the six Synthlab engines (Resonator, Additive, Barcode,
Ether, Twist, Gem) are developed and tested together; `SOURCE.txt` names the commit. `engines/` and `screen/` are copies:
keep any change mechanical, so `tests/` (the engine's golden hashes) still passes, or propose it upstream.

| Path | What it is |
| --- | --- |
| `engine.cpp`, `core.h` | The SDK callbacks around the engine: pitch to note, a seed a note, the velocity hook |
| `engines/` | The engine: fixed-point code and tables |
| `screen/`, `display.*`, `panel.svg.fragment` | The screen |
| `definition.json`, `machine.json`, `presets/` | Controls, resources and the starting sound |
| `tests/sound.cpp` | Golden hashes, and that the machine plays exactly the engine across keys C1 to C7 within its peak |

## Develop

Keep the SDK beside this repository as `../open-xy`, on `staging`.

```sh
python ../open-xy/sdk.py test --machine . --cxx clang++ --host-cxx g++
python ../open-xy/sdk.py preview --machine . --out ../previews/resonator-001
python ../open-xy/tools/serve_harness.py --preview ../previews/resonator-001
```

The workflow in `.github/workflows` runs the same checks on Linux and compiles the native module on Windows, against
the open-xy commit it names (`OPEN_XY_REF`).

## Hardware

[QA.md](QA.md) is the device checklist. The catalog's CPU readout comes from the SDK's
[hardware profiling](https://github.com/etcetc000/open-xy/blob/staging/docs/profiling.md) on the tagged release
commit. Keep firmware and stock content outside this repository.

## Licence

MIT, see [LICENSE](LICENSE).
