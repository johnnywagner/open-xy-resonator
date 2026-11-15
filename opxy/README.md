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

Estimated cost per voice (mean / worst block), all options off → all on (Shimmer 4 osc):

| Workload | Off | All on |
|---|---|---|
| Default patch, one note | 5.0% / 10.1% | 3.0% / 4.4% |
| Default patch, chords with Type moving | 6.2% / 11.4% | 3.6% / 6.0% |
| 16 modes, Scan 80, Ripple, Spin | 17.0% / 26.9% | 8.7% / 17.4% |
| Random knob moves, up to 32 modes | 18.3% / 55.0% | 7.9% / 25.8% |

Biggest single wins: Scan glide (no second set of modes during sweeps), Motion tables (Ripple/Spin), Shimmer as oscillators, Type glide; Lean build and the cache mainly cut the worst (note-on) block. Click check (energy above the modes, on fast detent turns): every option stays 40+ dB below the signal on fast knob turns; Type glide on a fast Type turn is the noisiest case (−44 dB vs the reference's −51 dB).
