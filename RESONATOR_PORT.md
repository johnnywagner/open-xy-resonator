> **Finished engine:** `c/` holds the final sound as a lean, portable C99 library (`c/README.md`), with up to 32 modes and only the systems in use. Port from that; this file and the mockup are the history behind it.

# Resonator → OP-XY: porting brief

Resonator is a simplified, Collision-style modal resonator for the Teenage Engineering OP-XY, built as an Open-XY
machine. A browser mockup (float JS) was designed and tuned by ear. It is now final, and this brief hands it over
for porting.

Files in this hand-off:
- `resonator_dsp_reference.js`: the mockup's whole engine (`DSP()` returns `{ Engine, buildModes, DEFAULTS, ORDERS, … }`).
  It runs in Node: `const D = require('./resonator_dsp_reference.js')(); const e = new D.Engine(48000); e.setParams({...D.DEFAULTS, typeOrder:'all'}); e.noteOn(60, .8); e.process(buf, 128)`.
  **This is the reference to match by ear and by numbers.**
- `resonator_mockup.html`: the full page (the UI, plus the UI-side maps: Type knob anchors and the Hit-from-Type map).
- `resonator_settings.json`: the final values and options.

Related repos (all johnnywagner): `open-xy` (SDK fork), `open-xy-machine-template`, `open-xy-core-machines`, and
`open-xy-metal` (the earlier Metal machine). Metal is the closest existing code: fixed-point C++, an FM exciter into
modal resonators. Commit as `24448313+johnnywagner@users.noreply.github.com`, not a personal email.

## The machine, as the player sees it

