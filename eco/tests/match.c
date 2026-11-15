/* The lean eco engine against the OP-XY build with eco on (../../opxy): same notes and knob moves, random scenes;
 * they must be the same sample for sample.
 *   cc -O2 -I.. -I../../opxy match.c ../resonator_eco.c ../../opxy/resonator_xy.c -lm -o match && ./match */
#include "resonator_eco.h"
#include "resonator_xy.h"
#include <stdio.h>
#include <math.h>
static eco_engine A; static rxy_engine B;
static unsigned s; static float fr(void){ s = s * 1103515245u + 12345u; return (float)((s >> 8) & 0xFFFF) / 65535.0f; }
int main(void){
    const float srs[] = { 44100, 48000, 96000, 22050 };
    for (int sc = 0; sc < 12; sc++){
        s = 1000u + (unsigned)sc; const float sr = srs[sc % 4];
        eco_init(&A, sr); rxy_init(&B, sr);           /* B: eco is on by default */
        double ed = 0, er = 0; float a[64], b[64];
        for (int blk = 0; blk < (int)(sr * 5 / 64); blk++){
            if (blk % 23 == 0){ const int n = 30 + (int)(fr() * 70); const float v = 0.2f + 0.8f * fr(); eco_note_on(&A, n, v); rxy_note_on(&B, n, v); }
            if (blk % 37 == 0){ const int n = 30 + (int)(fr() * 70); eco_note_off(&A, n); rxy_note_off(&B, n); }
            if (blk % 9 == 0){ int p = (int)(fr() * ECO_NUM_PARAMS); if (p >= ECO_NUM_PARAMS) p = ECO_NUM_PARAMS - 1; const float v = p == ECO_MODES ? 1 + fr() * 31 : fr();
                eco_set(&A, (eco_param)p, v); rxy_set(&B, (rxy_param)p, v); }
            eco_process(&A, a, 64); rxy_process(&B, b, 64);
            for (int i = 0; i < 64; i++){ const double d = (double)a[i] - b[i]; ed += d * d; er += (double)b[i] * b[i]; }
        }
        printf("scene %2d (%5.0f Hz): lean eco vs OP-XY build eco on %7.1f dB\n", sc, sr, 10 * log10(ed / (er + 1e-30) + 1e-30));
    }
    return 0;
}
