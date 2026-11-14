/* Render a short demo to a WAV file: the default sound, then each control swept on a ringing note.
 *   cc -O2 -I.. render_wav.c ../resonator.c -lm -o render_wav && ./render_wav demo.wav */
#include "resonator.h"
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <math.h>
#define SR 48000
static res_engine e;
static int16_t *pcm; static long pos = 0, cap = 0;
static void run(double secs){
    float buf[256]; long n = (long)(secs * SR);
    while (n > 0){ int k = n > 256 ? 256 : (int)n; res_process(&e, buf, k);
        for (int i = 0; i < k; i++){ if (pos >= cap){ cap = cap ? cap * 2 : SR * 8; pcm = realloc(pcm, (size_t)cap * sizeof *pcm); }
            float x = buf[i]; x = x > 1 ? 1 : x < -1 ? -1 : x; pcm[pos++] = (int16_t)lrintf(x * 32767.0f); } n -= k; }
}
static void sweep(res_param p, float a, float b, double secs){ int steps = (int)(secs * SR / 64);
    for (int i = 0; i <= steps; i++){ res_set(&e, p, a + (b - a) * (float)i / (float)steps); run(64.0 / SR); } }
static void wr32(FILE *f, uint32_t v){ fputc(v & 255, f); fputc(v >> 8 & 255, f); fputc(v >> 16 & 255, f); fputc(v >> 24 & 255, f); }
int main(int argc, char **argv){
    res_init(&e, SR);
    const int ch[4] = { 48, 55, 60, 64 };
    for (int i = 0; i < 4; i++){ res_note_on(&e, ch[i], 0.8f); run(0.35); res_note_off(&e, ch[i]); }
    run(1.0);
    res_note_on(&e, 52, 0.9f); sweep(RES_TYPE, 0.0f, 1.0f, 3.0); res_note_off(&e, 52); run(0.8); res_set(&e, RES_TYPE, 0.5f);
    res_note_on(&e, 57, 0.9f); sweep(RES_BLOOM, 0.0f, 1.0f, 3.0); res_note_off(&e, 57); run(0.8); res_set(&e, RES_BLOOM, 0.5f);
    for (int s = 0; s < 5; s++){ res_set(&e, RES_TUNE, (float)s / 4.0f); res_note_on(&e, 50, 0.85f); run(0.6); res_note_off(&e, 50); run(0.2); }
    res_set(&e, RES_TUNE, 0.5f);
    res_set(&e, RES_RIPPLE, 0.6f); res_note_on(&e, 60, 0.85f); run(2.0); res_note_off(&e, 60); run(0.5); res_set(&e, RES_RIPPLE, 0.0f);
    res_set(&e, RES_SPIN, 0.5f); res_note_on(&e, 60, 0.85f); run(2.0); res_note_off(&e, 60); run(0.5); res_set(&e, RES_SPIN, 0.0f);
    res_set(&e, RES_WHOOP, 0.1f); res_note_on(&e, 55, 0.85f); run(1.2); res_note_off(&e, 55); res_set(&e, RES_WHOOP, 0.9f); res_note_on(&e, 55, 0.85f); run(1.2); res_note_off(&e, 55); res_set(&e, RES_WHOOP, 0.5f);
    res_set(&e, RES_SCAN, 0.8f); res_note_on(&e, 48, 0.9f); run(2.0); res_note_off(&e, 48); res_set(&e, RES_SCAN, 0.0f); run(0.5);
    res_set(&e, RES_MODES, 32); for (int i = 0; i < 4; i++){ res_note_on(&e, ch[i], 0.8f); run(0.35); } run(1.5); for (int i = 0; i < 4; i++) res_note_off(&e, ch[i]); run(2.0);
    FILE *f = fopen(argc > 1 ? argv[1] : "demo.wav", "wb"); if (!f) return 1;
    fwrite("RIFF", 1, 4, f); wr32(f, 36 + (uint32_t)pos * 2); fwrite("WAVEfmt ", 1, 8, f); wr32(f, 16); wr32(f, 1 | 1 << 16); wr32(f, SR); wr32(f, SR * 2); wr32(f, 2 | 16 << 16);
    fwrite("data", 1, 4, f); wr32(f, (uint32_t)pos * 2); fwrite(pcm, 2, (size_t)pos, f); fclose(f);
    printf("%.1f s written\n", (double)pos / SR); return 0;
}
