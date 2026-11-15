/* The lean eco engine under stress: random notes, knobs, mode counts and buffer sizes at 22.05 to 192 kHz; then the
 * same scene rendered in different buffer sizes must come out sample for sample the same.
 *   cc -O2 -I.. fuzz.c ../resonator_eco.c -lm -o fuzz && ./fuzz      (also clean under -fsanitize=address,undefined) */
#include "resonator_eco.h"
#include <stdio.h>
#include <math.h>
#include <string.h>
#include <stdlib.h>
static unsigned s = 99; static float fr(void){ s = s * 1103515245u + 12345u; return (float)((s >> 8) & 0xFFFF) / 65535.0f; }
static eco_engine e; static float buf[4096];
static void scene(int bs, float *out, int total){   /* a fixed scene, rendered bs samples at a time */
    eco_init(&e, 48000); s = 7;
    int done = 0, step = 0;
    while (done < total){
        if (step % 3 == 0){ /* events land on the same sample whatever the buffer size: every 960 samples */ }
        const int next = (done / 960 + 1) * 960;
        int n = bs; if (done + n > next) n = next - done; if (done + n > total) n = total - done;
        eco_process(&e, out + done, n); done += n;
        if (done % 960 == 0){
            const int a = (int)(fr() * 10);
            if (a < 3) eco_note_on(&e, 36 + (int)(fr() * 60), 0.3f + 0.7f * fr());
            else if (a < 5) eco_note_off(&e, 36 + (int)(fr() * 60));
            else { int p = (int)(fr() * ECO_NUM_PARAMS); if (p >= ECO_NUM_PARAMS) p = ECO_NUM_PARAMS - 1; eco_set(&e, (eco_param)p, p == ECO_MODES ? 1 + fr() * 31 : fr()); }
        }
        step++;
    }
}
int main(int argc, char **argv){
    if (argc > 1) s = (unsigned)atoi(argv[1]);   /* another random run */
    long bad = 0; float pk = 0;
    const float srs[] = { 22050, 32000, 44100, 48000, 96000, 192000 };
    for (int run = 0; run < 60; run++){
        eco_init(&e, srs[run % 6]);
        for (int step = 0; step < 300; step++){
            const int a = (int)(fr() * 11);
            if (a < 3) eco_note_on(&e, (int)(fr() * 128), fr());
            else if (a < 5) eco_note_off(&e, (int)(fr() * 128));
            else if (a < 9){ const int p = (int)(fr() * ECO_NUM_PARAMS); float v = fr(); if (fr() < 0.2f) v = fr() < 0.5f ? 0.0f : 1.0f;
                eco_set(&e, (eco_param)p, p == ECO_MODES ? 1 + fr() * 31 : v); }
            else if (a < 10) eco_set(&e, ECO_MODES, fr() < 0.5f ? 32 : 1);
            else (void)fr();
            const int n = 1 + (int)(fr() * 700);
            eco_process(&e, buf, n);
            for (int i = 0; i < n; i++){ if (!isfinite(buf[i])) bad++; if (fabsf(buf[i]) > pk) pk = fabsf(buf[i]); }
        }
    }
    printf("fuzz: %ld non-finite samples, peak %.3f\n", bad, pk);
    static float ref[48000 * 4], out[48000 * 4]; const int total = 48000 * 4;
    scene(960, ref, total);
    const int sizes[] = { 1, 37, 64, 128, 500 };
    for (int i = 0; i < 5; i++){
        scene(sizes[i], out, total);
        double md = 0; for (int j = 0; j < total; j++) md = fmax(md, fabs((double)out[j] - ref[j]));
        printf("buffer size %3d: largest difference from 960 %.1e\n", sizes[i], md);
    }
    return 0;
}
