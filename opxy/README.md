# OP-XY prototype

`resonator_xy.{h,c}` starts as an exact copy of the reference engine (`../c/resonator.{h,c}`), renamed `rxy_` so the two
link side by side. The OP-XY changes go here; the reference stays frozen.

- `OPXY_CONSTRAINTS.md`: what the OP-XY allows (from the Hollow port): budget, arithmetic, memory, SDK contract.
- `tests/null.c`: plays both engines the same notes and knob moves and prints how far apart they are.
- `web/build.sh`: builds both into one WebAssembly module and the A/B page (Reference / Prototype / Difference,
  with an estimated OP-XY cost per voice from the constraints' per-part counts).

## Eco mode (`RXY_ECO`, prototype only)

One switch, `RXY_ECO`, on by default here. Off (`rxy_set(e, RXY_ECO, 0)`), the prototype is the reference bit for bit (`tests/null.c`). Each voice adds up its own estimated cost as it runs (`rxy_voice.cost`, from the `C_*` table at the top of resonator_xy.c); `tests/opts.c` prints eco against the reference.

What eco does:

| Part | Change | Sound |
|---|---|---|
| Bodies | Every Type × Bloom body worked out ahead (21 × 17 grid, per mode count, redone when Modes changes); a note-on reads between the 4 nearest | pitches ~1 cent off on average, 11 at worst |
| Scan crossfades | A Scan-only crossfade copies the ringing body and its geometry (new spotlight gains only), and runs one oscillator per mode for both bodies: same frequencies and decays, so the new mode is the old one times a fixed complex number in the magic circle's (Re, y) frame | identical |
| Shimmer | From wavetables: one cycle of the PAF at 29 centres (2^(i/4)), 512 points, harmonics to 127; 2 reads a sample. Only on the newest 2 voices; older ones fade theirs out | −27 dB from PAF; chords lose Shimmer on older notes |
| Mode budget | At most 48 modes ringing across all voices; the quietest beyond fade out over one block | quiet modes lost |
| 16-bit modes | Modes from 700 Hz to sr/6 in 16-bit block floating point (two at once on the Blackfin's dual MAC), emulated exactly | ~1 cent, noise far below |
| Tables | Ripple's and Spin's shapes, the strike pulse and its noise from tables | −80 dB / small |
| Silence | Modes stop at −90 dB (not −140); a voice with nothing left to sound frees itself | inaudible |

Estimated cost per voice (mean / worst block), eco off → on:

| Workload | Off | Eco |
|---|---|---|
| One note, defaults | 5.0% / 10.1% | 2.1% / 3.2% |
| Default patch, chords with Type moving | 6.2% / 11.4% | 2.7% / 5.8% |
| 16 modes, Scan 80, Ripple, Spin | 18.5% / 27.7% | 6.3% / 16.3% |
| Random knob moves, up to 32 modes | 19.1% / 55.0% | 6.4% / 42.3% |

Memory: the body grid is 21 × 17 × modes × 3 values (17 KB at 8 modes, 69 KB at 32 in 16 bits on the device); the Shimmer wavetables 29 × 512 (30 KB in 16 bits, a constant table). Root's cancellation of Shimmer's fundamental uses the PAF's own figure, so in eco it is close, not exact.

Tried and dropped: a soft knee in place of the limiter (both engines now have no limiter at all), building only the modes in use and a cache of recent bodies (the grid made both moot), Scan and Type glides (gains moved in place of crossfades: cheaper, but a different feel), and other Shimmer stand-ins (PAF with a reciprocal table, ModFM, 2–6 harmonic oscillators, boosting the body's own modes).
