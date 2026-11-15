/* Null test: the reference engine (../c/resonator.c) and the prototype (../resonator_xy.c) played the same notes
 * and knob moves. Prints how far apart they are, per scene. Identical engines print -inf.
 *   cc -O2 -I../../c -I.. null.c ../../c/resonator.c ../resonator_xy.c -lm -o null && ./null */
#include "resonator.h"
#include "resonator_xy.h"
#include <stdio.h>
#include <math.h>
static res_engine R; static rxy_engine X;
static unsigned s = 7; static float fr(void){ s = s * 1103515245u + 12345u; return (float)((s >> 8) & 0xFFFF) / 65535.0f; }
int main(void){
    for (int scene = 0; scene < 12; scene++){
        const float sr = scene % 2 ? 44100.0f : 48000.0f;
        res_init(&R, sr); rxy_init(&X, sr); rxy_set(&X, RXY_ECO, 0);   /* eco off: the reference */
        double ed = 0, er = 0, mx = 0; float a[64], b[64];
        for (int blk = 0; blk < (int)(sr * 4 / 64); blk++){
            if (blk % 40 == 0){ int n = 36 + (int)(fr() * 48); float v = 0.2f + 0.8f * fr(); res_note_on(&R, n, v); rxy_note_on(&X, n, v); }
            if (blk % 40 == 30){ int n = 36 + (int)(fr() * 48); res_note_off(&R, n); rxy_note_off(&X, n); }
            if (blk % 7 == 0){ int p = (int)(fr() * RES_NUM_PARAMS); if (p >= RES_NUM_PARAMS) p = RES_NUM_PARAMS - 1; float v = p == RES_MODES ? 1 + fr() * 31 : fr(); res_set(&R, (res_param)p, v); rxy_set(&X, (rxy_param)p, v); }
            res_process(&R, a, 64); rxy_process(&X, b, 64);
            for (int i = 0; i < 64; i++){ const double d = (double)a[i] - b[i]; ed += d * d; er += (double)a[i] * a[i]; if (fabs(d) > mx) mx = fabs(d); }
        }
        printf("scene %2d (%5.0f Hz): difference %7.1f dB below the reference, largest sample %.2e\n", scene, sr, 10 * log10(ed / (er + 1e-30) + 1e-30), mx);
    }
    return 0;
}
