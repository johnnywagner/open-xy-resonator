/* Each option of the prototype alone, then all together: how far from the reference it sounds, and the estimated
 * OP-XY cost per voice (mean over voice-blocks and the worst block), against the prototype with every option off.
 *   cc -O2 -I../../c -I.. opts.c ../../c/resonator.c ../resonator_xy.c -lm -o opts && ./opts */
#include "resonator.h"
#include "resonator_xy.h"
#include <stdio.h>
#include <math.h>
#include <string.h>
#define BLOCK_CYCLES 580352.0
#define CPI 2.5
#define STOCK 4600.0
static res_engine R; static rxy_engine X, X0;
static unsigned s; static float fr(void){ s = s * 1103515245u + 12345u; return (float)((s >> 8) & 0xFFFF) / 65535.0f; }
typedef struct { double sum, n, worst; } acc;
static void take(rxy_engine *e, acc *a){ for (int i = 0; i < RXY_VOICES; i++){ rxy_voice *v = &e->v[i];
    if (v->on || v->cost > 0){ const double p = (v->cost * CPI + STOCK) / BLOCK_CYCLES * 100; a->sum += p; a->n++; if (p > a->worst) a->worst = p; } v->cost = 0; } }
static void set3(int p, float v){ res_set(&R, (res_param)p, v); rxy_set(&X, (rxy_param)p, v); rxy_set(&X0, (rxy_param)p, v); }
static void on3(int n, float v){ res_note_on(&R, n, v); rxy_note_on(&X, n, v); rxy_note_on(&X0, n, v); }
static void off3(int n){ res_note_off(&R, n); rxy_note_off(&X, n); rxy_note_off(&X0, n); }
/* workloads: 0 the default patch, chords; 1 Modes 16 with Scan sweeping and Ripple; 2 random knob moves */
static double lvl;
static void run(int wl, const float *opt, double *db, acc *ax, acc *a0){
    const float sr = 48000.0f; s = 11u + (unsigned)wl;
    res_init(&R, sr); rxy_init(&X, sr); rxy_init(&X0, sr);
    for (int p = RXY_OPT_LEANBUILD; p < RXY_NUM_PARAMS; p++) rxy_set(&X, (rxy_param)p, opt[p - RXY_OPT_LEANBUILD]);
    if (wl == 1){ set3(RXY_MODES, 16); set3(RXY_SCAN, 0.8f); set3(RXY_RIPPLE, 0.6f); set3(RXY_SPIN, 0.4f); }
    double ed = 0, er = 0, ex = 0; float a[64], b[64], c[64];
    const int nb = (int)(sr * 6 / 64);
    for (int blk = 0; blk < nb; blk++){
        if (wl < 2){
            if (blk % 120 == 0){ const int r = 48 + (int)(fr() * 12); on3(r, 0.8f); on3(r + 4, 0.7f); on3(r + 7, 0.7f); on3(r + 11, 0.6f); }
            if (blk % 120 == 90) for (int n = 0; n < 128; n++) off3(n);
            if (wl == 0 && blk % 50 == 25) set3(RXY_TYPE, fr());
        } else {
            if (blk % 40 == 0) on3(36 + (int)(fr() * 48), 0.2f + 0.8f * fr());
            if (blk % 40 == 30) off3(36 + (int)(fr() * 48));
            if (blk % 7 == 0){ int p = (int)(fr() * RES_NUM_PARAMS); float v = p == RES_MODES ? 1 + fr() * 31 : fr(); set3(p, v); }
        }
        res_process(&R, a, 64); rxy_process(&X, b, 64); rxy_process(&X0, c, 64);
        take(&X, ax); take(&X0, a0);
        for (int i = 0; i < 64; i++){ const double d = (double)a[i] - b[i]; ed += d * d; er += (double)a[i] * a[i]; ex += (double)b[i] * b[i]; }
    }
    *db = 10 * log10(ed / (er + 1e-30) + 1e-30); lvl = 10 * log10((ex + 1e-30) / (er + 1e-30));
}
int main(void){
    /* option index (from RXY_OPT_LEANBUILD) and value; -1: every option on (Shimmer 4 osc, newest 2, budget 48) */
    struct { const char *n; int o; float v; } T[] = {
        {"none", 99, 0}, {"Lean build", 0, 1}, {"Body cache", 1, 1}, {"Scan glide", 2, 1}, {"Type glide", 3, 1},
        {"Shim PAF table", 4, 1.0f/7}, {"Shim ModFM", 4, 2.0f/7}, {"Shim wavetable", 4, 3.0f/7}, {"Shim body", 4, 4.0f/7},
        {"Shimmer 2 osc", 4, 5.0f/7}, {"Shimmer 4 osc", 4, 6.0f/7}, {"Shimmer 6 osc", 4, 1}, {"Motion tables", 5, 1},
        {"Silent voices", 6, 1}, {"Soft clip", 7, 1}, {"Body grid", 8, 1}, {"Shim newest 2", 9, 0.5f},
        {"Shim newest 1", 9, 1}, {"Budget 64", 10, 0.33f}, {"Budget 48", 10, 0.67f}, {"Budget 32", 10, 1},
        {"16-bit highs", 11, 1}, {"Strike tables", 12, 1}, {"ALL (first 8)", -2, 0}, {"ALL", -1, 0}, {"ALL, wavetable", -3, 0} };
    const char *wls[] = { "default chords", "16 modes, Scan 80, Ripple, Spin", "random knobs" };
    const int NO = RXY_NUM_PARAMS - RXY_OPT_LEANBUILD, NT = (int)(sizeof T / sizeof T[0]);
    for (int wl = 0; wl < 3; wl++){
        printf("\n== %s ==\n%-15s %8s %8s %18s %18s\n", wls[wl], "option", "diff dB", "level", "mean % (off->on)", "worst % (off->on)");
        for (int t = 0; t < NT; t++){
            float opt[32] = {0};
            if (T[t].o >= 0 && T[t].o < NO) opt[T[t].o] = T[t].v;
            else if (T[t].o < 0){ const int lim = T[t].o == -2 ? 8 : NO; for (int j = 0; j < lim; j++) opt[j] = 1;
                opt[4] = T[t].o == -3 ? 3.0f / 7 : 6.0f / 7; if (lim > 9) opt[9] = 0.5f; if (lim > 10) opt[10] = 0.67f; }
            double db; acc ax = {0}, a0 = {0};
            run(wl, opt, &db, &ax, &a0);
            printf("%-15s %8.1f %+8.1f %8.2f -> %5.2f %8.2f -> %5.2f\n", T[t].n, db, lvl, a0.sum / a0.n, ax.sum / ax.n, a0.worst, ax.worst);
        }
    }
    return 0;
}
