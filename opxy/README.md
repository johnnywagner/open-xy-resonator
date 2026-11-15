# Resonator for the OP-XY: eco mode

`resonator_xy.{h,c}` is the reference engine (`../c/resonator.{h,c}`, renamed `rxy_` so the two link side by side) plus **eco mode**, which trims it for the OP-XY. Eco is one parameter, `RXY_ECO`, on by default. With `rxy_set(e, RXY_ECO, 0)` the engine is the reference, sample for sample (`tests/null.c`).

For a port, the same eco engine on its own (no reference paths, no switch, no cost counting) is `../eco/resonator_eco.{h,c}`; it sounds the same sample for sample. This build is for comparing the two and estimating cost.

- `OPXY_CONSTRAINTS.md`: what the OP-XY allows (from the Hollow port): budget, arithmetic, memory, SDK contract.
- `tests/null.c`: eco off against the reference, same notes and knob moves: must print −300 dB (identical).
- `tests/opts.c`: eco against the reference: how far apart, and the estimated OP-XY cost per voice.
- `tests/fuzz.c`: random notes, knobs (eco on and off), mode counts and buffer sizes at 22.05–192 kHz; then one scene rendered at several buffer sizes, which must match sample for sample.
- `web/build.sh`: both engines in one WebAssembly module and the Reference / Eco / Difference page, with the estimated cost per voice.

## What eco does

| Part | Change | Sound |
|---|---|---|
| Bodies | Every Type × Bloom body worked out ahead (a 21 × 17 grid for the current mode count, redone when Modes changes); a note-on reads between the 4 nearest points | pitches ~1 cent off on average, 11 at worst |
| Scan crossfades | A crossfade for Scan alone copies the ringing body and its frequencies and decays (new spotlight levels only), and runs one oscillator per mode for both bodies: their frequencies and decays are the same, so the new mode is the old one times a fixed complex number in the magic circle's (Re, y) frame | identical |
| Shimmer | From wavetables: one cycle of the PAF at 29 centres (2^(i/4)), 512 points, harmonics to 127; 2 reads a sample. Only on the newest 2 voices; older ones fade theirs out | −27 dB from the PAF; in chords, older notes lose their Shimmer |
| Mode budget | At most 48 modes ringing across all voices; the quietest beyond that fade out over one block | quiet modes lost |
| 16-bit modes | Modes from 700 Hz to sr/6 in 16-bit block floating point (two at once on the Blackfin's dual multiplier), the device's arithmetic emulated exactly | ~1 cent, noise far below |
| Tables | Ripple's and Spin's shapes, the strike pulse and its noise from tables | Ripple/Spin −80 dB; the noise is other random numbers |
| Silence | Modes stop at −90 dB (not −140); a voice with nothing left to sound ends | inaudible |

The Difference button on the page is not a useful test for eco: the strike noise and the 16-bit modes' pitch (~1 cent) differ a little, and over a ringing note that adds up to a difference nearly as loud as the note. Compare by ear.

## Estimated cost per voice (mean / worst block)

From the per-part counts at the top of `resonator_xy.c` (`C_*`, from OPXY_CONSTRAINTS.md's counted table, × 2.5 for device cycles, + stock's ~0.8%). An estimate to compare the two, not a measurement.

| Workload | Reference | Eco |
|---|---|---|
| One note, defaults | 4.8% / 9.9% | 2.5% / 4.4% |
| Default patch, chords with Type moving | 6.0% / 11.3% | 2.7% / 5.8% |
| 16 modes, Scan 80, Ripple, Spin | 15.3% / 27.5% | 5.5% / 16.3% |
| Random knob moves, up to 32 modes | 18.9% / 54.8% | 6.4% / 42.3% |

Memory: the body grid is 21 × 17 × modes × 3 values (17 KB at 8 modes, 69 KB at 32, in 16 bits); the Shimmer wavetables 29 × 513 (30 KB in 16 bits, a constant table). The whole `rxy_engine` is ~270 KB as floats here.

## Porting notes (what may not carry over as is)

1. **Shimmer on the newest 2 notes and the 48-mode budget look across all voices.** If the OP-XY runs each voice on its own, they need shared state (a one-block lag is fine), or they go.
2. **16-bit modes** save only if two modes are interleaved in the Blackfin's paired 16-bit multipliers; that likely needs hand-written assembly. On the device the coefficient can be Q15 (it is below 1 in that range); here it is Q14.
3. **The body grid** must be rebuilt when Modes changes: 357 shapes, several blocks' worth of the whole CPU. Spread it over blocks (building bodies the full way until done) or store a grid per mode count.
4. **The cost figures are host estimates.** The constraints file records host-side cuts that moved the device far less than counted. The savings most likely to hold are the ones that run fewer oscillators every sample: the wavetable Shimmer, the mode budget, Scan link.
5. **No maths library on the device:** the sweep follow and Scan copy redo the spotlight (a log and an exp per mode) each block while Scan sweeps; they need small tables.
6. **Silent voices:** on the OP-XY stock owns a voice's life; the engine can skip the work and return silence instead of ending the voice.
7. **Scan link in fixed point:** setting a link up divides once per mode (a reciprocal table), and its factor (up to 1000 here) needs a capped range.
8. **No limiter:** the port keeps each voice at or under half scale itself (see `../c/README.md`, Level).

Tried and dropped along the way: a soft knee in place of the limiter (neither engine has a limiter now), building only the modes in use and a cache of recent bodies (the grid made both moot), Scan and Type glides (levels moved in place of crossfades: cheaper, but a different feel), and other Shimmer stand-ins (the PAF with a reciprocal table, ModFM, 2–6 harmonic oscillators, boosting the body's own modes).
