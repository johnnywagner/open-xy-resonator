# Resonator: portable C engine

The final Resonator sound as one small C99 library: `resonator.h` + `resonator.c` (about 880 lines).
- **No dependencies:** nothing beyond `<math.h>`.
- **No allocation:** one `res_engine` struct of about 54 KB.
- **Single precision**, and it compiles as C or C++.

It is a port of only what the mockup actually uses with its final settings. Everything else was removed (see "What was left out" below).

For low-spec hardware (the OP-XY first) there is a lean **eco** engine, `../eco/resonator_eco.{h,c}`: this engine with cheaper bodies, Scan crossfades, Shimmer and motion, and nothing else in it. `../opxy/` holds a build with both in one file and an eco switch, for comparing them and estimating the OP-XY cost.

## Why C

C99 is the one format every target can take as it is:
- plugin frameworks: JUCE, iPlug2, DPF (VST3/AU/CLAP/LV2);
- VCV Rack;
- Daisy/Electrosmith, Organelle, Bela;
- the web, through Emscripten/WebAssembly;
- the OP-XY SDK's C++, through a fixed-point pass (notes below).

The engine has no threads, no file I/O and no platform code, so each port only writes the wrapper: knobs in, notes in, audio out.

## API

```c
#include "resonator.h"
static res_engine e;                      // ~54 KB; static, global or heap
res_init(&e, 48000.0f);                   // any sample rate; call again if it changes
res_set(&e, RES_TYPE, 0.5f);              // controls are 0..1 (RES_MODES: 1..32)
res_note_on(&e, 60, 0.8f);                // MIDI note 0..127, velocity 0..1 (0 = note-off)
res_note_off(&e, 60);
res_process(&e, out, frames);             // mono float, overwrites out[], any frame count
res_all_off(&e);                          // silence at once (panic)
```

- **One thread.** Call everything from the audio thread, or queue the calls yourself.
- **Events take effect at the next 64-sample block** (1.3 ms at 48 kHz). Inside a block the engine renders in fixed blocks behind a small buffer, so the sound is bit-identical whatever buffer size the host uses (tested at 1, 17, 64 and 1000).
- **The output is mono.** Copy it to both channels for stereo.
- **Level:** a single note peaks around -10 to -15 dBFS at the defaults. There is no limiter: the host keeps the peaks in range. Worst cases measured: one note at +6.8 dBFS (Type 99, 32 modes, Shimmer 99, low note, full velocity); an 8-note chord at the defaults about 0 dBFS; 8 low notes, 32 modes, Shimmer 99 about +15 dBFS.

## Controls

| # | Control | 0 .. 1 | Default |
|---|---|---|---|
| 1 | Type | one body sweeping continuously: gong (0) · drum (.32) · string (.54) · bar (.76) · marimba (.90) · tine (.99) | 0.50 |
| 2 | Bloom | tight knot · natural (.5) · bright cloud (spread and warp in one) | 0.50 |
| 3 | Tune | free · sour caught · fifths · fifths & octaves · octaves (a detent at each of 0, .25, .5, .75, 1) | 0.50 |
| 4 | Shimmer | a formant over the note's harmonics, plus a brighter, harder strike | 0.50 |
| 5 | Ripple | loudness running up through the overtones, 1.5 .. 7 rounds/s, front-loaded | 0 |
| 6 | Spin | the sound pulses, 2 .. 16 Hz, overtones out of step, front-loaded | 0 |
| 7 | Whoop | pitch steps onto the note through fifths and octaves (1 to 4 steps, a detent on each; turning between two counts morphs one into the next): below .5 from below, above .5 from above | 0.50 |
| 8 | Scan | 0 .. .5 a spotlight held from the fundamental to the top; .5 .. 1 it sweeps down each note, faster toward 1 (about 9 s at .51 to 15 ms at .99) | 0.50 |
| | Attack | 0.5 ms .. 2 s | 0 |
| | Decay | 20 ms .. 10 s, to the sustain level | 0.75 |
| | Sustain | level | 1.0 |
| | Release | 20 ms .. 10 s | 0.72 |
| | Modes | 1 .. 32 overtones per body | 4 |
| | Root | the fundamental's level: 0 off .. 1 exactly as designed (the reference). Squared taper: 50 is −12 dB. Takes the Shimmer layer's fundamental with it; the overtones and the level make-up don't change | 1.0 |

**How the knobs reach a ringing note:**
- **Type, Bloom and Scan crossfade.** The note moves to the new body over 150 ms, the way the mockup's "crossfade" setting did, at any mode count. Scan's sweep (above 50) crossfades each time the focus moves 0.03, and between those the levels follow it every block.
- **Tune and Modes retune** the ringing modes in place.
- **Shimmer, Ripple, Spin, Whoop, Root and the ADSR act at once.**

## Hard-coded (the mockup's final settings)

Everything else is fixed, with the values from the saved sound:

