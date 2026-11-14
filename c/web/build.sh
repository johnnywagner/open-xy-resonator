#!/bin/sh
# Build the C engine to WebAssembly and assemble the A/B test page (resonator_web.html).
# Needs clang with the wasm32 target and wasm-ld; no Emscripten.
set -e
cd "$(dirname "$0")"
clang --target=wasm32 -O2 -nostdlib -ffreestanding -fno-builtin-memset -fno-builtin-memcpy -Iinc -I.. \
  -Wl,--no-entry -Wl,--allow-undefined -Wl,--export-dynamic -o res.wasm glue.c ../resonator.c
python3 - <<'PY'
import base64
t = open('page_template.html').read()
dsp = open('../../resonator_dsp_reference.js').read()
t = t.replace("const dsp = (DSPSRC)();", "DSPSRC\nconst dsp = DSP();").replace("/*__DSP__*/", dsp)
t = t.replace("__WASM__", base64.b64encode(open('res.wasm', 'rb').read()).decode())
open('resonator_web.html', 'w').write(t)
print('resonator_web.html written')
PY
