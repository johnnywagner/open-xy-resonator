# Resonator, eco: the lean engine

`resonator_eco.h` + `resonator_eco.c`: the Resonator engine with only eco mode in it, for low-spec hardware (the OP-XY first). It is C99, single precision, with no allocation and no dependencies beyond `<math.h>`, and it compiles as C or C++.

It sounds the same, sample for sample, as the OP-XY build (`../opxy/resonator_xy.c`) with eco on (`tests/match.c`). It has none of that build's reference paths, eco switch or cost counting. The full-quality engine is `../c/resonator.c`; its README covers the controls, the design and how it was checked, all of which hold here except for the changes below.

## API

```c
#include "resonator_eco.h"
static eco_engine e;                      // ~270 KB as floats (the body grid and the Shimmer tables): static or heap
eco_init(&e, 48000.0f);                   // any sample rate; call again if it changes
eco_set(&e, ECO_TYPE, 0.5f);              // controls are 0..1 (ECO_MODES: 1..32)
eco_note_on(&e, 60, 0.8f);                // MIDI note 0..127, velocity 0..1 (0 = note-off)
eco_note_off(&e, 60);
eco_process(&e, out, frames);             // mono float, overwrites out[], any frame count
eco_all_off(&e);                          // silence at once
```

Same controls and defaults as the reference: Type, Bloom, Tune, Shimmer, Ripple, Spin, Whoop, Scan, Attack, Decay, Sustain, Release, Modes, Root. One thread; events take effect at the next 64-sample block; the sound is the same at any host buffer size. There is no limiter: keep each voice's peaks in range in the host.

## What differs from the reference

| Part | Here | Sound |
|---|---|---|
| Bodies | Read from a Type × Bloom grid (21 × 17 points) worked out when Modes changes, between the 4 nearest points | pitches ~1 cent off on average, 11 at worst |
| Scan crossfades | A crossfade for Scan alone copies the ringing body (new spotlight levels only) and runs one oscillator per mode for both bodies | same |
| Shimmer | From wavetables (one cycle of the PAF at 29 centres, 512 points); only on the newest 2 voices | −27 dB from the PAF; older chord notes lose theirs |
| Mode budget | At most 48 modes ringing across all voices; the quietest fade out over a block | quiet modes lost |
| 16-bit modes | Modes from 700 Hz to sr/6 in 16-bit block floating point, emulated exactly | ~1 cent, noise far below |
| Tables | Ripple's and Spin's shapes, the strike pulse and its noise from tables | the noise is other random numbers |
| Silence | Modes stop at −90 dB; a voice with nothing left to sound ends | inaudible |

Estimated OP-XY cost per voice at the defaults: about 2.5% for one note against 4.8% for the reference (the estimates and their limits are in `../opxy/README.md`).

## Porting

Read `../opxy/README.md`, "Porting notes", first: Shimmer on the newest 2 voices and the mode budget look across all voices; the 16-bit modes save only when two are interleaved on the hardware; the grid rebuild on a Modes change is heavy and belongs outside the audio callback; the log/exp calls (grid lookup, Scan's sweep follow and copy) need tables where there is no maths library. `../opxy/OPXY_CONSTRAINTS.md` is what the OP-XY allows.

## Tests

Run from `tests/`:

    cc -O2 -I.. fuzz.c ../resonator_eco.c -lm -o fuzz && ./fuzz
    cc -O2 -I.. -I../../opxy match.c ../resonator_eco.c ../../opxy/resonator_xy.c -lm -o match && ./match

- `fuzz.c`: random notes, knobs, mode counts and buffer sizes at 22.05–192 kHz (no non-finite samples; clean under AddressSanitizer and UndefinedBehaviorSanitizer), then one scene at buffer sizes 1, 37, 64, 128 and 500 (identical).
- `match.c`: against the OP-XY build with eco on, 12 random scenes at 22.05–96 kHz (−300 dB: identical).
