# Resonator CPU plan for the OP-XY

These are the results of testing every cheaper-synthesis idea against the Blackfin. Each idea was kept, made optional, or dropped. The plan also covers how to build the kept ones.

This plan uses the current mockup (`resonator_mockup.html`) and engine (`resonator_dsp_reference.js`). In the mockup's settings, three options try these ideas:
- **OP-XY lean mode loop**: the new oscillator loop.
- **Modes (CPU budget)**: 4, 6 or 8 modes.
- **Shimmer** knob: the PAF layer.

The CPU readout under the keyboard now uses the numbers below.

## How the numbers were made

The kernels are in `cpu/kernels.cpp`, written as the port writes them: Q31, using the same `(T)` multiply as `q31::multiply`. They were compiled with **the SDK's own pinned Blackfin compiler** (`bfin-elf-g++ -mcpu=bf707 -O2`, toolchain-1, sha256 checked; run under wine on Linux). Then the instructions in each inner loop were counted (`cpu/run.sh`, `cpu/count_loops.py`; the assembly is in `cpu/kernels_bf707.s`).

As a sanity check, the SDK's reference loop counts as **9 per sample**, matching `tooling/cpu.py`.

**Instructions per sample, one mode:**

| Kernel | Instructions per sample | Per 64-sample block (with setup) |
|---|---|---|
| Today's phasor: pole ramped every sample, mallet input every sample, gain ramp | **22** | ~1,460 |
| Phasor, pole set once a block, no input after the strike | 12 | ~800 |
| **Lean: magic circle**, with gain ramp | **9** | ~600, plus ~25 of per-block coefficients = **~625** |
| Lean, while the strike is feeding it (first 1–3 blocks of a note) | 12 | ~800 |
| Lean, gain held (no ramp) | 8 | ~530 |
| Two lean modes fused in one loop | 24, i.e. 12 per mode | worse: the compiler spills registers |
| Shimmer (PAF), two carriers crossfaded (as in the mockup) | 41 | ~2,680 |
| Shimmer (PAF), one carrier | 23 | ~1,515 |
| Lean at half rate (32 samples a block) | 9 | ~315 |
| Half-band ×2 interpolator, 4 taps | 19 per output pair | ~620 |

**Scaling to your 5%.** "Today" is assumed to be 4 phasor modes plus a fixed part: mallet, envelope, limiter and control work. I don't have your port's code, so the fixed part is the porting brief's estimate of ~3,500 instructions. The table is also given with double that (6,000), to show how much the answer depends on it. Every figure is scaled so that today's engine reads 5%.

| Engine | Ringing (fixed = 3,500) | While crossfading (fixed = 3,500) | Ringing (fixed = 6,000) | While crossfading (fixed = 6,000) |
|---|---|---|---|---|
| Today: 4 phasor modes | **5.0%** | **8.1%** | 5.0% | 7.5% |
| Phasor, block-rate poles, strike input only while striking | 3.6% | 5.3% | 3.9% | 5.2% |
| **Lean, 4 modes** | **3.2%** | **4.6%** | 3.6% | 4.6% |
| Lean, 6 modes | 3.9% | 5.9% | 4.1% | 5.7% |
| Lean, 8 modes | 4.6% | 7.2% | 4.6% | 6.8% |
| Lean, 4 modes + Shimmer (two carriers) | 4.6% | 6.0% | 4.7% | 5.8% |
| Lean, 4 modes + Shimmer (one carrier) | 4.0% | 5.4% | 4.2% | 5.3% |
| Lean, 8 modes at half rate | 3.7% | 5.1% | 3.9% | 5.1% |

To recalibrate with your real numbers: at the 3,500 fixed part, a phasor mode is about 0.78% and a lean mode about 0.33%.

Whatever the fixed part is, **8 lean modes cost about the same as today's 4 phasor modes** (4.6% against 5%).

**Watch out:** the SDK's host estimate (`sdk.py cpu`) will rank these wrongly. On a desktop CPU the magic circle's two multiplies wait on each other, so the host-timed estimate shows lean as ~20% slower than the phasor. The Blackfin runs about one instruction a cycle in order, so the instruction count is what matters. Trust the device profiler, not the host estimate, for this change.

## Verdicts

### Use (they combine; together they make "the lean loop")

1. **Magic-circle oscillator instead of the complex phasor.** Two multiplies a sample, not four.
   - It is unconditionally stable for any angle below π. Its sine output (y) is exact.
   - In Q31 it holds its level to 0.0000 dB over 30 s with no decay, at 30 Hz to 8 kHz (tested with Blackfin-style truncating multiplies).
