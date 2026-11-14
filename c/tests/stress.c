#include "../resonator.h"
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <time.h>
static unsigned s = 99; static float fr(void){ s = s * 1103515245u + 12345u; return (float)((s >> 8) & 0xFFFF) / 65535.0f; }
int main(int argc, char **argv){
    static res_engine e; static float buf[4096];
    long bad = 0; float pk = 0; double t0;
    /* 1. fuzz: random knobs, notes, mode counts, buffer sizes */
    float srs[] = { 22050, 32000, 44100, 48000, 96000, 192000 };
    for (int run = 0; run < 60; run++){
        res_init(&e, srs[run % 6]);
        for (int step = 0; step < 300; step++){
            int a = (int)(fr() * 10);
            if (a < 3) res_note_on(&e, (int)(fr() * 128), fr());
            else if (a < 5) res_note_off(&e, (int)(fr() * 128));
            else if (a < 9){ int p = (int)(fr() * RES_NUM_PARAMS); float v = fr(); if (fr() < 0.2f) v = fr() < 0.5f ? 0.0f : 1.0f;
                res_set(&e, (res_param)p, p == RES_MODES ? 1 + fr() * 31 : v); }
            else res_set(&e, RES_MODES, fr() < 0.5f ? 32 : 1);
            int n = 1 + (int)(fr() * 700);
            res_process(&e, buf, n);
            for (int i = 0; i < n; i++){ if (!isfinite(buf[i])) bad++; if (fabsf(buf[i]) > pk) pk = fabsf(buf[i]); }
        }
    }
    printf("fuzz: %ld non-finite samples, peak %.3f\n", bad, pk);
    /* 2. a very long sustained chord: no slowdown as states decay (denormals) */
    res_init(&e, 48000); res_set(&e, RES_SUSTAIN, 1); res_set(&e, RES_MODES, 32);
    for (int n = 0; n < 8; n++) res_note_on(&e, 36 + 7 * n, 0.8f);
    double first = 0, last = 0;
    for (int sec = 0; sec < 120; sec++){
        t0 = (double)clock();
        for (int i = 0; i < 48000 / 480; i++) res_process(&e, buf, 480);
        double d = ((double)clock() - t0) / CLOCKS_PER_SEC;
        if (sec == 0) first = d; last = d;
    }
    printf("sustained 8 voices x 32 modes: first second %.1f ms of CPU, second 120 %.1f ms\n", first * 1000, last * 1000);
    /* 3. cost: 8 voices ringing, per mode count, as a share of real time */
    int counts[] = { 4, 8, 16, 32 };
    for (int c = 0; c < 4; c++){
        for (int sh = 0; sh < 2; sh++){
            res_init(&e, 48000); res_set(&e, RES_MODES, counts[c]); res_set(&e, RES_SHIMMER, sh ? 0.5f : 0.0f);
            res_set(&e, RES_RIPPLE, 0.4f); res_set(&e, RES_SPIN, 0.3f);
            for (int n = 0; n < 8; n++) res_note_on(&e, 48 + 3 * n, 0.8f);
            t0 = (double)clock();
            for (int i = 0; i < 48000 * 4 / 512; i++) res_process(&e, buf, 512);
            double d = ((double)clock() - t0) / CLOCKS_PER_SEC / 4.0;
            printf("modes %2d, shimmer %s: 8 voices = %.2f%% of one core (%.3f%% per voice)\n", counts[c], sh ? "on " : "off", d * 100, d * 100 / 8);
        }
    }
    return 0;
}
