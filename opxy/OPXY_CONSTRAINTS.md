# OP-XY constraints for the Resonator engine (from the Hollow port)

Target: an Open-XY synth on the OP-XY (Blackfin BF707 / Blackfin+, ~400 MHz, one core shared with stock's engines, sequencer and effects). Design the engine for these limits from the start.

## CPU budget
- Audio runs in 64-sample blocks at 44.1 kHz: 1.45 ms, 580,352 cycles for the whole device.
- Recommended per voice: mean AND worst block each ≤ 3.5% ≈ 20,300 cycles per 64-sample block, i.e. ~320 cycles per sample. That includes stock's own per-voice work (~0.8%, ~4,600 cycles), so the engine itself gets ~15,000 cycles per block, ~240 per sample.
- It's per voice: 8 voices of a 3.5% engine use 28% of the device.
- The worst block counts as much as the average. The note-on block (building a body, the strike) ran ~2× a steady block and set Hollow's peak.
- Instructions are not cycles (details below). Budget conservatively: assume ≥ 2–3 cycles per instruction plus the ~0.8% floor.

## Measured CPU cost (Hollow on the device)
Benchmark: one voice, note 60, velocity 127, 1,000 blocks held + 500 released, stock's whole-voice timer, filter (M3) off. Percent of the 580,352-cycle block; 1% ≈ 5,800 cycles.

| Setting (4 modes) | First build: mean / worst block | After host-side cuts: mean / worst block |
|---|---|---|
| Defaults (Shimmer 50) | 4.88% / 9.8% | 4.51% / 9.5% |
| Shimmer 0 | 2.59% / 7.9% | 2.54% / 7.2% |
| Shimmer 12.5–100 | ~4.95% (flat) | ~4.5% (flat) |
| Ripple on | +0.35–0.4% | +0.45% |
| Spin on | +0.15% | +0.15% |
| Whoop on | +0.1% | +0.15% |
| Scan 62.5% (sweep: continuous crossfades) | 5.90% | 5.23% / 9.1% |
| Type, Bloom, Tune | flat | flat |
| Worst block overall | 11.8% | 10.9% |

What these say:
- **Floor:** a voice with 4 modes and no Shimmer costs ~2.5%, ~14,700 cycles per block. That's ~73% of the 3.5% budget before any extra layer.
- **Shimmer:** the PAF layer (formant with a per-sample reciprocal, two carriers) costs ~2% whatever its amount, as much as the rest of the engine.
- **Crossfades:** Scan's sweep crossfading two bodies adds ~0.7–1%.
- **Note on:** worst blocks of 7–11% in every run, ~2× a steady block. They come from note-on work: the body build and the strike.
- **Cuts that didn't land:** cutting ~40% of the counted instructions on the host (output stage folded, per-block logs cached, noise and attack loops tightened) moved the device by only ~0.05% at Shimmer 0 and ~0.4% with Shimmer. Not yet explained: candidates are memory placement or stalls, the adapter's fixed cost, or work the host model doesn't see.

## Counted cost per part (Blackfin instructions per block, host model; device cycles came out 2–3× higher)
| Part | Instructions per block |
|---|---|
| One mode, magic-circle loop (9/sample + overhead) | ~650 |
| 4 modes | ~2,600 |
| Shimmer PAF layer (two loops, 79/sample, + per-block set-up) | ~6,300 (was ~8,500) |
| Output stage + limiter | ~550 (was ~2,700) |
| Crossfade: second body running | +~2,700 (4 modes) for 150 ms, near-continuous in Scan's sweep |
| Note-on body build (log/exp tables, Tune catch stops, fold, decays, level make-up) | ~9,500 in one block |
| Strike noise (first ~36 blocks of a note) | ~700–3,000 per block |
| Transcendental helper (table log2/exp2/sin, interpolated) | ~20–50 per call |

## For scale (catalog CPU records, mean per voice)
- Lightest synths: ~0.8% (Omnifilter, Conductor): roughly stock's own voice floor.
- Typical: 2–3.5% (Macro Osc/Braids 2.36%, Drone 3.26%, Karplus 3.29%, Metal 3.80%).
- Heavy: 5–7% (Weave 5.95% with an 11.9% peak, Chimes 6.0%, Bloom 6.97%).
- Metal (modal, 2–6 modes, the closest relative): ~7,200–9,200 simulator-counted instructions per block measured 3.8% (~22,000 cycles). Modal engines run near 2× their instruction count on the device.

## Polyphony
- Per-voice cost multiplies: 8 voices of today's Hollow (~4.5%) ≈ 36% of the device. With Scan sweeping ≈ 42%.
- 8 voices starting in the same block at ~9% each ≈ 72%: the danger zone for dropouts once stock's own work is added.
- Engine on several tracks: multiply again.

## Arithmetic
- No floating point hardware. Software float is slow, and the macOS build profile can't link float helpers at all: any float in the audio path fails the build. Use integer fixed point (Q31/Q15).
- No 64-bit multiply or divide and no `__builtin_clz` (libgcc helpers the module doesn't link). 32-bit `/` and `%` link but are slow software routines. Use reciprocal tables or log-domain tricks, and never divide per sample.
- One 32×32 fractional multiply instruction (truncating, saturating: `q31::multiply`). Chains where each multiply needs the previous result (recursive oscillators) probably stall.
- No libm: sin/log2/exp2/pow come from tables with interpolation. Avoid transcendentals per sample, and keep them rare per block.
- Truncating fixed point has side effects to design for: limit cycles in recursive oscillators at tiny amplitudes, coarse tables produce audible grain (a 1024-step reciprocal without interpolation was audible), and headroom must be planned (Whoop-from-below states reached ~60× nominal).

## Memory
- All selected machines plus the SDK share one 2,032 KiB module region (code + constant tables + state). Keep tables small and defined once.
- Voice state is `voiceBytes × (voiceCapacity + 1)`; Hollow's voice is ~1.1 KB at 4 modes (~6 KB at 32 modes). Hollow's code + tables: ~73 KB.
- Whether data can be placed in fast on-chip memory is not established yet (a candidate for the unexplained cycles).

## SDK / audio contract
- The SDK owns voices and notes: one `render` call per voice per block. Stock's velocity, amp envelope, filter and mixing run after `render`. The engine gets no velocity and no note-off unless it opts into the release callback. Stock's ADSR replaces any engine ADSR. Voices keep rendering through stock's release.
- Pitch arrives as per-sample phase increments (stock's bend and glide included). The note's pitch is unknown until the first `render`.
- Controls: 8 words (Q31) per block, plus an optional Shift row (costs ~86 KB of shared memory). The hardware sends knobs in detent steps (~1% at a time, up to 4% fast). Anything recomputed once per block from a knob steps audibly: smooth everything a knob moves (glide per sample or across the block).
- Output: mono Q31, peak at most half scale. No allocation, I/O or unbounded work in callbacks; a few KB of stack.
- No assembly except SDK "native routines", which must match a C reference bit for bit and need a simulator or device to verify.

## Design rules for the next version
- Budget the whole voice at ≤ ~15,000 device cycles per block: since a 4-mode modal core alone measured ~2.5%, plan the entire engine around roughly that cost, not on top of it.
- Keep the note-on block within the same budget: precompute or cache bodies when knobs change (not per note), or spread the work across blocks.
- Few oscillators per voice, no per-sample division or transcendental, no second body running alongside the first (glide gains instead).
- Any extra layer (like Shimmer) must cost a fraction of the core, not as much again.
- Every knob-driven parameter interpolated across the block.
- Profile on the device early (`sdk.py profile`): host estimates were off by 2–3×, and host-side instruction cuts didn't translate one-for-one.