- **Bodies:** the v2 sweep through gong, membrane, string, beam, marimba and tine. Bloom is the combined spread/warp knob. Hit isn't used: the v2 bodies don't depend on where they are struck.
- **Strike:** Stiffness 60, Noise 8, Color 60, Damping 0 (a 12 s longest ring), Material neutral. With Shimmer on ("Bright strike"), Stiffness becomes 60 + 40u, Color 60 + 40u and Noise 8 + 22u, where u is Shimmer.
- **Scan:**
  - Knob 4 is Scan with its sweep envelope: an exponential curve ending at the low overtones.
  - The spotlight stops at 24× the note.
  - The sweep crossfades each time the focus moves 0.03.
- **Ceiling:** 20 kHz, with **fold**. An overtone above 18 kHz drops by octaves; its level dips at each fold point so nothing jumps.
- **Curves:** Spin and Ripple use the exponential curves.
- **Tune:** the "clean" stops (`STOPS[]` in the code).
- **Voices and output:**
  - 8 voices; stealing takes the oldest, fading it over 64 samples.
  - Output gain 0.175, the mockup's volume.
  - No limiter (removed): no added latency, and headroom is the host's to manage.

The constants are grouped at the top of `resonator.c` (`OUT_GAIN`, `CEILING_HZ`, `XF_TIME` …) for when a port needs to change one.

## What was left out

The engine keeps only the code paths these settings use. Removed:
- the seven-body and nine-body Type orders, and the v1 body models (beam/marimba/pipe/tube/string/plate/bell/bowl physics);
- the Shape, Material, Hit and Radius systems;
- the old Tune rows, the snap and in-key systems;
- the wobble and boing motions;
- the Knob 4 Strike/Sweep/Chase/Stack designs;
- the bounce, roll and bow play modes;
- the other Shimmer styles;
- squeeze/fit/mute over the ceiling;
- damp-on-key-up, the arpeggiator, links, presets;
- the phasor loop (replaced by the lean magic-circle loop, below);
- the 6-mode cap the mockup put on its crossfade.

## Up to 32 modes

The six bodies had 12 overtones each in the mockup. Modes 13–32 continue each one physically:
- the gong's cluster keeps thinning;
- the drum takes the next zeros of the Bessel functions;
- the string, the next harmonics;
- the free bar and the tine, their beam equations;
- the marimba, its k(k+3) series.

Their levels continue each body's own fall-off. Modes 1–12 are unchanged, so 4 modes sound exactly as before.

The loudness holds across mode counts: within 0.3 dB from 1 to 32 modes on every body. The crossfade runs two full bodies of up to 32 modes, so it works at any count; turning Modes on a ringing note retunes it in place without a click.

## Changes since the first version

- **Final review fixes:**
  - Lowering Modes during a crossfade: the modes going out of use still counted in the crossfade's level match, so the new body could come in far too loud (one random test peaked near 50 times full scale). Their levels are now zeroed with them.
  - Shimmer's phase wraps fully, so a note pitched past half the sample rate (a high note with Whoop, at a low sample rate) no longer runs the phase out of range.
  - After Tune or Modes rebuild a sweeping body, its levels follow the sweep again at once.
- **Scan sweeps faster at the top:** at 99 the sweep now takes 15 ms (was 69 ms); 51 is unchanged (about 9 s), with the same exponential spread between. The mockup still sweeps at the old speeds above 50.
- **No limiter.** The look-ahead limiter (and its one block of delay) is gone; the output is the voices times the output gain. Keeping peaks in range is now the host's job (the OP-XY wants at most half scale per voice; see Level above for worst cases).
- **Whoop's knob is mirrored**: below 50 the pitch comes up from below, above 50 down from above.
- **Scan's sweep follows every block.** Above 50, the sweep moves on by crossfading to a new body each time the focus has moved 0.03. Near 99 the whole sweep takes well under 0.1 s, faster than crossfades (20 ms or more each) can follow, so it went down in a few big jumps, heard as a glitch on each note. Between crossfades, each body's levels now also follow the focus every block (its spotlight worked out again, the energy kept). Up to 50 nothing changes; slow sweeps sound as before; at the top the biggest jump in brightness in a block is about 3 to 4 times smaller.
- **Whoop's knob is smooth.** The step count (1 to 4) used to jump at four points on the knob. Each count now sits on a detent (the middle of its old range, where it sounds exactly as before), and between two counts the extra first stop grows in, its interval and its time, so the sound morphs from one count to the next.
- **Spin and Ripple glide.** Their LFOs used to run at rate × time-since-the-strike, so turning the knob jumped the LFO's position (more so the longer the note had rung) and fast turns sounded choppy. Each voice now keeps its own LFO phases, advanced each block at the current rate, and the two knobs glide to their new setting (~20 ms). A held knob sounds as before.
- **Scan clicks at high values.** A crossfade could start on a slot whose last crossfade was still fading out, and cut it. It now waits.
- **Shimmer glides** (found by another session; their patch, reviewed and kept). Turning Tune, Scan, Type, Bloom or Ripple in steps used to tick: the formant's centre jumped once per block.
  - The centre now glides there in log2, an eighth of the way per block (about 12 ms).
  - The carriers' mix and the formant's sharpness ramp across each block.
  - Independent click test, loudest 4th-difference window: Tune turned fast −77.7 → −101.0 dB (untouched −101.4); Scan −69.9 → −118 dB; Ripple −59.2 → −79.4 dB (untouched −80.5).
  - With knobs still the sound is unchanged, except that with Ripple on the formant now glides with the ripple instead of stepping.