Four knobs only, every readout 00–99 (`floor(100·word/2^31)`, as in open-xy PR #440):

| Knob | Engine param | What it does |
|---|---|---|
| 1 Type | `typePos` 0..8 | Morphs through 9 bodies: Membrane, Bell, String, Tube, Plate, Pipe, Bowl, Bar, Marimba. Knob position → body via `TYPE_AT_9 = [0, .17, .28, .44, .55, .71, .79, .87, .99]`, piecewise linear. |
| 2 Spread | `stretch` | Metal's stretch: ratio^(½ .. 1 .. 2), anchored so the low overtones move less (`ANCHOR(k)=min(1,k/4)`). |
| 3 Shape | `shape` | Each body's own geometry (bar ends, marimba undercut, pipe opening, bore, string stiffness, aspect, bell third, bowl shimmer). **Envelope on:** 00–50 holds Shape over its whole range (u/50); 51–99 sweeps each note from the top back to the natural shape (0.5), with τ = 2·0.0075^((u−50)/49) s and a 'slow' curve (1 − x^2.5 over 4.6τ). |
| 4 Scan | `k4` (mode `scan`) | A spotlight on the body's own overtones. **Envelope on:** 00–50 holds the focus (u/50, fundamental → top); 51–99 starts each note on the top overtones and sweeps down to the *low overtones* (ends at 0.25, `scanEnd:'low'`), same τ, 'exp' curve. |

The note length comes from the OP-XY's own amp envelope (ADSR). The engine does **not** own its decay, and the
resonator rings underneath for 12 s (Damping 0). Ship the amp values in `presetDefaults`.

## Hidden, fixed values

Material 0 (neutral: every mode at its natural level and ring; Radius at mid on Pipe/Tube), Stiffness 0.6
(≈0.24 ms mallet contact at velocity 80; velocity still shortens it slightly, which is built in), Noise 0.08,
Color 0.6 (noise burst around 4 kHz), Damping 0, 12 modes. Bright was removed.

**Hit has no knob.** It follows Type through the "tuned" map (`HIT_MAPS.tuned.all` in the html):
a value on each body and one halfway to the next, `hit = b0 + (b1−b0)f + (m − (b0+b1)/2)·sin(πf)`:

```
bodies (Membrane, Bell, String, Tube, Plate, Pipe, Bowl, Bar, Marimba): .05 .05 .40 .30 .40 .30 .30 .40 .40
halfway to the next:                                                     .40 .15 .15 .15 .05 .05 .05 .05
```
Plus **scatter ±0.06**: each note adds a random offset to Hit (per voice, at note-on). Hit is in "wide"
coordinates (struck end to end; see `rawModes`, `p.wide`).

## Options

- **Shape & Stretch on ringing notes:** crossfade is the default. Two slots per voice, 6 modes per body, an
  equal-power crossfade (`XF_TIME` 150 ms) whenever the knob moves or the Shape/Scan envelope steps by 0.03.
  "Next strike" (latched per note, 12 modes) must stay available as a **shift-menu option**.
- **Type morph:** blend. Both neighbouring bodies ring, crossfaded at equal power, each in its own bank (by parity).
  A body entering a ringing note is injected "as if struck", decayed for the time since note-on.
- "Stronger Shape" (`shapeWide`) is **on**: String/Tube Shape ranges widened, the Shape anchor released above
  Stretch 50, and Scan's focus capped at 24× the note.
- Damp-on-key-up (needs SDK 1.12's `releaseCallback`) is **off** in the final settings.
- Drop everything else in the mockup: Strike±/split Knob-4 designs, bounce/bow, Velocity→Stiffness, wider
  Stiffness, other Hit sources, the 7-body list, Smooth Type, glide morph, links, presets, arp.

## Engine structure (reference: `resonator_dsp_reference.js`)

- **Modes:** each mode is a decaying phasor `z ← p·z + b·x`, heard as `Im(z)·og`. Its level doesn't jump when its
  frequency moves. Pole targets ramp per sample within 64-sample chunks (`chunk()`); output gains ramp too.
- **Bodies:** `rawModes(p)` gives ratio, strike×pickup gain and (Pipe/Tube/Bell) a ring-time factor per mode.
  `buildType` applies Shape anchoring (not Membrane, Plate, Bell or Bowl). `finishType` applies stretch, Hit+
  contrast (`wide`), Material, the Scan focus (Gaussian in log-frequency around `top^(0.93·scan)`), then
  normalises. `buildModes` blends two bodies into two banks.
- **New bodies:** Bell (hum = the note: 1, 2, tierce 2.30–2.52, quint, 4, 5.03…, its own ring times) and Bowl
  (bending-mode doublets 1, 2.83, 5.42… a hair apart that beat; Shape = detune, Hit = rim angle).
- **Per note:** the mallet is a half-sine pulse (contact time from Stiffness and velocity) plus a filtered noise
  burst, with level make-up per note for the ceiling and mallet roll-off (`start()`). There's an 11 kHz ceiling
  (modes above it ring unheard).
- **Click fixes (keep them):**
  1. Type glides on a ringing note, however far the knob jumps.
  2. The glide stops on each body for one chunk as it passes, so the leaving body's gains reach 0 before its bank
     is reused.
  3. An emptied bank is left to fade, not zeroed.
  4. An entering body's output gain fades in over 8 chunks (`FIN`).
- **Output:** a one-chunk look-ahead limiter (threshold 0.891), not tanh.

## Budget and the Metal lessons

**Update: see `CPU_PLAN.md`.** The lean loop (magic circle, block-rate coefficients) brings 4 modes from 5% to about 3.2%, and 8 modes to about 4.6%, measured on Blackfin instruction counts.

- Target ≤ 15,000 instructions per voice block. Above ~24,000, audio drops. The profiler recommends average and
  peak ≤ 3.5% of 580,352 cycles.
- Estimate: ~3,500 + 900 per mode ≈ 14.3k at 12 modes (crossfade: 2 × 6).
- Metal's spikes came from note-on setup, rebuilding on every knob or pitch change, an overflow second pass, and
  chords stacking note-ons. So:
  - keep per-block work constant;
  - run the strike through the same loop;
  - use phasor modes with no second pass and a fixed mode count;
  - spread rebuilds: the mockup rebuilds every 4th chunk while gliding;
  - precompute body tables, and only compute the modes actually used (6/12, not 48).
- A machine can't read the ADSR in render or drive the stock envelope. `hidePages` needs SDK 1.9;
  `presetDefaults` sets the amp values.

## Suggested order

1. Port `rawModes`/`finishType`/`buildModes` to fixed-point tables, and check them against the JS numbers
   (ratio, gain, ring factor) for all 9 bodies.
2. The phasor voice loop with the mallet. Profile it on the device.
3. Type blend with the click fixes, then the crossfade slots and the Shape/Scan envelopes.
4. The Hit-from-Type map and scatter, the knobs and readouts, the shift-menu option, and `presetDefaults`.

## Updates since the hand-off (see `resonator_dsp_reference.js`)

**Shimmer: Bright strike** (the chosen style; `pafStyle: 'strike'`). With Shimmer at u (0..1, above 0.005):
- Stiffness = 0.6 + 0.4u, Color = 0.6 + 0.4u, Noise = 0.08 + 0.22u, each set at the strike (as Stiffness always is). The per-note level make-up keeps the loudness about the same.
- The spotlight's focus leans up toward the top overtone: F += (1 − F) · 0.7u, before the clamp to 0..1.
- Everything else is as in `CPU_PLAN.md`. Measured at 99 on a C4: +2.8 dB level and +2.5 dB brightness, against +1.4 dB and +0.2 dB for the old classic style.

**Tune knob: new stops** (`tuneMode: 'clean'`; the old row is kept as `'chords'`): free · sour caught · fifths · fifths & octaves · octaves. Detents as before (smoothstep 0.18–0.82 within each segment); between stops each overtone crossfades between the two stops' positions.

Each stop is a "catch" (`catchStop`):
- **Targets:** every octave (1200k cents, k ≥ 1) and every pure fifth (701.955 + 1200k, k ≥ 0) above the note, never the note itself. The fundamental never moves.
- **Reach:** a target has a dead zone z (cents) and reaches z·(1 + r). r = 0.3, or 0.15 on the octaves stop.
  - Inside the dead zone an overtone sits exactly on the target.
  - In the ramp it moves by s·(target − c), where s = 1 − (d − z)/(reach − z).
  - Beyond the reach it is untouched.
- **No overlap:** two neighbouring targets split the gap between them in proportion to their reaches, using at most 96% of it.

| Stop | z for octaves | z for fifths | r |
|---|---|---|---|
| sour caught | 50 | 50 | 0.3 |
| fifths | 50 | 250 | 0.3 |
| fifths & octaves | 250 | 250 | 0.3 |
| octaves | 600 | 40 | 0.15 |

- **Claiming:** overtones claim from the lowest up. A target already taken with strength s reaches only z·(1 − s) + min(z, 40)·s for the next overtone. So a second overtone joins it only if it nearly sat there anyway.
- **Tidy-up:** order is kept. A gap g < 40 cents between neighbours becomes g·(g − 20)/20, drawing them smoothly onto one note (no beating).
- **Smoothness:** this is continuous as Type, Spread and Tune move. Sweeping Type on a ringing note at every stop gives the same high-frequency content as with Tune at 00 (no clicks), in both the phasor and lean loops.
- **Cost:** the work is only per mode, at rebuild time: a few compares and multiplies. Nothing per sample.

**Ceiling: 20 kHz, with fold** (`ceiling: 20000`, `over: 'fold'`; replaces the 11 kHz ceiling). Formulas are in `CPU_PLAN.md`, under "Over the ceiling".
- **Fold rule:** an overtone above B = 0.9 × 20 kHz = 18 kHz drops by octaves until it is under B. Its gain dips to 0 within 0.08 octave of each fold point.
- **Collisions:** a moved overtone within 40 cents of another is drawn onto it.
- **"Fold deep"** (`over: 'fold2'`) drops one octave further, landing folded overtones at about 4.5–9 kHz instead of 9–18 kHz. Choose by ear.
- **Whoop:** its raised pitch is held below 0.45·sr.
- **Cost:** nothing per sample; one log2/pow per mode at rebuild.
