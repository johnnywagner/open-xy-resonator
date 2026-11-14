#include "resonator.h"
#include <string.h>
void *memset(void *d, int c, size_t n){ unsigned char *p = d; while (n--) *p++ = (unsigned char)c; return d; }
void *memcpy(void *d, const void *s, size_t n){ unsigned char *p = d; const unsigned char *q = s; while (n--) *p++ = *q++; return d; }
static res_engine E; static float OUT[128];
#define EXPORT(n) __attribute__((export_name(#n)))
EXPORT(init) void w_init(float sr){ res_init(&E, sr); }
EXPORT(set) void w_set(int p, float v){ res_set(&E, (res_param)p, v); }
EXPORT(get) float w_get(int p){ return res_get(&E, (res_param)p); }
EXPORT(on) void w_on(int n, float v){ res_note_on(&E, n, v); }
EXPORT(off) void w_off(int n){ res_note_off(&E, n); }
EXPORT(alloff) void w_alloff(void){ res_all_off(&E); }
EXPORT(voices) int w_voices(void){ return res_active_voices(&E); }
EXPORT(process) float *w_process(int n){ res_process(&E, OUT, n); return OUT; }
