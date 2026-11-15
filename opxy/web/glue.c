/* WebAssembly glue: the reference engine (r_*) and the OP-XY prototype (x_*) side by side, with a rough
 * device-cost estimate per voice for each (see est_* below). */
#include "resonator.h"
#include "resonator_xy.h"
#include <string.h>
void *memset(void *d, int c, size_t n){ unsigned char *p = d; while (n--) *p++ = (unsigned char)c; return d; }
void *memcpy(void *d, const void *s, size_t n){ unsigned char *p = d; const unsigned char *q = s; while (n--) *p++ = *q++; return d; }
#define EXPORT(n) __attribute__((export_name(#n)))

/* Cost model, per voice per 64-sample block, in Blackfin instructions, from OPXY_CONSTRAINTS.md's counted table
 * (Hollow's host model): a running mode ~650, Shimmer ~6,300, output stage ~550, strike noise ~1,500 while it
 * runs, a body build ~9,500, envelope and control ~300. Device cycles came out 2-3x the count: x2.5 here, plus
 * stock's own ~4,600 cycles per voice. Checked against Hollow's measured runs: Shimmer 50 ~5.0% (measured 4.5-4.9%),
 * Shimmer 0 ~2.3% (2.5%), a note-on block ~9.7% (9.5-9.8%).
 * The prototype's estimate (est_x) changes as its structure changes. */
#define BLOCK_CYCLES 580352.0f
#define CPI 2.5f
#define STOCK 4600.0f
typedef struct { float sum, n, worst; } costacc;
static void acc_add(costacc *a, float pct){ a->sum += pct; a->n += 1.0f; if (pct > a->worst) a->worst = pct; }

static res_engine R; static rxy_engine X;
static float OUT_R[128], OUT_X[128];

static costacc AR, AX;
static int seenR[RES_VOICES][2], seenX[RXY_VOICES][2];   /* slot ids already counted as built */

static int modes_running_r(const res_voice *v){ int n = 0; for (int s = 0; s < 2; s++){ const res_slot *sd = &v->sl[s];
    for (int k = 0; k < sd->top; k++) if (sd->b[k] != 0.0f || sd->x[k] * sd->x[k] + sd->y[k] * sd->y[k] >= 1e-14f) n++; } return n; }
static int modes_running_x(const rxy_voice *v){ int n = 0; for (int s = 0; s < 2; s++){ const rxy_slot *sd = &v->sl[s];
    for (int k = 0; k < sd->top; k++) if (sd->b[k] != 0.0f || sd->x[k] * sd->x[k] + sd->y[k] * sd->y[k] >= 1e-14f) n++; } return n; }

/* one block of each engine, with its cost; builds = bodies built this block, spread over the voices that built */
static void block_r(float *out){
    int rebuild = R.dirty > 1;
    res_process(&R, out, 64);
    for (int i = 0; i < RES_VOICES; i++){ const res_voice *v = &R.v[i]; if (!v->on) continue;
        float ins = 300 + 550 + 650.0f * (float)modes_running_r(v);
        if (R.paf > 0.005f && v->lE > 0.0f) ins += 6300;
        if (v->pI < v->pN || v->nA > 1e-6f) ins += 1500;
        if (rebuild) for (int s = 0; s < 2; s++) if (v->sl[s].has) ins += 9500;
        for (int s = 0; s < 2; s++) if (v->sl[s].has && v->sl[s].id != seenR[i][s]){ seenR[i][s] = v->sl[s].id; ins += 9500; }
        acc_add(&AR, (ins * CPI + STOCK) / BLOCK_CYCLES * 100.0f); }
}
static void block_x(float *out){
    int rebuild = X.dirty > 1;
    rxy_process(&X, out, 64);
    for (int i = 0; i < RXY_VOICES; i++){ const rxy_voice *v = &X.v[i]; if (!v->on) continue;
        float ins = 300 + 550 + 650.0f * (float)modes_running_x(v);
        if (X.paf > 0.005f && v->lE > 0.0f) ins += 6300;
        if (v->pI < v->pN || v->nA > 1e-6f) ins += 1500;
        if (rebuild) for (int s = 0; s < 2; s++) if (v->sl[s].has) ins += 9500;
        for (int s = 0; s < 2; s++) if (v->sl[s].has && v->sl[s].id != seenX[i][s]){ seenX[i][s] = v->sl[s].id; ins += 9500; }
        acc_add(&AX, (ins * CPI + STOCK) / BLOCK_CYCLES * 100.0f); }
}


EXPORT(init) void w_init(float sr){ res_init(&R, sr); rxy_init(&X, sr); memset(&AR, 0, sizeof AR); memset(&AX, 0, sizeof AX); }
EXPORT(set) void w_set(int p, float v){ res_set(&R, (res_param)p, v); rxy_set(&X, (rxy_param)p, v); }
EXPORT(on) void w_on(int n, float v){ res_note_on(&R, n, v); rxy_note_on(&X, n, v); }
EXPORT(off) void w_off(int n){ res_note_off(&R, n); rxy_note_off(&X, n); }
EXPORT(alloff) void w_alloff(void){ res_all_off(&R); rxy_all_off(&X); }
EXPORT(voices_r) int w_vr(void){ return res_active_voices(&R); }
EXPORT(voices_x) int w_vx(void){ return rxy_active_voices(&X); }
/* n frames (a multiple of 64) of both engines into OUT_R / OUT_X */
EXPORT(process) void w_process(int n){ for (int o = 0; o < n; o += 64){ block_r(OUT_R + o); block_x(OUT_X + o); } }
EXPORT(out_r) float *w_or(void){ return OUT_R; }
EXPORT(out_x) float *w_ox(void){ return OUT_X; }
/* cost since the last call: mean and worst voice-block, % of the device; then reset */
static float CS[4];
EXPORT(cost) float *w_cost(void){ CS[0] = AR.n > 0 ? AR.sum / AR.n : 0; CS[1] = AR.worst; CS[2] = AX.n > 0 ? AX.sum / AX.n : 0; CS[3] = AX.worst;
    memset(&AR, 0, sizeof AR); memset(&AX, 0, sizeof AX); return CS; }