2. **Coefficients once a block.** No per-sample pole ramps; tuning and decay are set at the block boundary.
3. **Strike input only while the strike is happening.** Use two loop versions, with and without input. After the first few blocks every note uses the cheap one.
4. **Decay rides on the gain ramp.** The output gain ramps from `g` to `g_target · r⁶⁴` over the block. Then the state is scaled by `r⁶⁴` and the next block starts at `g_target`. The level falls smoothly with no extra work per sample.
5. **Skip silent modes** (already in the engine): don't run a mode whose state is below about −140 dB and that isn't being struck.

Together these give **3.2% ringing and 4.6% crossfading** with 4 modes. That is a 36% saving at rest and 43% at the crossfade peak, with **no audible change**. Against today's phasor in the mockup, across bar, drum, tine, gong, Spin, Ripple, chase and Whoop:
- level: 0.00–0.01 dB;
- third-octave spectrum: ≤ 0.2 dB;
- envelope over 100 ms: ≤ 0.05 dB.

### Spend the savings (your ears decide: use the Modes dropdown)

- **6 lean modes**: 3.9% ringing, 5.9% crossfading. Still cheaper than today's 4, ringing.
- **8 lean modes**: 4.6% ringing. With Glide mode's 8 modes (no crossfade) the cost stays at 4.6%. With 8 modes and a crossfade the peak is 7.2%, about what today's 4-mode crossfade costs (8.1%).
- The profiler's guide is ≤ 3.5% average and peak. Only **4 lean modes** come close to that. Choose between "more modes" and "headroom for chords" by ear and by how many voices you play at once.

### Optional sound feature, not a saving

- **Shimmer (PAF layer).** One extra voice-wide layer: a formant "spotlight" over the note's harmonics that follows Scan, the Knob-4 spotlight, Ripple, Spin and Whoop.
  - It costs as much as **2.5 lean modes (one carrier) or 4 lean modes (two carriers)**.
  - It only makes harmonic partials, not the bodies' inharmonic ones. So for the watery Type/Bloom sounds, extra lean modes give you more for the same CPU.
  - Keep it only if you like it as its own colour.
  - If you keep it, build the one-carrier version: crossfade to the next harmonic only while the spotlight is moving.

### Rejected

- **Waveguide oscillator (1 multiply).** It needs its amplitude renormalized every time the tuning moves. Whoop, Type, Spread and Spin move it constantly, so the saving goes into fixing it.
- **ModFM.** About the same cost as PAF. A moving formant needs carrier crossfades.
- **DSF (Moorer).** A divide every sample; division is slow on the Blackfin (see `docs/api.md` on 64-bit and divide helpers). It also misbehaves near zero.
- **Banded waveguides.** Delay-line memory for each mode and band filters. More cost and complexity than modes for 4–8 partials.
- **16-bit (Q15) dual-MAC modes.** Twice the multiplies a cycle in theory. But the coefficient for a 50 Hz mode is 0.007, where Q15 steps are about 7 cents, and long tails grow audible grain.
- **Half-rate modes plus an interpolator.** Saves only ~0.9% at 8 modes (none at 4). It loses the top above about 9 kHz, which is the "shine" at the top of the Type knob, and leaves images.
- **Fusing two modes per loop.** The compiler makes it worse (12 per mode against 9). Hand assembly might get ~7, but that is not worth it before profiling.

## Building the lean loop

All of this, per mode, per 64-sample block. θ = 2π·f/sr, where f includes Whoop's pitch factor; r is the per-sample decay (from the mode's ring time).

```
// once a block (or only when they change)
e     = 2·sin(θ/2)                      // sin table
rN    = r^64                            // table by ring time, or exp2 approximation; changes only with the ring
if θ ≠ θ_prev:                          // retune: keeps level and phase through any pitch move
    c = (x − y·sin(θ_prev/2)) · sec(θ_prev/2)        // sec table, no divide
    x = c·cos(θ/2) + y·sin(θ/2)
    θ_prev = θ
bIn   = b · cos(θ/2)                    // only while striking: a kick into x rings y at 1/cos(θ/2), so scale it back
dg    = (g_target·rN − g) / 64

// per sample (two versions: with and without input)
x = x − e·y (+ bIn·in[i])
y = y + e·x
out[i] += g·y;   g += dg

// block end
x ·= rN;  y ·= rN;  g = g_target
```

