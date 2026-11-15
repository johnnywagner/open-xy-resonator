# OP-XY prototype

`resonator_xy.{h,c}` starts as an exact copy of the reference engine (`../c/resonator.{h,c}`), renamed `rxy_` so the two
link side by side. The OP-XY changes go here; the reference stays frozen.

- `OPXY_CONSTRAINTS.md`: what the OP-XY allows (from the Hollow port): budget, arithmetic, memory, SDK contract.
- `tests/null.c`: plays both engines the same notes and knob moves and prints how far apart they are.
- `web/build.sh`: builds both into one WebAssembly module and the A/B page (Reference / Prototype / Difference,
  with an estimated OP-XY cost per voice from the constraints' per-part counts).
