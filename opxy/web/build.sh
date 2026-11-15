#!/bin/sh
# Build the reference engine and the OP-XY prototype into one WebAssembly module and assemble the A/B page
# (resonator_xy_ab.html). Needs clang with the wasm32 target and wasm-ld.
set -e
cd "$(dirname "$0")"
clang --target=wasm32 -O2 -nostdlib -ffreestanding -fno-builtin-memset -fno-builtin-memcpy -Iinc -I../../c -I.. \
  -Wl,--no-entry -Wl,--allow-undefined -Wl,--export-dynamic -o ab.wasm glue.c ../../c/resonator.c ../resonator_xy.c
python3 - <<'PY'
import base64
t = open('page_template.html').read().replace("__WASM__", base64.b64encode(open('ab.wasm', 'rb').read()).decode())
open('resonator_xy_ab.html', 'w').write(t)
print('resonator_xy_ab.html written')
PY