Notes:
- **Output is y**, the exact sine. x is the helper, and it swings no wider than y does (x_n = A cos(phase − θ/2); checked at 100 Hz–11 kHz). So the state needs no extra headroom; ignore the earlier note about keeping it at 1/8 of full scale.
- **The ceiling.** The old 11 kHz ceiling looks like a leftover from the earlier half-rate plan; it saves no CPU (modes above it still run, silent). The lean loop handles modes up to about 20 kHz with no extra headroom, so the ceiling can sit anywhere up to there for no CPU. The mockup's Ceiling dropdown (11 / 14.7 kHz / off) lets you compare them. In tests the mallet's own roll-off already makes the difference small: the same level, and at most about 1 dB more top end on bright bodies played high.
- **Starting a note:** x = A·cos(θ/2), y = 0. In practice the strike's input does this.
- **Start notes at Whoop's starting pitch.** This was a bug in the phasor path that the lean work exposed. Before the fix, the strike landed while the pole was still sliding from the plain note to Whoop's first step. That made Whoop notes about 0.7 dB quieter (sharp start) or 0.9 dB louder (flat start), with the overtones shifted by several dB. The mockup's phasor path is now fixed too, so the two agree within 0.2 dB. In the port, set the poles to the whooped pitch before the first block.
- The crossfade stays exactly as it is: both banks run the lean loop.

## Building Shimmer (if you keep it)

Voice-wide, once a block:
- f0 = note frequency × Whoop factor.
- top = highest active mode ratio (2 at least).
- F = the Knob-4 spotlight focus, or Scan, or 0.5. Add Ripple's swing, 0.4u·sin(2π(0.8 + 6.2u²)t), then clamp to 0..1.
- c = top^(0.93·F), clamped to [1, 0.45·sr/f0].
- k = 0.55·c; n = ⌊c⌋; fr = c − n.
- gain = Shimmer × 0.5 × velocity × level × Spin's level for the fundamental × √k / 0.52.
- level starts at 1 and decays with the fundamental's ring time.

Per sample:
- ph += f0/sr
- s = sin(π·ph) (half-sine table)
- m = 1 / (1 + k²s²) (table indexed by k²s²: no divide)
- carrier = (1 − fr)·cos(2π·n·ph) + fr·cos(2π·(n+1)·ph). Give each harmonic its own phase counter stepped by n·inc, so it stays locked to ph exactly.
- out += A·m·carrier, with A ramped across the block.

Measured: the spotlight is about −8 dB one harmonic either side. Its level against the body is −13.7 dB at 30, −7.6 dB at 60 and −3.2 dB at 99.

## Suggested order

- [ ] Port the lean loop (both versions), with the retune, `bIn` scaling, the decay on the gain ramp, and the Whoop start fix.
- [ ] On the device, profile 4 modes: expect about 3.2–3.6% ringing and 4.6% at the crossfade peak.
- [ ] Try 6 and 8 modes (pick them in the mockup first); keep the count that sounds best within budget.
- [ ] Only then, if you liked it in the mockup, add Shimmer (one carrier).
- [ ] Re-profile with chords: the per-voice cost multiplies by the voices sounding.

## Over the ceiling (Bloom, bright bodies, high keys)

At high Bloom on the bright bodies, overtones reach 50–99× the note. From about C4 up, some of those are above 20 kHz, so no ceiling, and no 44.1 kHz hardware, can play them. Raising the ceiling to 20 kHz therefore helps only partly: with the brightest body at Bloom 99, C4 still keeps only 2 of 4.

The fix is to move those overtones down, not to raise the ceiling (`overTop()` in the reference; mockup setting "Over the ceiling"):

| Option | What it does | Keeps | Changes |
|---|---|---|---|
| mute | As before: an overtone above the ceiling rings unheard | — | high notes lose overtones |
| fold | Drop by octaves until under B = 0.9 × ceiling. Gain dips to 0 within 0.08 octave of each fold point, so Bloom/Type sweeps don't jump | pitch class: fifths stay fifths, so Tune stops survive | order of the overtones |
| squeeze | Above a knee (ceiling/2), log frequency compressed: x′ = L(1 − e^(−x/L)), L = log2(1.76), with slope 1 at the knee | everything heard, in order | top overtones bunch together |
| fit | Narrow the whole body for high keys: ratio^λ with λ = log2(B/f0)/log2(r_max), clamped to [0.05, 1] | the body's shape, proportionally | Tune's exact intervals |

- **Collisions:** fold and squeeze draw a moved overtone within 40 cents of another onto it smoothly: a gap d becomes d(d − 20)/20.
- **Cost:** per mode at rebuild time only: one log2 and one pow (use tables). No per-sample work.

## Update: portable C engine

`c/` holds the finished engine as plain C (`c/README.md`). It uses this lean loop, with two corrections found while porting:
- **A new body brought into a ringing note** starts with x = A·cos(θ/2) and y = 0, so its level matches. The mockup's lean loop set x = A, up to 0.4 dB loud.
- **Crossfade energy matching** measures each mode's true amplitude: A² = Re² + y², where Re = (x − y·sin(θ/2)) / cos(θ/2).
