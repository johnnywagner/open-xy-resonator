# OP-XY prototype

`resonator_xy.{h,c}` starts as an exact copy of the reference engine (`../c/resonator.{h,c}`), renamed `rxy_` so the two
link side by side. The OP-XY changes go here; the reference stays frozen.

- `OPXY_CONSTRAINTS.md`: what the OP-XY allows (from the Hollow port): budget, arithmetic, memory, SDK contract.
- `tests/null.c`: plays both engines the same notes and knob moves and prints how far apart they are.
- `web/build.sh`: builds both into one WebAssembly module and the A/B page (Reference / Prototype / Difference,
  with an estimated OP-XY cost per voice from the constraints' per-part counts).

## Optimization options (params 14–21, prototype only)

Each is a parameter on the prototype (`rxy_set(e, RXY_OPT_..., 0 or 1)`), so every one can be compared by ear in the A/B page. With all of them off the prototype is the reference bit for bit (`tests/null.c`). Each voice adds up its own estimated cost as it runs (`rxy_voice.cost`, from the `C_*` table at the top of resonator_xy.c); `tests/opts.c` prints each option's effect.

| Option | What it does | Sound |
|---|---|---|
| Lean build | A body works out only the modes in use, not all 32 | identical |
| Body cache | Last 8 bodies kept; same knobs → copy | identical |
| Scan glide | Scan (turned or sweeping) moves mode levels directly; no crossfade, no second body | different motion, judge by ear |
| Type glide | Type/Bloom rebuild the body in place; modes slide to new pitches/levels | different motion, judge by ear |
| Shimmer as 4 / 6 osc | The PAF formant as 4 or 6 harmonic oscillators, levels from the PAF's own Fourier series | −18 / −20 dB from PAF |
| Motion tables | Ripple/Spin shapes from tables, no pow/cos/sin per mode | −80 dB from reference |
| Silent voices | Modes stop at −90 dB; a voice with nothing left frees itself | inaudible |
| Soft clip | Soft knee above 0.6 instead of the look-ahead limiter | differs only when loud |
| Body grid | Every Type × Bloom body worked out ahead (21 × 17, per mode count); note-on reads between 4 points | ~1 cent mean, 11 worst |
| Shimmer as PAF table | The PAF's per-sample divide replaced by a 256-entry reciprocal table (the Blackfin has no divide) | identical (−122 dB) |
| Shimmer as ModFM | exp(k(cos θ − 1)) from a table over the same two carriers; k and level matched to the PAF | −23 dB from PAF |
| Shimmer as wavetable | One cycle of the PAF at 29 centres (2^(i/4)), 512 points, harmonics to 127; 2 reads a sample | −27 dB from PAF, cheapest layer |
| Shimmer as body | No layer: body modes near the formant boosted up to +8 dB | a different sound, nearly free |
| Shimmer as 2 osc | As 4/6 osc, two harmonics | −14 dB from PAF |
| Shimmer on newest 1 / 2 | Older notes fade their Shimmer out | same for a single note |
| Mode budget 64 / 48 / 32 | At most N modes across all voices; the quietest fade out over a block | quiet modes lost |
| 16-bit highs | Modes 700 Hz–sr/6 in 16-bit block floating point (dual MAC on the Blackfin), emulated exactly | ~1 cent, noise far below |
| Strike tables | Pulse from the sine table, noise from a 4096-sample table | small |

Estimated cost per voice (mean / worst block), all options off → all on (Shimmer 4 osc, Shimmer on newest 2, budget 48):

| Workload | Off | All on |
|---|---|---|
| Default patch, one note | 5.0% / 10.1% | 2.2% / 3.1% |
| Default patch, chords with Type moving | 6.2% / 11.4% | 2.6% / 5.4% |
| 16 modes, Scan 80, Ripple, Spin | 17.0% / 26.9% | 4.9% / 16.1% |
| Random knob moves, up to 32 modes | 18.3% / 55.0% | 5.1% / 23.9% |

Biggest single wins: Scan glide (no second set of modes during sweeps), Motion tables (Ripple/Spin), Shimmer as oscillators, Type glide; Lean build and the cache mainly cut the worst (note-on) block. Click check (energy above the modes, on fast detent turns): every option stays 40+ dB below the signal on fast knob turns; Type glide on a fast Type turn is the noisiest case (−44 dB vs the reference's −51 dB).

The body grid's memory: 21 × 17 points × modes × 3 values (in 16 bits on the device: 17 KB at 8 modes, 69 KB at 32). It is rebuilt when Modes changes; on the device that belongs outside the audio callback. The worst block (note-on) is now mostly the strike, Shimmer and the modes starting, not the build.

Shimmer as wavetable: 29 × 512 values (30 KB in 16 bits on the device, a constant table). Root's cancellation of Shimmer's fundamental uses the PAF's own figure for every layer type, so it is exact for PAF and PAF table and close for the others. The PAF-table and ModFM costs are a guess at what the divide costs on the device (about 20 instructions a sample); the profiler will say.
