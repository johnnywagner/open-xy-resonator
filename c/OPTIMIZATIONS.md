# Resonator: how the engine was made cheap

This is the record of the cost work, for a port (the OP-XY first). It covers:
- what was measured;
- the maths behind each saving, and the pitfalls found along the way;
- what was tried and rejected, and why.

The C engine in this folder already does everything under "Used". A port should keep each of these properties, whatever its number format.

## 1. Where the numbers come from

- **Blackfin instruction counts.** Small kernels written the way a Q31 port writes them (`cpu/kernels.cpp` in the repo, using the SDK's `(T)` fractional multiply as `q31::multiply` does). They were compiled with the OP-XY SDK's own pinned compiler (`bfin-elf-g++ -mcpu=bf707 -O2`). Then the instructions in each inner loop were counted from the assembly. As a sanity check, the SDK's reference loop counts as 9 per sample, which matches what the SDK's own `tooling/cpu.py` states.
- **Scaling to the device.** Your measured 5% for the first port (4 phasor modes) is the calibration. The fixed part of a voice (mallet, envelope, limiter, control work) is taken as ~3,500 instructions a block, the first port brief's estimate. The figures are also given at 6,000 to show how much they depend on that.
- **Desktop timings** for the C engine are on one core at 48 kHz.
- **Warning: the SDK's host estimate ranks these wrongly.** `sdk.py cpu` times code on the desktop. There the magic circle's two multiplies wait on each other, so it looks ~20% *slower* than the phasor. The Blackfin runs about one instruction a cycle in order, so instruction count is what matters there. Trust the device profiler.

## 2. The headline

| Per mode, per sample (Blackfin) | Instructions |
|---|---|
| First port: complex phasor, pole ramped every sample, strike input every sample | 22 |
| Phasor, pole set once a block, input only while striking | 12 |
| **Lean loop: magic circle, coefficients once a block, input only while striking** | **9** (12 during the strike) |

| Engine (fixed part 3,500 / 6,000) | Ringing | While crossfading |
|---|---|---|
| First port: 4 phasor modes | 5.0% / 5.0% | 8.1% / 7.5% |
| **Lean: 4 modes** | **3.2% / 3.6%** | **4.6% / 4.6%** |
| Lean: 6 modes | 3.9% / 4.1% | 5.9% / 5.7% |
| Lean: 8 modes | 4.6% / 4.6% | 7.2% / 6.8% |
| Lean: 4 modes + Shimmer (one carrier) | 4.0% / 4.2% | 5.4% / 5.3% |
| Lean: 4 modes + Shimmer (two carriers, as built) | 4.6% / 4.7% | 6.0% / 5.8% |

What these numbers mean:
- **The lean loop with 4 modes saves 36% ringing and 43% at the crossfade peak**, with no audible change: levels within 0.01 dB and third-octave spectra within 0.2 dB of the phasor across every control.
- **8 lean modes cost about what 4 phasor modes did**, whatever the fixed part is.
- **On the profiler's ≤ 3.5% guide**, only 4 lean modes come close.

## 3. Used

### 3.1 The magic circle oscillator (the big one)

Each mode is a decaying sinusoid. The first port ran it as a complex phasor, z ← p·z with p = r·e^{iθ}: 4 multiplies and 2 adds per sample, plus 2 adds to ramp p. The **magic circle** (Mathews' "modified coupled form") does the same rotation with 2 multiplies:

```
x ← x − e·y
y ← y + e·x        (uses the new x)
e = 2·sin(θ/2),   θ = 2π·f / sr
```

- **Exact output.** y is an exact sinusoid at frequency θ for any θ below π.
- **Stable in fixed point.** The update has determinant 1, so in fixed point it neither grows nor shrinks. Tested in Q31 with Blackfin-style truncating multiplies, with no decay, at 30 Hz to 8 kHz: 0.0000 dB drift over 30 s.
- **No extra headroom needed.** The helper x swings no wider than y: x_n = A·cos(φ_n − θ/2) when y_n = A·sin(φ_n). Measured max|x| = max|y| from 100 Hz to 11 kHz. An earlier note in `CPU_PLAN.md` said to keep the state at 1/8 of full scale; that was wrong and has been corrected.

**Converting between the phasor and the magic circle.** Re = A·cos φ, Im = y = A·sin φ, and h = θ/2:

```
x  = Re·cos h + y·sin h
Re = (x − y·sin h) / cos h
amplitude² = Re² + y²
```

You need these for three things:
- **Retuning** a mode without a click. When θ moves from θ0 to θ1: Re = (x − y·sin(θ0/2)) / cos(θ0/2), then x = Re·cos(θ1/2) + y·sin(θ1/2). y is kept, so the level and phase carry straight through any pitch move (Whoop, Tune, the ceiling's fold). On the Blackfin, use a sec(θ/2) table rather than a divide.
- **Bringing in a new body** on a ringing note (the crossfade): x = A·cos(θ/2), y = 0. The mockup's lean loop set x = A, which came out up to 0.4 dB loud.
- **Matching the crossfade's energy:** use amplitude² = Re² + y², not x² + y².

**Feeding the strike in:** add `b·cos(θ/2)·input` to x, not `b·input`. A kick into x rings y at 1/cos(θ/2) of the phasor's level. That's +0.3 dB at 4 kHz, and +5 dB for a mode Whoop has thrown up two octaves.

**Sources:** the magic circle and the other recursive sinusoid generators are compared in Julius Smith, *Physical Audio Signal Processing*, "Digital Sinusoid Generators". Its parameter is ε = 2·sin(πf T), and the paper's verdict is that it is "similar to the 2D rotation but with better numerical behavior".

### 3.2 Coefficients once a block

Each block (64 samples) works out each mode's e, cos(θ/2) and r⁶⁴ once. The per-sample loop then has no pole ramp and no trig.

- **Caching:** the C engine keeps e and cos(θ/2) with the angle they belong to (`set_angle`), so the trig runs only on a block where the pitch actually moved.
- **Which pitch the block rings at.** The block rings at its *end* pitch. Ringing at the block's mean pitch (as a per-sample glide would) was tried and was worse: it slid the strike off Whoop's first step.
- **Start notes at Whoop's starting pitch.** The phasor path had a bug here, now fixed everywhere: the strike landed while the pitch slid from the plain note. Whoop notes came out 0.7 dB quiet or 0.9 dB loud, with overtones shifted several dB.

### 3.3 Decay riding on the gain ramp (free)

There's no per-sample decay multiply. Each block:
- the output gain ramps from g to g_target·r⁶⁴ across the block;
- at the block end the state is scaled by r⁶⁴;
- the next block starts at g_target.

The level falls smoothly through the block, and the output stays continuous at the block edges. The cost is only a different `dg`.

### 3.4 Strike input only while striking

There are two versions of the mode loop, with and without the input term. The input only exists for the mallet's contact time and the noise burst (milliseconds), so after the first few blocks every note uses the 9-instruction loop.

### 3.5 Skip silent modes

A mode not being struck whose energy is below 1e-14 (about −140 dB) is skipped and zeroed. So is a mode no longer in use, once its gain has faded to 0. Long notes get cheaper as their upper modes ring out: a held 8-voice, 32-mode chord costs 42 ms of CPU in its first second and 2 ms by second 120. It also keeps denormals out.

### 3.6 Only rebuild what a knob changes

Building a body (ratios, spotlight, Tune, the ceiling's fold, decay rates) uses log/exp/pow, so it never runs per sample. The C engine also avoids redoing it needlessly:

| Knob | What happens to ringing notes |
|---|---|
| Type, Bloom, Scan | Crossfade to a new body: built once when the crossfade starts |
| Tune, Modes | Rebuild the ringing bodies in place |
| Whoop, Spin, Ripple, Root | Re-set gains and pitch only (cheap) |
| Shimmer, ADSR | Read as they are, nothing rebuilt |

**During a crossfade only the weights change.** The C engine caches each slot's per-mode frequencies, decays, fold dips and gains, and recomputes only the crossfade weights each block. Before this, turning Type continuously cost nearly 3× a still sound; after, about 1.1–1.4×.

Motion (Spin, Ripple, Whoop) runs once per block per mode, not per sample. Spin's constants are computed once per block for all modes.

### 3.7 The crossfade itself

Two full bodies per voice: the body a voice rings, and the one it fades to when Type, Bloom or Scan move. The crossfade is part of the sound, so it stays.
- **Cost:** the peak is both bodies at once. With lean modes that's 4.6% at 4 modes, against 8.1% for the first port's 4.
- **Any mode count:** it works at any count up to 32. The mockup capped it at 6; the C engine doesn't.
- **The end fades out.** When a crossfade finishes, the outgoing body ramps its last trace to zero over its final block rather than being cut. This took a small tick on Scan from −91.6 to −118 dB.

### 3.8 Shimmer: a formant with no filters

The Shimmer layer is Puckette's **phase-aligned formant (PAF)**. One phase drives:
- a bell-shaped window, m = 1/(1 + k²·sin²(π·ph));
- times a pair of harmonics crossfaded to put the formant's centre between them.

It makes a moving formant over the note's harmonics with no filters and no extra oscillators per harmonic.

Measured cost on the Blackfin:
- 41 instructions per sample with two carriers crossfaded (as built);
- 23 with one carrier;
- that is 2.5 to 4 lean modes' worth.

So it's a sound feature, not a saving. For the bodies' inharmonic, watery overtones, extra modes give more for the same CPU.

To keep it cheap:
- **Phase counters:** each harmonic gets its own counter stepped by n·inc, so it stays locked to the main phase exactly without a per-sample multiply.
- **Tables:** a sine table for the shapes. On the Blackfin, also put 1/(1 + k²s²) in a table indexed by k²s², to avoid the per-sample divide.
- **Smooth movement** (the other session's fix, kept). The formant's centre glides in log2, an eighth of the way per block. The carriers' mix and k² ramp per sample, so knob detents don't tick.
- **Root also covers Shimmer's own fundamental.** The bell's Fourier series is C(1 + 2Σρʲ·cos jθ), with q = k²/2, C = 1/√(1 + 2q) and ρ = (1 + q − √(1 + 2q))/q. So carrier n puts C(ρ^(n−1) + ρ^(n+1)) on the fundamental, in phase with cos(2π·ph). Cancelling that part takes one extra table lookup per sample, only while Root is below 99.

**Sources:**
- Miller Puckette, "Formant-based audio synthesis using nonlinear distortion", *JAES* 43(1/2), pp. 40–47, February 1995 (the PAF).
- Puckette's book *The Theory and Technique of Electronic Music*, §6.4, on why PAF generators sharing one phase stay in phase and add predictably.

## 4. Tried and rejected

| Method | Why not |
|---|---|
| **Waveguide oscillator** (Smith & Cook, 1 multiply at constant frequency) | Its amplitude needs renormalising whenever the frequency moves. Whoop, Type, Tune and Spin move it constantly, so the saving goes into fixing it. The magic circle has no such problem. |
| **ModFM** (Lazzarini & Timoney) | About the same cost as PAF. A moving formant needs carrier crossfades, the same as PAF, with less predictable spectra. Second choice to PAF. |
| **DSF** (Moorer's discrete summation formulae) | A divide every sample (slow on the Blackfin), and numerical trouble where its denominator nears zero. |
| **Banded waveguides** (Essl & Cook) | A delay line and a band filter per mode: more memory, cost and complexity than a mode, for 4–8 partials. |
| **16-bit (Q15) modes on the dual MAC** | Twice the multiplies a cycle in theory. But a 50 Hz mode's e is 0.007, where Q15 steps are about 7 cents, and long tails get audibly grainy. |
| **Half-rate modes + a ×2 interpolator** | Saves ~0.9% at 8 modes and nothing at 4: the interpolator costs ~620 a block. It also loses the top above ~9 kHz (the "shine" at the top of the Type knob) and leaves images. |
| **Two modes fused in one loop** | The compiler spilled registers: 12 instructions per mode against 9. Hand assembly might reach ~7; not worth it before profiling. |
| **Gain held for the block** (no ramp) | Saves 1 instruction (8 against 9), but only while nothing moves; Spin, Ripple and every crossfade move the gains. |

## 5. For the OP-XY port

1. **Port the lean loop exactly** (`voice_block` in `resonator.c`):
   - the two loop versions (with/without input);
   - `bl = b·cos(θ/2)`;
   - the decay on the gain ramp;
   - the retune formula, with sec(θ/2) from a table;
   - x = A·cos(θ/2) for a new body brought into a ringing note;
   - the amplitude estimate for the crossfade.

   In Q31, x, y and e are Q31 values, with `q31::multiply` for each product. No extra headroom is needed.
2. **Keep body building off the audio path,** or amortise it. It only runs at note-on, at a crossfade start, or when Tune/Modes move. Tables or polynomials for powf/expf/log2f there are fine. If a burst of knob moves is still too heavy, rebuild at most every 4th block; the lean retune slides cleanly.
3. **Shimmer:** table the bell, keep the locked phase counters, keep the glide. If CPU is short, the one-carrier version costs 23 instructions instead of 41.
4. **Measure on the device.** Profile 4 modes; expect ~3.2–3.6% ringing and ~4.6% at the crossfade peak. Then try 6 and 8 by ear, and re-profile with chords: the cost multiplies by the voices sounding.

## Sources

- [Digital Sinusoid Generators](https://ccrma.stanford.edu/~jos/book2000/Digital_Sinusoid_Generators.html): Julius O. Smith III, *Physical Audio Signal Processing* (coupled form, magic circle, direct-form resonator).
- [The Second-Order Digital Waveguide Oscillator](https://www.ece.uvic.ca/~bctill/papers/numacoust/Smith_Cook_1992.pdf): Smith & Cook, ICMC 1992.
- [Formant-based audio synthesis using nonlinear distortion](https://musicallyembodiedml.github.io/assets/pdf/paf.pdf): Miller Puckette, *JAES* 43(1/2), 1995 (the PAF).
- [Phase-aligned formant (PAF) generator](https://msp.ucsd.edu/techniques/latest/book-html/node96.html): Puckette, *The Theory and Technique of Electronic Music*, §6.4.
- [Theory and Practice of Modified Frequency Modulation Synthesis](https://mural.maynoothuniversity.ie/4697/1/JAES_V58_6_PG459hirez.pdf): Lazzarini & Timoney, *JAES* 58(6), 2010.
- J. A. Moorer, "The synthesis of complex audio spectra by means of discrete summation formulas", *JAES* 24(9), 1976.
- G. Essl & P. R. Cook, "Banded waveguides: towards physical modeling of bowed bar percussion instruments", ICMC 1999.