- **The end of a crossfade fades its last trace.** The outgoing body used to be cut from about 0.2% to silence in one sample; now it ramps to zero over its final block. This took Scan's remaining tick from −91.6 to −118 dB.
- **Root** (`RES_ROOT`, new): a level for the root tone, as above.
  - At 99 the output is bit-identical to the engine without it (12 random knob-moving scenes).
  - At 00 the fundamental is gone (−135 dB), Shimmer's included. The overtones are unchanged to within 0.01 dB, and turning it doesn't click.
- **Not reproduced:** Whoop ticking when turned. Turning it during the pitch steps changes the steps (a jump in pitch, not a click); measured −68.2 dB turned vs −71.7 dB held.

## How it was checked

Scripts are in `tests/`; run them from that folder.

- **Against the mockup** (`make_scenarios.py`, `compare.py`, `render_mockup.js`): 39 scenarios, rendered by the C engine and by the mockup's own engine (`../resonator_dsp_reference.js`). They cover every control at several settings, live knob moves and crossfades, live mode-count changes, a chord with voice stealing, the ADSR, and both 44.1 and 48 kHz.
  - Against the mockup's lean loop: identical (0.00 dB, waveform correlation 1.000), except three cases where the C engine is intentionally different. The mockup capped its crossfade at 6 modes (a live mode change to 8). The C engine also brings new bodies in at the true amplitude (the mockup's lean loop was up to 0.4 dB off during Scan sweeps).
  - Against the phasor loop the mockup plays by default: within 0.15 dB (mean across frequency bands) in 32 of 39 scenarios. The rest are Whoop with Shimmer on (about 0.6 dB on average: the layer and the tuned overtones add with a slightly different phase), the mockup's 6-mode crossfade cap (live mode changes), and a chord steal (0.18 dB).
- **Fuzzing** (`stress.c`): 18,000 random steps of notes, knobs, mode counts and buffer sizes at 22.05–192 kHz. No NaN or infinite samples. It also passes clean under AddressSanitizer and UndefinedBehaviorSanitizer.
- **Long notes:** a held 8-voice, 32-mode chord costs less over time, not more (no denormal slowdown). The motion clocks run in double precision, so Spin and Ripple stay steady on notes held for hours.
- **Clicks:** each control jumped end to end on ringing notes. Nothing clicks. Attack 99 → 0 during an attack restarts as a 0.5 ms attack, which is what the setting means.

## Cost (desktop, one core, 48 kHz)

| | 8 voices ringing | per voice |
|---|---|---|
| 4 modes | 0.7 % (0.9 % with Shimmer) | 0.09 % |
| 8 modes | 1.1 % (1.4 %) | 0.14 % |
| 16 modes | 1.9 % (2.3 %) | 0.24 % |
| 32 modes | 3.6 % (4.1 %) | 0.45 % |

Turning Type continuously while Scan sweeps adds about a third: each crossfade builds a new body, but only the per-mode weights change during the fade.

## Porting notes

- **Audio path.** The per-sample work is the mode loop: 2 multiplies and 3 adds per mode, plus the gain ramp. The rest runs once per block:
  - each mode's coefficients (cached: trig only when its pitch moves);
  - motion (one sin/pow per mode per block);
  - the envelope's constants.
- **Body building** (`build_body`, `slot_geometry`) uses log/exp/pow. It runs only when a note starts, a crossfade begins, or Tune/Modes move, never per sample. On a small MCU, swap `powf`/`expf`/`log2f` for table or polynomial versions there first.
- **Shimmer** costs one divide and three table lookups per sample per voice. On an MCU, put 1/(1 + k²s²) in a table indexed by k²s².
- **Denormals.** Enable flush-to-zero where the platform has it. The engine already stops rung-out modes and envelopes, so there is little left to flush.
- **OP-XY (Q31):** start from the lean eco engine in `../eco/` (`../opxy/README.md` lists what may not carry over), and `../CPU_PLAN.md` for the instruction counts.
  - The lean loop maps one to one: `x, y, e2` in Q31, `q31::multiply` for each product, `r64` and the gain ramp as now.
  - The magic circle's x never swings wider than y (checked; the "keep it at 1/8 full scale" advice in the earlier plan was too cautious), so the state needs no extra headroom.
  - The body-building code can stay in float, or move to tables, since it is off the per-sample path.
- **Stereo, pitch bend or MPE** aren't part of the engine. Pitch bend would go through `note_hz()` and a retune (call `tune_voice` after changing the note's frequency).

## Demo

`examples/render_wav.c` renders about 29 s:
1. the default sound, as four notes;
2. Type and Bloom swept on ringing notes;
3. the five Tune stops;
4. Ripple, Spin, Whoop down and up;
5. a Scan sweep;
6. a 32-mode chord.

```sh
cd examples && cc -O2 -I.. render_wav.c ../resonator.c -lm -o render_wav && ./render_wav demo.wav
```
