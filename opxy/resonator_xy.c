/*
 * Resonator engine. See resonator_xy.h for the API and README.md for the design.
 *
 * Signal path, per voice:
 *   strike (a half-sine of the mallet's contact time) + a burst of filtered noise
 *     -> up to 2 x RXY_MAX_MODES decaying sinusoids (magic-circle oscillators; two bodies while crossfading)
 *     + the Shimmer layer (a phase-aligned formant over the note's harmonics)
 *     -> amp envelope
 *   then all voices -> output gain -> a one-block look-ahead limiter.
 * Everything that shapes the bodies is worked out once per block (or when a knob moves), never per sample.
 */
#include "resonator_xy.h"
#include <math.h>
#include <string.h>

#define M      RXY_MAX_MODES
#define NB     6                         /* bodies on the Type knob */
#define RXY_BODIES NB
#define PI_F   3.14159265358979f
#define TWO_PI 6.28318530717959f

/* ---- fixed design values (the mockup's settings, hard-coded) ---- */
#define OUT_GAIN     0.175f              /* the mockup's volume 35 x 0.5 */
#define LIM_THR      0.891f              /* limiter: -1 dBFS */
#define BODY_RING    12.0f               /* a body's longest ring, s (Damping 0) */
#define CEILING_HZ   20000.0f            /* overtones above 0.9 x this fold down by octaves */
#define XF_TIME      0.15f               /* crossfade when a knob moves, s */
#define FIN          8                   /* blocks a body brought into a ringing note fades in over */
#define STEAL_FADE   64                  /* samples a stolen voice fades out over */
#define SCAN_TOP_MAX 24.0f               /* Scan's spotlight stops at 24x the note */

/* Estimated OP-XY instructions per voice per 64-sample block, by part (README: from Hollow's counted table on the
   Blackfin, which came out at 2-3 device cycles each). Only an estimate, to compare the toggles; the profiler decides. */
#define C_BASE      300                  /* envelope, control */
#define C_OUT       550                  /* output stage with the look-ahead limiter */
#define C_OUT_SOFT  150                  /* output stage with the soft clip */
#define C_MODE      650                  /* one magic-circle mode (9 a sample + set-up) */
#define C_MODE_IN   800                  /* ... while the strike feeds it */
#define C_PAF       6300                 /* the Shimmer PAF layer */
#define C_STRIKE    1500                 /* strike pulse and noise, while they last */
#define C_SILENT    150                  /* a voice with nothing left to play */
#define C_BUILD0    300                  /* building a body: fixed part */
#define C_BUILD_K   230                  /*   per mode built (log/exp interpolation, spread, warp, spotlight) */
#define C_TUNE_K    150                  /*   per mode tuned (catch stops) */
#define C_GEO0      200                  /* a body's per-note geometry (fold, decays, angles): fixed part */
#define C_GEO_K     300                  /*   per mode */
#define C_CACHE_HIT 300                  /* copying a cached body */
#define C_RIP_K     250                  /* Ripple per mode per block (pow, cos) */
#define C_RIP_K_TAB 60                   /*   from a table */
#define C_SPIN_K    100                  /* Spin per mode per block (sin) */
#define C_SPIN_K_TAB 40                  /*   from a table */
#define C_WHOOP_K   90                   /* Whoop per mode per block */
#define C_SCANG_K   120                  /* Scan glide: new spotlight gains, per mode, when the focus moves */
#define C_TAB_K     100                  /* a body from the grid: per mode (4 corners, 3 values, 2 exps) */
#define C_MODE_Q15  400                  /* a mode in 16 bits, two at once on the dual MAC */
#define C_STRIKE_TAB 500                 /* the strike from tables (no sinf, no random numbers) */
#define C_WAVE      1400                 /* Shimmer from wavetables: 2 interpolated reads a sample */
#define C_COPY0     200                  /* Scan copy: copying the body and geometry, fixed part ... */
#define C_COPY_K    150                  /*   ... and per mode (the spotlight gains again, the geometry copied) */
#define C_LINK_K    150                  /* Scan link: the second body's share of a mode, 2 multiply-adds a sample */
#define C_BUDGET_K  10                   /* the mode budget: per running mode (levels, pick the quietest) */
#define GRID_T 21                        /* body grid: Type 0..5 in quarter steps */
#define GRID_B 17                        /* ... Bloom 0..1 in sixteenths */

/* overtone ratios of the six bodies (modes 1..12 as in the mockup; 13..32 their physical continuation) */
static const float V2_RATIO[RXY_BODIES][RXY_MAX_MODES] = {
    { 1.0f, 1.17f, 1.33f, 1.49f, 1.64f, 1.79f, 1.93f, 2.07f, 2.2f, 2.33f, 2.46f, 2.58f, 2.696f, 2.809f, 2.919f, 3.025f, 3.128f, 3.228f, 3.325f, 3.419f, 3.51f, 3.598f, 3.684f, 3.767f, 3.848f, 3.926f, 4.002f, 4.076f, 4.147f, 4.216f, 4.283f, 4.348f },
    { 1.0f, 1.594f, 2.136f, 2.296f, 2.653f, 2.918f, 3.156f, 3.501f, 3.6f, 3.652f, 4.06f, 4.154f, 4.23f, 4.601f, 4.61f, 4.832f, 4.903f, 5.084f, 5.131f, 5.412f, 5.54f, 5.553f, 5.651f, 5.977f, 6.019f, 6.153f, 6.163f, 6.209f, 6.483f, 6.529f, 6.669f, 6.746f },
    { 1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 7.0f, 8.0f, 9.0f, 10.0f, 11.0f, 12.0f, 13.0f, 14.0f, 15.0f, 16.0f, 17.0f, 18.0f, 19.0f, 20.0f, 21.0f, 22.0f, 23.0f, 24.0f, 25.0f, 26.0f, 27.0f, 28.0f, 29.0f, 30.0f, 31.0f, 32.0f },
    { 1.0f, 2.756f, 5.404f, 8.933f, 13.34f, 18.64f, 24.81f, 31.87f, 39.81f, 48.6f, 58.3f, 68.9f, 80.4f, 92.75f, 105.98f, 120.1f, 135.1f, 150.98f, 167.74f, 185.39f, 203.91f, 223.32f, 243.62f, 264.79f, 286.85f, 309.79f, 333.61f, 358.31f, 383.9f, 410.36f, 437.71f, 465.95f },
    { 1.0f, 3.99f, 9.92f, 18.0f, 28.0f, 40.0f, 54.0f, 70.0f, 88.0f, 108.0f, 130.0f, 154.0f, 180.0f, 208.0f, 238.0f, 270.0f, 304.0f, 340.0f, 378.0f, 418.0f, 460.0f, 504.0f, 550.0f, 598.0f, 648.0f, 700.0f, 754.0f, 810.0f, 868.0f, 928.0f, 990.0f, 1054.0f },
    { 1.0f, 6.267f, 17.55f, 34.39f, 56.84f, 84.91f, 118.6f, 157.9f, 202.7f, 253.1f, 309.1f, 370.6f, 438.6f, 511.6f, 590.2f, 674.4f, 764.2f, 859.7f, 960.7f, 1067.4f, 1179.7f, 1297.6f, 1421.1f, 1550.2f, 1684.9f, 1825.3f, 1971.2f, 2122.8f, 2280.0f, 2442.8f, 2611.3f, 2785.3f }
};
/* levels as struck (13..32: each row's own fall-off continued) */
static const float V2_GAIN[RXY_BODIES][RXY_MAX_MODES] = {
    { 1.0f, 0.85f, 0.8f, 0.75f, 0.7f, 0.65f, 0.6f, 0.55f, 0.5f, 0.46f, 0.42f, 0.38f, 0.35481f, 0.3328f, 0.31345f, 0.29648f, 0.2814f, 0.26792f, 0.25583f, 0.24494f, 0.23511f, 0.22621f, 0.21802f, 0.21058f, 0.2037f, 0.19743f, 0.19161f, 0.18621f, 0.18126f, 0.17666f, 0.17237f, 0.16837f },
    { 1.0f, 0.8f, 0.65f, 0.6f, 0.5f, 0.45f, 0.4f, 0.35f, 0.32f, 0.3f, 0.28f, 0.26f, 0.25299f, 0.22289f, 0.22223f, 0.20703f, 0.20253f, 0.19176f, 0.18912f, 0.17452f, 0.16848f, 0.16789f, 0.16352f, 0.15027f, 0.14869f, 0.14384f, 0.14348f, 0.14189f, 0.13295f, 0.13154f, 0.1274f, 0.12521f },
    { 1.0f, 0.6f, 0.45f, 0.36f, 0.3f, 0.26f, 0.23f, 0.2f, 0.18f, 0.16f, 0.15f, 0.14f, 0.13f, 0.12137f, 0.11386f, 0.10725f, 0.1014f, 0.09617f, 0.09147f, 0.08723f, 0.08337f, 0.07986f, 0.07664f, 0.07368f, 0.07094f, 0.06841f, 0.06606f, 0.06387f, 0.06183f, 0.05992f, 0.05813f, 0.05644f },
    { 1.0f, 0.75f, 0.55f, 0.42f, 0.33f, 0.27f, 0.22f, 0.18f, 0.15f, 0.13f, 0.11f, 0.1f, 0.08862f, 0.07924f, 0.07139f, 0.06473f, 0.05904f, 0.05412f, 0.04984f, 0.04608f, 0.04277f, 0.03984f, 0.03721f, 0.03486f, 0.03275f, 0.03083f, 0.0291f, 0.02751f, 0.02607f, 0.02474f, 0.02353f, 0.0224f },
    { 1.0f, 0.55f, 0.3f, 0.18f, 0.12f, 0.09f, 0.07f, 0.06f, 0.05f, 0.04f, 0.04f, 0.03f, 0.02659f, 0.02378f, 0.02142f, 0.01943f, 0.01773f, 0.01626f, 0.01498f, 0.01386f, 0.01287f, 0.01199f, 0.01121f, 0.01051f, 0.00987f, 0.0093f, 0.00878f, 0.00831f, 0.00788f, 0.00748f, 0.00711f, 0.00678f },
    { 1.0f, 0.6f, 0.3f, 0.14f, 0.07f, 0.04f, 0.03f, 0.02f, 0.02f, 0.01f, 0.01f, 0.01f, 0.00838f, 0.00712f, 0.00613f, 0.00533f, 0.00467f, 0.00412f, 0.00367f, 0.00328f, 0.00296f, 0.00267f, 0.00243f, 0.00222f, 0.00203f, 0.00187f, 0.00172f, 0.00159f, 0.00148f, 0.00137f, 0.00128f, 0.0012f }
};

/* ring, as a share of BODY_RING: fundamental, 1st overtone, the rest */
static const float V2_RING[NB][3] = { {0.60f,0.50f,0.45f}, {0.10f,0.07f,0.05f}, {0.45f,0.35f,0.25f},
                                      {0.90f,0.60f,0.40f}, {0.75f,0.30f,0.15f}, {0.90f,0.20f,0.08f} };
/* where each body sits on the Type knob (measured equal steps of change) */
static const float TYPE_AT[NB] = { 0.0f, 0.32f, 0.54f, 0.76f, 0.90f, 0.99f };

static float clampf(float x, float a, float b);
/* a mode's state is expressed for angle th; keep its coefficients with it */
static inline void set_angle(rxy_slot *sd, int k, float th){ sd->th[k] = th; sd->e2[k] = 2.0f * sinf(0.5f * th); sd->ch[k] = cosf(0.5f * th); }
static float clampf(float x, float a, float b){ return x < a ? a : x > b ? b : x; }
static const int   WHOOP_STOPS[5] = { 24, 19, 12, 7, 0 };
static float smooth01(float a){ return a * a * (3.0f - 2.0f * a); }

/* ---------------------------------------------------------------------------------------------------- */
/* sine table (one turn = 1.0), for the Shimmer layer */
#define SIN_N 2048
static float SIN_T[SIN_N + 1];
static int   sin_ready = 0;
static void sin_init(void){
    if (sin_ready) return;
    for (int i = 0; i <= SIN_N; i++) SIN_T[i] = (float)sin(6.283185307179586 * i / SIN_N);
    sin_ready = 1;
}
static inline float sin_turn(float ph){          /* ph in [0, 1) */
    float x = ph * SIN_N; int i = (int)x; float f = x - (float)i;
    if (i >= SIN_N){ i = SIN_N - 1; f = 1.0f; }
    return SIN_T[i] + (SIN_T[i + 1] - SIN_T[i]) * f;
}

/* ---------------------------------------------------------------------------------------------------- */
/* Tune: stops caught on octaves and pure fifths (701.955 cents) above the note, never the note itself.     */
#define CT_N 40
static float CT_C[CT_N]; static int CT_K[CT_N]; static int ct_n = 0;   /* K: 0 note, 1 fifth, 2 octave */
static void ct_init(void){
    if (ct_n) return;
    int n = 0; CT_C[n] = 0.0f; CT_K[n++] = 0;
    for (int o = 0; o <= 19200 && n < CT_N - 1; o += 1200){
        if (o){ CT_C[n] = (float)o; CT_K[n++] = 2; }
        CT_C[n] = (float)o + 701.955f; CT_K[n++] = 1;
    }
    ct_n = n;   /* already in order: o, o + 701.955, o + 1200, ... */
}
typedef struct { float o, f, r; } catch_stop;
static const catch_stop STOPS[5] = { {0,0,0}, {50,50,0.3f}, {50,250,0.3f}, {250,250,0.3f}, {600,40,0.15f} };

/* one stop: each overtone (cents above the note) caught by the octave or fifth within reach, or left alone */
static void catch_stop_apply(const float *cs, int n, const catch_stop *Z, float *res){
    float occ[CT_N]; memset(occ, 0, sizeof occ);
    const float rb = 1.0f + Z->r;
    res[0] = cs[0];
    for (int k = 1; k < n; k++){
        const float c = cs[k];
        int i = 0; while (i < ct_n - 1 && CT_C[i + 1] <= c) i++;
        const int lo = i, hi = i + 1 < ct_n ? i + 1 : i;
        const float gap = fmaxf(1.0f, CT_C[hi] - CT_C[lo]);
        float R[2]; const int t2[2] = { lo, hi };
        for (int j = 0; j < 2; j++){
            const int t = t2[j];
            if (CT_K[t] == 0){ R[j] = 0.0f; continue; }
            const float z = CT_K[t] == 2 ? Z->o : Z->f, so = occ[t];
            R[j] = rb * (z * (1.0f - so) + fminf(z, 40.0f) * so);
        }
        const float tot = (R[0] + R[1]) > 0.0f ? R[0] + R[1] : 1.0f;
        const float rl = fminf(R[0], 0.96f * gap * R[0] / tot), rh = fminf(R[1], 0.96f * gap * R[1] / tot);
        float st = 0.0f, best = c; int tg = -1;
        const float rr2[2] = { rl, rh }, dd[2] = { c - CT_C[lo], CT_C[hi] - c };
        for (int j = 0; j < 2; j++){
            const float r = rr2[j], d = dd[j];
            if (r <= 0.0f || d >= r) continue;
            const float z = r / rb, b = r - z, sv = d <= z ? 1.0f : 1.0f - (d - z) / b;
            if (sv > st){ st = sv; tg = t2[j]; best = c + (CT_C[t2[j]] - c) * sv; }
        }
        if (tg >= 0 && st > occ[tg]) occ[tg] = st;
        res[k] = best;
    }
    for (int k = 2; k < n; k++){
        if (res[k] < res[k - 1]) res[k] = res[k - 1];
        const float g = res[k] - res[k - 1];
        if (g < 40.0f) res[k] = res[k - 1] + fmaxf(0.0f, g * (g - 20.0f) / 20.0f);   /* near-unisons drawn onto one note */
    }
}
static void tune_body(rxy_body *s, float u){
    if (!(u > 0.005f)) return;
    const float x = fminf(4.0f, fmaxf(0.0f, u) * 4.0f * 1.0001f);
    const int i = (int)fminf(3.0f, floorf(x));
    const float a = smooth01(clampf((x - (float)i - 0.18f) / 0.64f, 0.0f, 1.0f));      /* a detent at each stop */
    float cs[M], A[M], B[M];
    const int n = s->used;
    for (int k = 0; k < n; k++) cs[k] = 1200.0f * log2f(s->ratio[k]);
    if (i == 0) memcpy(A, cs, sizeof(float) * n); else catch_stop_apply(cs, n, &STOPS[i], A);
    catch_stop_apply(cs, n, &STOPS[i + 1], B);
    float last = 0.0f;
    for (int k = 1; k < n; k++){
        float c = (1.0f - a) * A[k] + a * B[k];
        if (c < last) c = last;
        if (c - last < 3.0f) c = last;
        last = c; s->ratio[k] = exp2f(c / 1200.0f);
    }
}

/* ---------------------------------------------------------------------------------------------------- */
/* a body: Type (between two of the six), Bloom (spread and warp), Scan's spotlight, then Tune */
static void spot_core(float top, float scan, float *R, float *wd){
    *R = powf(top, 0.93f * scan);
    *wd = clampf(0.3f * log2f(fmaxf(1.05f, top)), 0.09f, 0.5f);
}
/* a body's shape before Scan and Tune: Type (between two of the six), then Bloom (spread and warp). Modes [0, kmax). */
static void body_shape(float typePos, float bloom, int count, int kmax, float *r, float *g, float *tm){
    const float pos = clampf(typePos, 0.0f, (float)(NB - 1));
    const int i = pos >= NB - 1 ? NB - 2 : (int)pos;
    const float f = pos - (float)i;
    const float sv = bloom, wv = 0.5f + 0.4f * (1.0f - 2.0f * bloom);           /* Bloom: Spread up, Warp across */
    const float sp = exp2f((sv - 0.5f) * 2.0f * 1.585f);                         /* Spread x0.33 .. x3 */
    const float wp = (wv - 0.5f) * 3.0f;                                          /* Warp -1.5 .. 1.5 */
    const int N = count < 2 ? 2 : count;
    for (int k = 0; k < kmax; k++){
        r[k] = expf((1.0f - f) * logf(V2_RATIO[i][k]) + f * logf(V2_RATIO[i + 1][k]));
        g[k] = (1.0f - f) * V2_GAIN[i][k] + f * V2_GAIN[i + 1][k];
        const int rk = k < 2 ? k : 2;
        tm[k] = expf((1.0f - f) * logf(V2_RING[i][rk]) + f * logf(V2_RING[i + 1][rk]));
    }
    for (int k = 1; k < kmax; k++) r[k] = 1.0f + (r[k] - 1.0f) * sp;
    if (fabsf(wp) > 1e-4f && N > 2){                    /* the gaps re-weighted low to high, the span kept */
        float gap[M], sum = 0.0f; const float top = r[N - 1];
        for (int k = 1; k < kmax; k++){
            const float u = fminf(1.0f, (float)(k - 1) / (float)(N - 2));
            gap[k] = (r[k] - r[k - 1]) * expf(wp * (2.0f * u - 1.0f));
            if (k < N) sum += gap[k];
        }
        const float sc = (top - 1.0f) / sum;
        for (int k = 1; k < kmax; k++) r[k] = r[k - 1] + gap[k] * sc;
    }
}
/* the rest of a body: Scan's spotlight in log frequency at top^(0.93 scan), the fundamental kept a little; then Tune */
static void body_finish(rxy_body *s, const float *r, const float *g, int count, int kmax, float scan, float tune){
    const float top0 = r[count - 1 < 1 ? 1 : count - 1], top = fminf(top0, SCAN_TOP_MAX);
    float R, wd; spot_core(top, scan, &R, &wd);
    float e = 0.0f;
    for (int k = 0; k < M; k++){
        float gk = 0.0f;
        if (k < kmax){ s->ratio[k] = r[k]; s->rb[k] = r[k]; s->gb[k] = g[k]; }
        if (k < count){
            const float q = log2f(r[k] / R) / wd;
            gk = g[k] * (0.04f + expf(-q * q) + (k == 0 ? 0.12f : 0.0f));
        }
        s->gain[k] = gk; e += gk * gk;
    }
    const float norm = 1.0f / sqrtf(e + 1e-6f);
    for (int k = 0; k < M; k++) s->gain[k] *= norm;
    s->used = count; s->spTop = top;
    tune_body(s, tune);
}
/* a body built from scratch. lean: only the modes in use are worked out (the rest are never read).
   Returns how many modes it worked out. */
static int build_body(rxy_body *s, float typePos, float bloom, float scan, float tune, int modes, int lean){
    const int count = modes < 1 ? 1 : modes > M ? M : modes;
    const int N = count < 2 ? 2 : count;
    const int kmax = lean ? N : M;
    float r[M], g[M];
    body_shape(typePos, bloom, count, kmax, r, g, s->tmul);
    body_finish(s, r, g, count, kmax, scan, tune);
    return kmax;
}
/* the body grid: every Type x Bloom point's shape worked out ahead, for the current mode count (on the device: when
   Modes changes, outside the audio callback) */
static void grid_build(rxy_engine *e, int count){
    const int N = count < 2 ? 2 : count;
    float r[M], g[M], tm[M];
    for (int ti = 0; ti < GRID_T; ti++) for (int bi = 0; bi < GRID_B; bi++){
        body_shape((float)ti * 0.25f, (float)bi / (float)(GRID_B - 1), count, N, r, g, tm);
        float (*c)[M] = e->grid[ti * GRID_B + bi];
        for (int k = 0; k < N; k++){ c[0][k] = logf(r[k]); c[1][k] = g[k]; c[2][k] = logf(tm[k]); }
    }
    e->gN = count;
}
/* a body from the grid: its shape read between the four nearest points, then Scan and Tune as usual */
static void tab_body(rxy_engine *e, rxy_body *s, float typePos, float bloom, float scan, float tune, int modes){
    const int count = modes < 1 ? 1 : modes > M ? M : modes;
    const int N = count < 2 ? 2 : count;
    if (e->gN != count) grid_build(e, count);
    const float px = clampf(typePos, 0.0f, (float)(NB - 1)) * 4.0f, py = clampf(bloom, 0.0f, 1.0f) * (float)(GRID_B - 1);
    int ti = (int)px, bi = (int)py; if (ti > GRID_T - 2) ti = GRID_T - 2; if (bi > GRID_B - 2) bi = GRID_B - 2;
    const float fx = px - (float)ti, fy = py - (float)bi;
    const float w00 = (1 - fx) * (1 - fy), w10 = fx * (1 - fy), w01 = (1 - fx) * fy, w11 = fx * fy;
    float (*c00)[M] = e->grid[ti * GRID_B + bi], (*c01)[M] = e->grid[ti * GRID_B + bi + 1];
    float (*c10)[M] = e->grid[(ti + 1) * GRID_B + bi], (*c11)[M] = e->grid[(ti + 1) * GRID_B + bi + 1];
    float r[M], g[M];
    for (int k = 0; k < N; k++){
        r[k] = expf(w00 * c00[0][k] + w10 * c10[0][k] + w01 * c01[0][k] + w11 * c11[0][k]);
        g[k] = w00 * c00[1][k] + w10 * c10[1][k] + w01 * c01[1][k] + w11 * c11[1][k];
        s->tmul[k] = expf(w00 * c00[2][k] + w10 * c10[2][k] + w01 * c01[2][k] + w11 * c11[2][k]);
    }
    r[0] = 1.0f;
    body_finish(s, r, g, count, N, scan, tune);
}
/* the strike gains a body would have with Scan's focus at scan (its spotlight alone recomputed) */
static void spot_gains(const rxy_body *s, float scan, float *out){
    float R, wd; spot_core(s->spTop, scan, &R, &wd);
    float e = 0.0f;
    for (int k = 0; k < s->used; k++){
        const float q = log2f(s->rb[k] / R) / wd;
        out[k] = s->gb[k] * (0.04f + expf(-q * q) + (k == 0 ? 0.12f : 0.0f)); e += out[k] * out[k];
    }
    const float norm = 1.0f / sqrtf(e + 1e-6f);
    for (int k = 0; k < s->used; k++) out[k] *= norm;
}

/* ---------------------------------------------------------------------------------------------------- */
/* motion */
static float whoop_factor(float u, float t){
    /* The pitch steps onto the note through fifths and octaves (24, 19, 12, 7, 0 semitones: the last 1 to 4 stops),
       holding each for D and gliding to the next over G. The knob sets how many steps, with a detent on each count
       (the middle of each quarter of the knob's travel, where the counts sat before); between two counts the extra
       first stop grows in, both its interval and its time, so turning the knob morphs one count into the next. */
    const float a = fabsf(u - 0.5f) * 2.0f;
    if (a < 0.04f) return 1.0f;
    const float w = (a - 0.04f) / 0.96f;
    const float x = clampf(1.0f + (w - 0.125f) * 4.0f, 1.0f, 4.0f);
    int i = (int)x; if (i > 3) i = 3;
    const float st = (float)i + smooth01(clampf((x - (float)i - 0.25f) / 0.5f, 0.0f, 1.0f));   /* steps, 1..4 */
    int n = (int)ceilf(st - 1e-6f); if (n < 1) n = 1;
    const float f = st - (float)(n - 1);              /* how far the first stop has grown in (1: fully) */
    const int *S = WHOOP_STOPS + (4 - n);
    const float D = 0.11f - 0.05f * a, G = 0.03f, dir = u < 0.5f ? 1.0f : -1.0f;
    const float d0 = D * f;                           /* the first stop's time */
    float from, to, local, len;
    if (t < d0){ from = (float)S[1] + ((float)S[0] - (float)S[1]) * f; to = (float)S[1]; local = t; len = d0; }
    else {
        const float seg = (t - d0) / D; const int j = (int)floorf(seg);
        if (j >= n - 1) return 1.0f;
        from = (float)S[j + 1]; to = (float)S[j + 2]; local = (seg - (float)j) * D; len = D;
    }
    const float g = fminf(G, len), gg = smooth01(clampf((local - (len - g)) / g, 0.0f, 1.0f));
    return exp2f(dir * (from + (to - from) * gg) / 12.0f);
}
static int whoop_on(float u){ return fabsf(u - 0.5f) * 2.0f >= 0.04f; }
typedef struct { float d, rate, ph; } spin_c;   /* Spin's depth (26 dB x u^0.45), rate (2 .. 16 Hz) and step between overtones */
static spin_c spin_consts(float u){ spin_c c; c.d = 1.0f - powf(10.0f, -26.0f * powf(u, 0.45f) / 20.0f); c.rate = 2.0f * powf(8.0f, u); c.ph = 1.0f + 1.6f * u; return c; }
static float spin_level(const spin_c *c, int k, double ph){   /* ph: the LFO's phase in turns */
    return (1.0f - c->d * (0.5f + 0.5f * sinf(TWO_PI * (float)ph - c->ph * (float)k))) / (1.0f - 0.5f * c->d);
}
static float ripple_rate(float u){ return 1.5f * powf(7.0f / 1.5f, u); }
static float ripple_mean(float sh){
    float m = 0.0f; for (int i = 0; i < 64; i++) m += powf(0.5f + 0.5f * cosf(TWO_PI * (float)i / 64.0f), sh);
    return m / 64.0f;
}
/* scan focus at t seconds into a note: 0..50 held; 51..99 sweeping down from the top to a quarter */
static float sweep_tau(float Q){ const float u = fminf(99.0f, Q * 100.0f); return u > 50.0f ? 2.0f * powf(0.0075f, (u - 50.0f) / 49.0f) : INFINITY; }
static float scan_at(float Q, float t){
    const float u = fminf(99.0f, Q * 100.0f);
    if (u <= 50.0f) return u / 50.0f;
    return 0.25f + 0.75f * expf(-t / sweep_tau(Q));
}

/* ---------------------------------------------------------------------------------------------------- */
static float envT_atk(float a){ return 0.0005f * powf(4000.0f, a); }
static float envT_dr(float d){ return 0.02f * powf(500.0f, d); }
static float note_hz(int n){ return 440.0f * exp2f((float)(n - 69) / 12.0f); }
static float rnd(rxy_engine *e){ e->seed = e->seed * 1664525u + 1013904223u; return (float)((double)e->seed / 2147483648.0 - 1.0); }
static float mallet(float f, float tc){     /* the half-sine strike's spectrum at f, relative */
    const float u = 2.0f * f * tc;
    return fabsf(u - 1.0f) < 1e-6f ? PI_F / 4.0f : cosf(PI_F * f * tc) / (1.0f - u * u);
}

static void derive(rxy_engine *e){
    const float *K = e->knob;
    /* Type: the knob's 0..1 onto the six bodies, by TYPE_AT */
    const float s = clampf(K[RXY_TYPE], 0.0f, 1.0f); int i = 0;
    while (i < NB - 2 && s > TYPE_AT[i + 1]) i++;
    e->typePos = fminf((float)(NB - 1), (float)i + (s - TYPE_AT[i]) / (TYPE_AT[i + 1] - TYPE_AT[i]));
    e->stretch = clampf(K[RXY_BLOOM], 0.0f, 1.0f);
    e->tune = clampf(K[RXY_TUNE], 0.0f, 1.0f);
    e->paf = clampf(K[RXY_SHIMMER], 0.0f, 1.0f);
    e->rippleT = clampf(K[RXY_RIPPLE], 0.0f, 1.0f);
    e->spinT = clampf(K[RXY_SPIN], 0.0f, 1.0f);
    e->whoop = 1.0f - clampf(K[RXY_WHOOP], 0.0f, 1.0f);   /* the knob mirrored: below 50 from below, above from above */
    e->scanK = clampf(K[RXY_SCAN], 0.0f, 1.0f);
    e->scan = e->scanK <= 0.5f ? e->scanK / 0.5f : 1.0f;          /* where a note's spotlight starts */
    int m = (int)lrintf(K[RXY_MODES]); e->modes = m < 1 ? 1 : m > M ? M : m;
    { const float r = clampf(K[RXY_ROOT], 0.0f, 1.0f); e->root = r * r; }   /* squared: an even fade by ear; 1 is exactly as designed */
    e->o_lean = K[RXY_OPT_LEANBUILD] > 0.5f; e->o_cache = K[RXY_OPT_CACHE] > 0.5f; e->o_scan = K[RXY_OPT_SCANGLIDE] > 0.5f;
    e->o_glide = K[RXY_OPT_TYPEGLIDE] > 0.5f; e->o_mtab = K[RXY_OPT_MOTIONTAB] > 0.5f; e->o_silent = K[RXY_OPT_SILENT] > 0.5f;
    e->o_soft = K[RXY_OPT_SOFTCLIP] > 0.5f;
    e->o_wave = K[RXY_OPT_SHIMMER] > 0.5f; e->o_link = K[RXY_OPT_SCANLINK] > 0.5f; e->o_copy = K[RXY_OPT_SCANCOPY] > 0.5f;
    e->o_tab = K[RXY_OPT_BODYTAB] > 0.5f; e->o_q15 = K[RXY_OPT_Q15] > 0.5f; e->o_stab = K[RXY_OPT_STRIKETAB] > 0.5f;
    e->o_shv = K[RXY_OPT_SHIMVOICES] < 0.25f ? 0 : K[RXY_OPT_SHIMVOICES] < 0.75f ? 2 : 1;
    { const float o = K[RXY_OPT_BUDGET]; e->o_budget = o < 1.0f / 6.0f ? 0 : o < 0.5f ? 64 : o < 5.0f / 6.0f ? 48 : 32; }
    e->q15th = TWO_PI * 700.0f / e->sr;
    /* Shimmer's bright strike: a harder mallet, brighter and stronger strike noise */
    if (e->paf > 0.005f){ e->stiff = 0.6f + 0.4f * e->paf; e->color = 0.6f + 0.4f * e->paf; e->noise = 0.08f + 0.22f * e->paf; }
    else { e->stiff = 0.6f; e->color = 0.6f; e->noise = 0.08f; }
}

/* ---------------------------------------------------------------------------------------------------- */
/* a slot's body from the knobs now, but its own Bloom, Type and Scan focus */
static float slot_build(rxy_engine *e, rxy_slot *sd){
    sd->geo = 0;
    if (e->o_cache){                                   /* the same knobs as a body built lately: copy it */
        for (int j = 0; j < 8; j++){ rxy_cached *c = &e->cache[j];
            if (c->ok && c->Y == sd->Y && c->T == sd->T && c->Sc == sd->Sc && c->tune == e->tune && c->modes == e->modes && c->lean == (e->o_lean | e->o_tab << 1)){
                sd->body = c->body; c->stamp = ++e->cstamp; return C_CACHE_HIT; } }
    }
    float cost;
    if (e->o_tab){ tab_body(e, &sd->body, sd->Y, sd->T, sd->Sc, e->tune, e->modes);
        cost = (float)(C_BUILD0 + C_TAB_K * (sd->body.used < 2 ? 2 : sd->body.used) + C_TUNE_K * sd->body.used); }
    else { const int it = build_body(&sd->body, sd->Y, sd->T, sd->Sc, e->tune, e->modes, e->o_lean);
        cost = (float)(C_BUILD0 + C_BUILD_K * it + C_TUNE_K * sd->body.used); }
    if (e->o_cache){                                   /* keep it, in place of the one used longest ago */
        int o = 0; for (int j = 1; j < 8; j++) if (!e->cache[j].ok || (e->cache[o].ok && e->cache[j].stamp < e->cache[o].stamp)) o = j;
        rxy_cached *c = &e->cache[o]; c->ok = 1; c->Y = sd->Y; c->T = sd->T; c->Sc = sd->Sc; c->tune = e->tune; c->modes = e->modes;
        c->lean = e->o_lean | e->o_tab << 1; c->stamp = ++e->cstamp; c->body = sd->body;
    }
    return cost;
}

/* the amplitude^2 a mode holds (its y would swing this far) */
static inline float mode_a2(const rxy_slot *sd, int k){
    const float c = sd->ch[k];
    const float re = (sd->x[k] - sd->y[k] * 0.5f * sd->e2[k]) / (c > 1e-3f ? c : 1e-3f);
    return re * re + sd->y[k] * sd->y[k];
}

/* a slot's modes for this note: frequencies (folded under the ceiling), decays, gains. Only when its body changes. */
static void slot_geometry(rxy_engine *e, rxy_voice *v, rxy_slot *sd){
    const float sr = e->sr, f0 = note_hz(v->note);
    const float ceil = fminf(CEILING_HZ, 0.47f * sr), B = 0.9f * ceil;
    const rxy_body *s = &sd->body;
    const int used = s->used;
    float fq[M], fg[M]; int moved[M], nm = 0;
    for (int k = 0; k < used; k++){                    /* above B an overtone drops by octaves, its level dipping at each fold */
        float f = f0 * s->ratio[k]; fg[k] = 1.0f;
        const float y = log2f(f / B);
        if (y > -0.08f){
            const float d = y < 0.0f ? -y : fminf(y - floorf(y), ceilf(y) - y);
            fg[k] = fminf(1.0f, d / 0.08f);
            if (y > 0.0f){ f = f / exp2f(ceilf(y)); if (k) moved[nm++] = k; }
        }
        fq[k] = fminf(f, 0.49f * sr);
    }
    for (int m = 0; m < nm; m++){                      /* a folded overtone a hair from another: drawn onto it */
        const int k = moved[m]; int best = -1; float bd = 1e9f;
        for (int j = 0; j < used; j++){ if (j == k) continue; const float d = 1200.0f * log2f(fq[k] / fq[j]); if (fabsf(d) < fabsf(bd)){ bd = d; best = j; } }
        const float a = fabsf(bd);
        if (best >= 0 && a < 40.0f) fq[k] = fq[best] * exp2f(copysignf(fmaxf(0.0f, a * (a - 20.0f) / 20.0f), bd) / 1200.0f);
    }
    for (int k = 0; k < used; k++){
        const float f = fq[k];
        sd->f[k] = f;
        sd->gw[k] = fg[k] * (f >= ceil ? 0.0f : fminf(1.0f, (ceil - f) / (0.1f * ceil)));
        sd->ring[k] = fminf(40.0f, fmaxf(0.005f, BODY_RING * s->tmul[k]));
        sd->rr[k] = expf(-6.9078f / (sd->ring[k] * sr));
        sd->r64[k] = powf(sd->rr[k], (float)RXY_BLOCK);
        sd->tb[k] = TWO_PI * f / sr;
        sd->b[k] = s->gain[k];
    }
    for (int k = used; k < M; k++){ sd->b[k] = 0.0f; sd->gw[k] = 0.0f; sd->rr[k] = 0.0f; }
    sd->geo = 1;
    v->cost += (float)(C_GEO0 + C_GEO_K * used);
}

/* tune: each slot's gains from the crossfade weight; a new body is brought in (struck, if the note is ringing) */
static void tune_voice(rxy_engine *e, rxy_voice *v){
    for (int slot = 0; slot < 2; slot++){
        rxy_slot *sd = &v->sl[slot];
        const float w = !sd->has ? 0.0f : !v->xing ? (slot == v->act ? 1.0f : 0.0f)
                      : slot == v->act ? cosf(v->xf * PI_F / 2.0f) : sinf(v->xf * PI_F / 2.0f);
        if (!sd->has || w == 0.0f){                    /* an idle slot: its gains go to 0 over the next block (the end of a
                                                          crossfade fades its last trace out), then the mode loop stops it */
            memset(sd->b, 0, sizeof sd->b); memset(sd->tog, 0, sizeof sd->tog);
            memset(sd->g, 0, sizeof sd->g); memset(sd->rr, 0, sizeof sd->rr); memset(sd->ftg, 0, sizeof sd->ftg);
            sd->bt = -1; sd->geo = 0;
            continue;
        }
        int fresh = 0, inject = 0;
        if (sd->bt != sd->id){                         /* this slot now holds another body */
            sd->bt = sd->id; fresh = 1;
            memset(sd->x, 0, sizeof sd->x); memset(sd->y, 0, sizeof sd->y); memset(sd->og, 0, sizeof sd->og); sd->top = 0; sd->Scg = sd->Sc;
            if (v->t > 0 && v->pI >= v->pN){ inject = 1; sd->fin = FIN; }   /* a ringing note: as if struck with the rest */
            else sd->fin = 0;
        }
        if (!sd->geo || fresh){
            if (sd->gcopy){                            /* Scan copy: frequencies, levels at the ceiling and decays as the other
                                                          slot's (same body, same note); the strike gains are this body's own */
                const rxy_slot *o = &v->sl[1 - slot]; const int u = sd->body.used;
                memcpy(sd->f, o->f, sizeof sd->f); memcpy(sd->gw, o->gw, sizeof sd->gw); memcpy(sd->ring, o->ring, sizeof sd->ring);
                memcpy(sd->rr, o->rr, sizeof sd->rr); memcpy(sd->r64, o->r64, sizeof sd->r64); memcpy(sd->tb, o->tb, sizeof sd->tb);
                for (int k = 0; k < u; k++) sd->b[k] = sd->body.gain[k];
                for (int k = u; k < M; k++){ sd->b[k] = 0.0f; sd->gw[k] = 0.0f; sd->rr[k] = 0.0f; }
                sd->geo = 1; sd->gcopy = 0;
            } else slot_geometry(e, v, sd);
        }
        const rxy_body *s = &sd->body;
        const int used = s->used, oldtop = sd->top;
        for (int k = used; k < M; k++){ sd->tog[k] = 0.0f; sd->g[k] = 0.0f; sd->ftg[k] = 0.0f; }
        for (int k = 0; k < used; k++){
            if (fresh || k >= oldtop){ sd->sg[k] = sd->sgt[k] = 1.0f; sd->gs[k] = s->gain[k]; }   /* struck as built */
            const float ogn = w * sd->gw[k] * sd->sg[k], og = k == 0 ? ogn * e->root : ogn;   /* Root: the fundamental's level (only what is heard) */
            sd->tth[k] = sd->tb[k];                    /* Whoop (motion) re-aims it each block */
            if (k == 0 && slot == v->act) v->lT = sd->ring[0];
            sd->ogu[k] = k == 0 ? sd->gw[k] * sd->sg[k] * e->root : sd->gw[k] * sd->sg[k];
            sd->ftg[k] = og;
            sd->tog[k] = sd->fin > 0 ? og * (1.0f - (float)sd->fin / FIN) : og;
            sd->g[k] = s->gain[k] * ogn;                 /* the level make-up ignores Root, so the overtones stay put */
            if (fresh || k >= oldtop) set_angle(sd, k, sd->tth[k]);   /* a new body, or a mode just brought into use */
            if (inject){                               /* the strike, through the mallet, decayed for the time since */
                const float A = sd->b[k] * v->amp * mallet(sd->f[k], v->tc) * expf(-6.9078f * (float)fmin((double)v->t / e->sr, 1e4) / sd->ring[k]);
                sd->x[k] = A * cosf(0.5f * sd->tth[k]); sd->y[k] = 0.0f; sd->og[k] = 0.0f;
            }
        }
        if (used > sd->top) sd->top = used;
    }
}

/* Scan link. A crossfade for Scan alone brings in a body with the same frequencies and decays as the ringing one,
   only other levels and a fresh phase. Written as z = Re + i y (Re = (x - y e2/2) / ch: the magic circle is a plain
   rotation in these), each new mode is the old one times a fixed complex number kappa, for as long as the crossfade
   lasts. So only the old mode is run, and the new one is heard as og_new Im(kappa z): two more multiply-adds a sample.
   At the crossfade's end the new mode's state is written out from the old one and runs on its own. */
static void link_out(rxy_slot *src, rxy_slot *dst, int k){      /* write dst's mode k out from src's */
    const float e2 = src->e2[k], ch = src->ch[k], x = src->x[k], y = src->y[k];
    const float re = (x - y * 0.5f * e2) / ch;
    const float zr = dst->kr[k] * re - dst->ki[k] * y, zi = dst->kr[k] * y + dst->ki[k] * re;
    dst->th[k] = src->th[k]; dst->e2[k] = e2; dst->ch[k] = ch;
    dst->x[k] = zr * ch + zi * 0.5f * e2; dst->y[k] = zi; dst->lk[k] = 0;
}
static void unlink_voice(rxy_voice *v){
    for (int s = 0; s < 2; s++){ rxy_slot *d = &v->sl[s], *o = &v->sl[1 - s];
        for (int k = 0; k < d->top; k++) if (d->lk[k]) link_out(o, d, k); }
}
static void link_xfade(rxy_voice *v){
    rxy_slot *a = &v->sl[v->act], *o = &v->sl[1 - v->act];
    if (o->T != a->T || o->Y != a->Y || v->pI < v->pN || v->nA > 1e-6f) return;   /* Scan alone, and no strike running */
    const int n = a->top < o->top ? a->top : o->top;
    for (int k = 0; k < n; k++){
        if (a->lk[k] || a->tth[k] != o->tth[k] || a->rr[k] != o->rr[k] || a->rr[k] == 0.0f) continue;
        const float ra = (a->x[k] - a->y[k] * 0.5f * a->e2[k]) / a->ch[k], ia = a->y[k];
        const float ro = (o->x[k] - o->y[k] * 0.5f * o->e2[k]) / o->ch[k], io = o->y[k];
        const float na = ra * ra + ia * ia, no = ro * ro + io * io;
        if (na < 1e-12f || no > 1e6f * na) continue;   /* too quiet to carry the new one */
        o->kr[k] = (ro * ra + io * ia) / na; o->ki[k] = (io * ra - ro * ia) / na;   /* kappa = z_o / z_a */
        o->lk[k] = 1;
    }
}

/* start a crossfade from the active slot to a new body; the new one comes in at the old one's energy */
static void begin_xfade(rxy_engine *e, rxy_voice *v, float T, float Q, float Sc, float Y, float xfT){
    rxy_slot *a = &v->sl[v->act], *o = &v->sl[1 - v->act];
    o->T = T; o->Q = Q; o->Sc = Sc; o->Y = Y; o->id = ++e->sid; o->has = 1;
    if (e->o_copy && T == a->T && Y == a->Y && a->geo && a->body.used == (e->modes < 1 ? 1 : e->modes > M ? M : e->modes)){
        /* Scan alone moved: the ringing body copied, only its spotlight gains worked out again (the same numbers a
           build gives: the spotlight is the build's last step before Tune, and Tune changes only the ratios) */
        o->body = a->body;
        float g[M]; spot_gains(&o->body, Sc, g);
        for (int k = 0; k < o->body.used; k++) o->body.gain[k] = g[k];
        o->gcopy = 1;
        v->cost += (float)(C_COPY0 + C_COPY_K * o->body.used);
    } else { o->gcopy = 0; v->cost += slot_build(e, o); }
    v->xing = 1; v->xf = 0.002f; v->xfT = xfT;
    tune_voice(e, v);
    float eo = 0.0f, ei = 0.0f;
    for (int k = 0; k < a->top; k++) eo += mode_a2(a, k) * a->ogu[k] * a->ogu[k];
    for (int k = 0; k < o->top; k++) ei += mode_a2(o, k) * o->ogu[k] * o->ogu[k];
    if (ei > 1e-20f){ const float g = sqrtf(eo / ei); for (int k = 0; k < o->top; k++){ o->x[k] *= g; o->y[k] *= g; } }
    if (e->o_link) link_xfade(v);
}

static void start_voice(rxy_engine *e, rxy_voice *v, int note, float vel){
    const float sr = e->sr;
    v->on = 1; v->note = note; v->vel = vel; v->gate = 1; v->age = ++e->age;
    v->t = 0; v->sph = 0.0; v->rph = 0.0; v->act = 0; v->xing = 0; v->xf = 0.0f; v->pend = 0; v->fade = 0;
    v->pI = 0; v->pN = 0;
    for (int s = 0; s < 2; s++){ rxy_slot *sd = &v->sl[s]; sd->has = 0; sd->bt = -1; sd->fin = 0; sd->top = 0;
        memset(sd->x, 0, sizeof sd->x); memset(sd->y, 0, sizeof sd->y); memset(sd->lk, 0, sizeof sd->lk); }
    rxy_slot *s0 = &v->sl[0];
    s0->T = e->stretch; s0->Q = e->scanK; s0->Sc = scan_at(e->scanK, 0.0f); s0->Y = e->typePos;
    s0->id = ++e->sid; s0->has = 1; v->cost += slot_build(e, s0);
    v->env = 0.0f; v->stage = 1;
    tune_voice(e, v);
    for (int s = 0; s < 2; s++) memcpy(v->sl[s].og, v->sl[s].tog, sizeof v->sl[s].og);   /* a new note starts on its targets */
    const float tc = 0.003f * powf(0.02f, e->stiff) * (1.25f - 0.5f * vel);              /* mallet contact time */
    /* level per note: made up for what the mallet's roll-off and the ceiling leave */
    float en = 0.0f, em = 0.0f;
    for (int s = 0; s < 2; s++) for (int k = 0; k < v->sl[s].top; k++){
        const float g = v->sl[s].g[k], m = mallet(v->sl[s].f[k], tc);
        en += g * g; em += (g * m) * (g * m);
    }
    const float boost = fminf(1000.0f, 1.0f / sqrtf(en + 1e-9f)) * fminf(14.0f, sqrtf((en + 1e-9f) / (em + 1e-12f)));
    v->pN = (int)lrintf(tc * sr); if (v->pN < 1) v->pN = 1;
    v->pI = 0; v->pA = boost * vel * PI_F / (2.0f * (float)v->pN);
    v->tc = tc; v->amp = boost * vel;
    v->nA = boost * e->noise * vel * 0.25f; v->nD = expf(-1.0f / (sr * (0.003f + tc * 3.0f)));
    v->nC = 1.0f - expf(-TWO_PI * (400.0f * powf(45.0f, e->color)) / sr); v->nLp = 0.0f;
    v->lE = 1.0f; v->lA = 0.0f; v->pph = 0.0; v->lu = e->paf; v->lgate = e->paf > 0.005f ? 1.0f : 0.0f;
    v->lcset = 0; v->lk2 = 0.0f;
    v->shok = 1; v->nI = (v->age * 1237) & 4095;
}

/* ---------------------------------------------------------------------------------------------------- */
/* the other slot has faded out completely (the end of the last crossfade takes one block to fade its trace) */
static int slot_quiet(const rxy_slot *sd){ for (int k = 0; k < sd->top; k++) if (sd->og[k] != 0.0f || sd->tog[k] != 0.0f) return 0; return 1; }

/* Gain glide: the slot's output gains moved so its modes sound as if struck with the gains of its body at Scan
   focus Sc (relative to the gains they were struck with), at the same overall energy as now. */
static void glide_gains(rxy_voice *v, rxy_slot *sd, float Sc){
    float tg[M], r[M], eo = 0.0f, en = 0.0f;
    const int used = sd->body.used;
    spot_gains(&sd->body, Sc, tg);
    for (int k = 0; k < used; k++){
        r[k] = sd->gs[k] > 1e-9f ? tg[k] / sd->gs[k] : 0.0f;
        const rxy_slot *src = sd == &v->sl[0] ? &v->sl[1] : &v->sl[0];
        const float z2 = sd->lk[k] ? (sd->kr[k] * sd->kr[k] + sd->ki[k] * sd->ki[k]) * mode_a2(src, k) : mode_a2(sd, k);   /* Scan link: |kappa z|^2 */
        const float a2 = z2 * sd->gw[k] * sd->gw[k];
        eo += a2 * sd->sg[k] * sd->sg[k]; en += a2 * r[k] * r[k];
    }
    const float nrm = en > 1e-20f && eo > 1e-20f ? sqrtf(eo / en) : 1.0f;
    for (int k = 0; k < used; k++) sd->sgt[k] = r[k] * nrm;
    sd->Scg = Sc; sd->sgm = 1;
    v->cost += (float)(C_SCANG_K * used);
}

/* the gains step a quarter of the way to their targets each block (~5 ms): a detent's jump is heard as a glide */
static int glide_step(rxy_voice *v, rxy_slot *sd){
    if (!sd->sgm) return 0;
    int moving = 0;
    for (int k = 0; k < sd->body.used; k++){
        const float d = sd->sgt[k] - sd->sg[k];
        if (fabsf(d) > 1e-4f * fabsf(sd->sgt[k]) + 1e-7f){ sd->sg[k] += 0.25f * d; moving = 1; } else sd->sg[k] = sd->sgt[k];
    }
    sd->sgm = moving; v->cost += (float)(30 * sd->body.used);
    return 1;
}

/* per block: crossfades running or starting */
static void glide(rxy_engine *e, int n){
    for (int i = 0; i < RXY_VOICES; i++){
        rxy_voice *v = &e->v[i];
        if (!v->on || v->fade) continue;
        const float t = (float)fmin((double)v->t / e->sr, 1e6);
        if (v->xing){
            v->xf += (float)n / (v->xfT * e->sr);
            if (v->xf >= 1.0f){ unlink_voice(v); v->sl[v->act].has = 0; v->act = 1 - v->act; v->xing = 0; v->xf = 0.0f; }
            else if (!e->o_link) unlink_voice(v);       /* switched off mid-crossfade */
            tune_voice(e, v);
        } else if (slot_quiet(&v->sl[1 - v->act])){    /* wait for the last crossfade's trace to fade before reusing its slot */
            rxy_slot *a = &v->sl[v->act];
            const int typeMoved = fabsf(e->stretch - a->T) > 0.004f || fabsf(e->typePos - a->Y) > 0.004f;
            const int scanMoved = fabsf(e->scanK - a->Q) > 0.004f;
            if (e->o_glide && typeMoved){              /* Type/Bloom glide: the body rebuilt in place, the modes slide there */
                a->T = e->stretch; a->Y = e->typePos;
                v->cost += slot_build(e, a);
                tune_voice(e, v);                      /* new frequencies and decays (geometry) */
                glide_gains(v, a, e->o_scan ? a->Scg : a->Sc);
            }
            if (e->o_scan && scanMoved) a->Q = e->scanK; /* Scan glide: the gains follow below, no crossfade */
            if ((!e->o_glide && typeMoved) || (!e->o_scan && scanMoved))
                begin_xfade(e, v, e->stretch, e->scanK, scan_at(e->scanK, t), e->typePos, XF_TIME);
        }
        if (e->o_scan){                                /* Scan glide: each slot's gains follow the focus, every block */
            const float Sc = scan_at(e->scanK, t);
            for (int s = 0; s < 2; s++){ rxy_slot *sd = &v->sl[s];
                if (sd->has && fabsf(Sc - sd->Scg) > 1e-4f) glide_gains(v, sd, Sc); }
        }
        else if (!v->xing && slot_quiet(&v->sl[1 - v->act])){   /* Scan's sweep: a crossfade each time the focus moves 0.03 */
            const rxy_slot *a = &v->sl[v->act];
            const float tau = sweep_tau(a->Q);
            if (tau < INFINITY){
                const float Sc = scan_at(a->Q, t);
                if (fabsf(Sc - a->Sc) > 0.03f) begin_xfade(e, v, a->T, a->Q, Sc, a->Y, fminf(XF_TIME, fmaxf(0.02f, tau * 0.25f)));
            }
        }
        if (!e->o_scan){                               /* between those crossfades, each body's levels follow the sweep every
                                                          block (as in the reference: a fast sweep outruns its crossfades) */
            int moved = 0;
            for (int s = 0; s < 2; s++){ rxy_slot *sd = &v->sl[s];
                if (!sd->has || !(sweep_tau(sd->Q) < INFINITY)) continue;
                const float Sc = scan_at(sd->Q, t);
                if (fabsf(Sc - sd->Scg) > 1e-4f){
                    glide_gains(v, sd, Sc);
                    for (int k = 0; k < sd->body.used; k++) sd->sg[k] = sd->sgt[k];
                    sd->sgm = 0; moved = 1; }
            }
            if (moved) tune_voice(e, v);
        }
        if (e->o_scan || e->o_glide){                  /* the glides' gains moving toward their targets */
            int mv = 0; for (int s = 0; s < 2; s++) if (v->sl[s].has) mv |= glide_step(v, &v->sl[s]);
            if (mv && !v->xing) tune_voice(e, v);
        }
    }
}

/* per block: Whoop re-aims the modes; Spin and Ripple set their output gains */
static void motion(rxy_engine *e){
    const int wh = whoop_on(e->whoop), sp = e->spin > 0.005f, rp = e->ripple > 0.005f;
    if (!wh && !sp && !rp) return;
    const float sr = e->sr;
    float r_sh = 1.0f, r_mean = 1.0f, r_d = 0.0f;
    const spin_c sc = spin_consts(e->spin);
    if (rp){ const float u = e->ripple; r_sh = 1.0f + 5.0f * powf(u, 0.7f); r_mean = ripple_mean(r_sh);
             r_d = fmaxf(1.0f - powf(10.0f, -30.0f * powf(u, 0.45f) / 20.0f), 0.45f + 0.55f * u); }
    if (rp && e->o_mtab && (!e->rip_ok || e->rip_sh != r_sh)){   /* Ripple's flash shape, once per setting */
        for (int i = 0; i <= 256; i++) e->rip_tab[i] = powf(0.5f + 0.5f * cosf(TWO_PI * (float)i / 256.0f), r_sh);
        e->rip_sh = r_sh; e->rip_ok = 1;
    }
    const float ck = (float)(wh ? C_WHOOP_K : 0) + (float)(sp ? (e->o_mtab ? C_SPIN_K_TAB : C_SPIN_K) : 0) + (float)(rp ? (e->o_mtab ? C_RIP_K_TAB : C_RIP_K) : 0);
    for (int i = 0; i < RXY_VOICES; i++){
        rxy_voice *v = &e->v[i];
        if (!v->on) continue;
        const double t = (double)v->t / sr;
        const float wf = wh ? whoop_factor(e->whoop, (float)fmin(t, 10.0)) : 1.0f;
        const float spt = (float)v->sph, rpt = (float)v->rph;
        for (int s = 0; s < 2; s++){
            rxy_slot *sd = &v->sl[s]; if (!sd->has) continue;
            const int n = sd->body.used;
            for (int k = 0; k < sd->body.used; k++){
                if (sd->rr[k] == 0.0f) continue;
                v->cost += ck;
                if (wh) sd->tth[k] = TWO_PI * fminf(0.45f * sr, sd->f[k] * wf) / sr;
                if ((sp || rp) && sd->fin == 0){
                    float lv = 1.0f;
                    if (sp){
                        if (e->o_mtab){ float q = spt - sc.ph * (float)k / TWO_PI; q -= floorf(q);
                            lv *= (1.0f - sc.d * (0.5f + 0.5f * sin_turn(q))) / (1.0f - 0.5f * sc.d); }
                        else lv *= spin_level(&sc, k, v->sph);
                    }
                    if (rp){
                        const float d = r_d * (k == 0 ? 0.5f : 1.0f);
                        float w;
                        if (e->o_mtab){ float q = rpt - (float)k / (float)(n > 2 ? n : 2); q -= floorf(q);
                            const float xq = q * 256.0f; const int iq = (int)xq; const float fq = xq - (float)iq;
                            w = e->rip_tab[iq] + (e->rip_tab[iq + 1] - e->rip_tab[iq]) * fq; }
                        else w = powf(0.5f + 0.5f * cosf(TWO_PI * ((float)v->rph - (float)k / (float)(n > 2 ? n : 2))), r_sh);
                        lv *= ((1.0f - d) + d * w) / ((1.0f - d) + d * r_mean);
                    }
                    sd->tog[k] = sd->ftg[k] * lv;
                }
            }
        }
    }
}

/* how much of the layer's carrier pair (harmonics n, n+1 mixed by fr) lands on the fundamental, for k^2 */
static float shimmer_h1(float kk2, int n, float fr){
    const float q = 0.5f * kk2;
    if (q < 1e-6f) return n == 1 ? 1.0f - fr : 0.0f;
    const float sq = sqrtf(1.0f + 2.0f * q), C = 1.0f / sq, rho = (1.0f + q - sq) / q;
    const float a = C * (powf(rho, (float)(n - 1)) + powf(rho, (float)(n + 1)));
    const float b = C * (powf(rho, (float)n) + powf(rho, (float)(n + 2)));
    return (1.0f - fr) * a + fr * b;
}
/* PAF bell harmonic h of carrier n (q = k^2/2): C (rho^|h-n| + rho^(h+n)) */
static float bell_h(float C, float rho, int h, int n){
    const int d = h > n ? h - n : n - h;
    return C * (powf(rho, (float)d) + powf(rho, (float)(h + n)));
}
/* the Shimmer layer: a phase-aligned formant over the note's harmonics, steered by Scan, Ripple, Spin, Whoop */
static void shimmer(rxy_engine *e, rxy_voice *v, int len){
    const int pon = e->paf > 0.005f && v->shok;       /* on (and allowed on this voice) */
    const float sr = e->sr, u = pon ? e->paf : v->lu; const double t = (double)v->t / sr;   /* switched off: fades out as it was */
    v->lu = u;
    v->lgate += ((pon ? 1.0f : 0.0f) - v->lgate) * 0.25f;   /* on/off over ~5 ms */
    if (v->lgate < 1e-4f && !pon) v->lgate = 0.0f;
    const float fn = note_hz(v->note), f0 = fn * (whoop_on(e->whoop) ? whoop_factor(e->whoop, (float)fmin(t, 10.0)) : 1.0f);
    const rxy_slot *a = &v->sl[v->act];
    float top = 1.0f;
    for (int k = 0; k < a->body.used; k++) if (a->rr[k] != 0.0f && a->g[k] != 0.0f) top = fmaxf(top, a->f[k] / fn);
    float F = e->scan;
    if (e->ripple > 0.005f) F += 0.4f * powf(e->ripple, 0.45f) * sinf(TWO_PI * (float)v->rph);
    F += (1.0f - fminf(1.0f, F)) * 0.7f * u;                    /* bright strike: the formant leans up too */
    F = clampf(F, 0.0f, 1.0f);
    const float cMax = fmaxf(1.0f, 0.45f * sr / f0);
    const float ct = fminf(cMax, fmaxf(1.0f, powf(fmaxf(top, 2.0f), 0.93f * F)));
    /* The formant's centre c glides to its target, an eighth of the way a block (~12 ms at 48 kHz), and the
       carriers' mix and the formant's sharpness ramp across the block. Stepping them at each block ticks on every
       detent of a turned knob (Scan sets F; Tune, Type and Bloom move the top). A jump of 4 harmonics or more in
       one block still steps. */
    const float lct = log2f(ct);
    if (!v->lcset){ v->lc = lct; v->lcp = ct; v->lcset = 1; }
    const float dl = lct - v->lc;
    v->lc = fabsf(dl) < 4e-6f ? lct : v->lc + 0.125f * dl;
    const float c = exp2f(v->lc), cp = v->lcp;
    const float kk = 0.55f * c, gk = sqrtf(kk) / 0.52f;
    int ni; float fr, fr1;
    if (fabsf(c - cp) < 4.0f){
        /* ramp along the pair the mix sits in (moving down from a harmonic, the pair below it), stopping on the
           harmonic it would cross; the next block goes on from there with the next pair */
        ni = c >= cp ? (int)floorf(cp) : (int)ceilf(cp) - 1;
        const float c1 = clampf(c, (float)ni, (float)(ni + 1));
        fr = cp - (float)ni; fr1 = c1 - (float)ni; v->lcp = c1;
    } else { ni = (int)floorf(c); fr = fr1 = c - (float)ni; v->lcp = c; }
    const float dfr = (fr1 - fr) / (float)len;
    const spin_c sc = spin_consts(e->spin);
    const float spin = e->spin > 0.005f ? spin_level(&sc, 0, v->sph) : 1.0f;
    const float T = fmaxf(0.05f, v->lT > 0.0f ? v->lT : 2.0f), dec = expf(-6.9078f * (float)len / (T * sr));
    const float a0 = v->lA, a1 = u * 0.5f * v->vel * v->lE * spin * gk * v->lgate, da = (a1 - a0) / (float)len;
    const double inc = (double)f0 / sr;
    double ph = v->pph;
    /* the two harmonics either side of the centre, on phase counters locked to ph */
    double p0 = ph * ni, p1 = ph * (ni + 1); p0 -= floor(p0); p1 -= floor(p1);
    float q0 = (float)p0, q1 = (float)p1, A = a0;
    const float i0 = (float)(inc * ni - floor(inc * ni)), i1 = (float)(inc * (ni + 1) - floor(inc * (ni + 1)));
    const float kk2t = kk * kk, kk20 = v->lk2 > 0.0f ? v->lk2 : kk2t, dkk2 = (kk2t - kk20) / (float)len;
    float kk2 = kk20; v->lk2 = kk2t;
    float *vb = e->vb;
    /* Root below 99: the layer's own fundamental scaled with it. With q = k^2/2 the bell is
       C (1 + 2 sum rho^j cos j theta), C = 1/sqrt(1 + 2q), rho = (1 + q - sqrt(1 + 2q)) / q, so carrier n puts
       C (rho^(n-1) + rho^(n+1)) on the fundamental, in phase with cos(2 pi ph). */
    float h1 = 0.0f, dh1 = 0.0f;
    if (e->root < 1.0f){
        const float h1a = shimmer_h1(kk2, ni, fr), h1b = shimmer_h1(kk2 + dkk2 * (float)len, ni, fr + dfr * (float)len);
        h1 = (e->root - 1.0f) * h1a; dh1 = (e->root - 1.0f) * (h1b - h1a) / (float)len;
    }
    if (e->o_wave){                                   /* option: wavetables, one cycle of the PAF at centres 2^(i/4) */
        const float cA = (float)ni + fr, cB = (float)ni + fr + dfr * (float)len;
        const float pA = clampf(4.0f * log2f(fmaxf(cA, 1.0f)), 0.0f, 28.0f), pB = clampf(4.0f * log2f(fmaxf(cB, 1.0f)), 0.0f, 28.0f);
        float pos = pA; const float dp = (pB - pA) / (float)len;
        for (int i = 0; i < len; i++){
            int ib = (int)pos; if (ib > 27) ib = 27;    /* the two tables either side of the centre, this sample */
            const float wc = pos - (float)ib; const float *W0 = e->wt[ib], *W1 = e->wt[ib + 1];
            const float x = (float)ph * (float)WT_N; const int j = (int)x; const float f = x - (float)j;
            const float a0v = W0[j] + (W0[j + 1] - W0[j]) * f, a1v = W1[j] + (W1[j + 1] - W1[j]) * f;
            vb[i] += A * (a0v + (a1v - a0v) * wc); pos += dp;
            if (h1 != 0.0f || dh1 != 0.0f){ float c1f = (float)ph + 0.25f; if (c1f >= 1.0f) c1f -= 1.0f; vb[i] += A * h1 * sin_turn(c1f); h1 += dh1; }
            A += da;
            ph += inc; if (ph >= 1.0) ph -= 1.0;
        }
        v->cost += (float)C_WAVE;
    } else for (int i = 0; i < len; i++){
        const float sp = sin_turn((float)(ph * 0.5)), m = 1.0f / (1.0f + kk2 * sp * sp);
        float c0 = q0 + 0.25f; if (c0 >= 1.0f) c0 -= 1.0f;
        float c1 = q1 + 0.25f; if (c1 >= 1.0f) c1 -= 1.0f;
        const float car = (1.0f - fr) * sin_turn(c0) + fr * sin_turn(c1);
        vb[i] += A * m * car;
        if (h1 != 0.0f || dh1 != 0.0f){ float c1f = (float)ph + 0.25f; if (c1f >= 1.0f) c1f -= 1.0f; vb[i] += A * h1 * sin_turn(c1f); h1 += dh1; }
        A += da; fr += dfr; kk2 += dkk2;
        ph += inc; if (ph >= 1.0) ph -= 1.0;
        q0 += i0; if (q0 >= 1.0f) q0 -= 1.0f;
        q1 += i1; if (q1 >= 1.0f) q1 -= 1.0f;
    }
    v->pph = ph; v->lA = a1; v->lE *= dec;
    if (v->lE < (e->o_silent ? 1e-5f : 1e-9f)) v->lE = 0.0f;
    if (!e->o_wave) v->cost += (float)C_PAF;
}

/* one block of one voice: strike + noise, the modes, Shimmer, the amp envelope */
static void voice_block(rxy_engine *e, rxy_voice *v, float *out, int len){
    const float sr = e->sr;
    float *xb = e->xb, *vb = e->vb;
    const float atkInc = 1.0f / (envT_atk(e->knob[RXY_ATTACK]) * sr);
    const float decC = expf(-6.9078f / (envT_dr(e->knob[RXY_DECAY]) * sr));
    const float relC = expf(-6.9078f / (envT_dr(e->knob[RXY_RELEASE]) * sr));
    const float sus = clampf(e->knob[RXY_SUSTAIN], 0.0f, 1.0f);
    v->t += len;
    for (int s = 0; s < 2; s++){                      /* a fade-in advancing */
        rxy_slot *sd = &v->sl[s];
        if (sd->fin > 0){ sd->fin--; const float a = 1.0f - (float)sd->fin / FIN; for (int k = 0; k < sd->body.used; k++) sd->tog[k] = sd->ftg[k] * a; }
    }
    int any = 0, run = 0;
    const float stopE = e->o_silent ? 1e-9f : 1e-14f;
    v->cost += (float)(C_BASE + (e->o_soft ? C_OUT_SOFT : C_OUT));
    if (v->pI < v->pN || v->nA > 1e-6f) v->cost += (float)(e->o_stab ? C_STRIKE_TAB : C_STRIKE);
    for (int i = 0; i < len; i++){
        float x = 0.0f;
        if (v->pI < v->pN){ x = v->pA * (e->o_stab ? sin_turn(0.5f * ((float)v->pI + 0.5f) / (float)v->pN)
                                                   : sinf(PI_F * ((float)v->pI + 0.5f) / (float)v->pN)); v->pI++; }
        if (v->nA > 1e-6f){ const float r = e->o_stab ? e->ntab[v->nI++ & 4095] : rnd(e);
            v->nLp += v->nC * (r - v->nLp); x += v->nLp * v->nA; v->nA *= v->nD; }
        xb[i] = x; vb[i] = 0.0f; if (x != 0.0f) any = 1;
    }
    for (int s = 0; s < 2; s++){
        rxy_slot *sd = &v->sl[s];
        rxy_slot *ob = &v->sl[1 - s];
        for (int k = 0; k < sd->top; k++){
            if (sd->lk[k]) continue;                   /* Scan link: heard through the other slot's mode */
            const int L = k < ob->top && ob->lk[k];
            float og = sd->og[k], ogb = 0.0f;
            if (L){ ogb = ob->og[k]; ob->og[k] = ob->tog[k]; }
            const float b = any ? sd->b[k] : 0.0f;
            sd->og[k] = sd->tog[k];
            float x = sd->x[k], y = sd->y[k];
            if (b == 0.0f && (x * x + y * y < stopE || (sd->rr[k] == 0.0f && og == 0.0f && sd->tog[k] == 0.0f))){
                sd->x[k] = 0.0f; sd->y[k] = 0.0f;       /* rung out, or a mode no longer in use: stop it */
                if (L){ ob->lk[k] = 0; ob->x[k] = 0.0f; ob->y[k] = 0.0f; }
                continue;
            }
            const float rN = len == RXY_BLOCK ? sd->r64[k] : powf(sd->rr[k], (float)len);
            if (sd->th[k] != sd->tth[k]){              /* retune: re-express x for the new angle, y kept */
                const float re = (x - y * 0.5f * sd->e2[k]) / sd->ch[k];
                set_angle(sd, k, sd->tth[k]);
                x = re * sd->ch[k] + y * 0.5f * sd->e2[k];
            }
            const float e2 = sd->e2[k];
            const int q15 = !L && e->o_q15 && b == 0.0f && sd->th[k] >= e->q15th && e2 < 1.0f;   /* 700 Hz .. sr/6: above, x swings too wide for 16 bits */
            run++; v->cost += (float)(b != 0.0f ? C_MODE_IN : q15 ? C_MODE_Q15 : C_MODE) + (L ? (float)C_LINK_K : 0.0f);
            const float tg = sd->tog[k];
            const float dg = sd->cull[k] ? -og / (float)len                /* the mode budget: faded out over this block */
                                         : (tg * rN - og) / (float)len;   /* the block's decay rides on the gain ramp */
            if (L){                                    /* this mode and the other slot's, from one oscillator */
                const float ch = sd->ch[k], kr = ob->kr[k], ki = ob->ki[k];
                const float cA = kr - ki * 0.5f * e2 / ch, cB = ki / ch;   /* Im(kappa z) = cA y + cB x */
                const float dgb = (ob->tog[k] * rN - ogb) / (float)len;
                for (int i = 0; i < len; i++){ x -= e2 * y; y += e2 * x; vb[i] += og * y + ogb * (cA * y + cB * x); og += dg; ogb += dgb; }
            }
            else if (q15){
                /* 16-bit emulation: the state scaled per block so its size sits near a quarter of full scale (block
                   floating point: a shift on the device), the coefficient in Q14, products rounded back to 16 bits */
                const float A = sqrtf(x * x + y * y);
                union { float f; unsigned int u; } ab = { A }, sb;
                const int ex = A > 0.0f ? (int)((ab.u >> 23) & 255u) - 126 : 0;   /* A = m 2^ex, m in [0.5, 1) */
                sb.u = (unsigned int)(127 + 13 - ex) << 23;                        /* 2^(13 - ex): a shift on the device */
                const float sc = sb.f, inv = 1.0f / sc;
                int xi = (int)lrintf(x * sc), yi = (int)lrintf(y * sc);
                const int eq = (int)lrintf(e2 * 16384.0f);
                for (int i = 0; i < len; i++){
                    xi -= (eq * yi + 8192) >> 14; yi += (eq * xi + 8192) >> 14;
                    vb[i] += og * ((float)yi * inv); og += dg;
                }
                x = (float)xi * inv; y = (float)yi * inv;
            }
            else if (b != 0.0f){
                const float bl = b * sd->ch[k];
                for (int i = 0; i < len; i++){ x = x - e2 * y + bl * xb[i]; y += e2 * x; vb[i] += og * y; og += dg; }
            } else {
                for (int i = 0; i < len; i++){ x -= e2 * y; y += e2 * x; vb[i] += og * y; og += dg; }
            }
            if (sd->cull[k]){ sd->cull[k] = 0; sd->x[k] = 0.0f; sd->y[k] = 0.0f; }
            else { sd->x[k] = x * rN; sd->y[k] = y * rN; }
        }
    }
    if ((((e->paf > 0.005f && v->shok) || v->lgate > 0.0f) && v->lE > 0.0f) || v->lA != 0.0f) shimmer(e, v, len);
    else if (v->lE > 0.0f){                            /* off: its level still follows the body, for when it is turned up */
        v->lE *= expf(-6.9078f * (float)len / (fmaxf(0.05f, v->lT > 0.0f ? v->lT : 2.0f) * sr));
        if (v->lE < (e->o_silent ? 1e-5f : 1e-9f)) v->lE = 0.0f;
    }
    /* option: a voice with nothing left to sound ends now, whatever its envelope (it could only play silence) */
    if (e->o_silent && !run && !any && v->lA == 0.0f && v->lE == 0.0f && !v->fade && v->pI >= v->pN && v->nA <= 1e-6f
        && v->sl[0].fin == 0 && v->sl[1].fin == 0){
        v->on = 0; v->cost += (float)C_SILENT - (float)(C_BASE + (e->o_soft ? C_OUT_SOFT : C_OUT));
        return;
    }
    for (int i = 0; i < len; i++){
        if (v->stage == 1){ v->env += atkInc; if (v->env >= 1.0f){ v->env = 1.0f; v->stage = 2; } }
        else if (v->stage == 2) v->env = sus + (v->env - sus) * decC;
        else if (v->stage == 4) v->env *= relC;
        float g = v->env;
        if (v->fade > 0){
            g *= (float)v->fade / STEAL_FADE; v->fade--;
            if (v->fade == 0){ const int n = v->pend_note, off = v->pend_off; start_voice(e, v, n, v->pend_vel); if (off) rxy_note_off(e, n); }
        }
        out[i] += vb[i] * g;
    }
    if (!v->fade && ((v->stage == 4 && v->env < 1e-4f) || (v->stage == 2 && sus < 1e-4f && v->env < 1e-4f))) v->on = 0;
}

/* ---------------------------------------------------------------------------------------------------- */
/* the API */
void rxy_init(rxy_engine *e, float sample_rate){
    memset(e, 0, sizeof *e);
    sin_init(); ct_init();
    e->sr = sample_rate;
    e->knob[RXY_TYPE] = 0.5f; e->knob[RXY_BLOOM] = 0.5f; e->knob[RXY_TUNE] = 0.5f; e->knob[RXY_SHIMMER] = 0.5f;
    e->knob[RXY_RIPPLE] = 0.0f; e->knob[RXY_SPIN] = 0.0f; e->knob[RXY_WHOOP] = 0.5f; e->knob[RXY_SCAN] = 0.5f;
    e->knob[RXY_ATTACK] = 0.0f; e->knob[RXY_DECAY] = 0.75f; e->knob[RXY_SUSTAIN] = 1.0f; e->knob[RXY_RELEASE] = 0.72f;
    e->knob[RXY_MODES] = 4.0f; e->knob[RXY_ROOT] = 1.0f;
    e->seed = 1234567u; e->lg = 1.0f; e->opos = RXY_BLOCK;
    for (int i = 0; i < 29; i++){                     /* the PAF's harmonics (to the 127th) at centre c = 2^(i/4), k = 0.55 c */
        const float c = exp2f((float)i / 4.0f), kk = 0.55f * c, q = 0.5f * kk * kk;
        const int n = (int)floorf(c); const float fr = c - (float)n;
        const float sq = sqrtf(1.0f + 2.0f * q), C = 1.0f / sq, rho = (1.0f + q - sq) / q;
        float amp[128];
        for (int h = 1; h < 128; h++) amp[h] = (1.0f - fr) * bell_h(C, rho, h, n) + fr * bell_h(C, rho, h, n + 1);
        for (int j = 0; j <= WT_N; j++){ double sum = 0.0;
            for (int h = 1; h < 128; h++) sum += amp[h] * cos(6.283185307179586 * (double)h * (double)(j % WT_N) / (double)WT_N);
            e->wt[i][j] = (float)sum; }
    }
    { unsigned int sd = 987654321u; for (int i = 0; i < 4096; i++){ sd = sd * 1664525u + 1013904223u; e->ntab[i] = (float)((double)sd / 2147483648.0 - 1.0); } }
    e->rec = powf(10.0f, 1.0f / 20.0f * (float)RXY_BLOCK / (0.1f * sample_rate));   /* limiter recovery: ~1 dB / 100 ms */
    derive(e);
    e->spin = e->spinT; e->ripple = e->rippleT;
}
void rxy_set(rxy_engine *e, rxy_param p, float value){
    if ((unsigned)p >= RXY_NUM_PARAMS || value != value) return;
    if (p == RXY_MODES) value = fminf((float)M, fmaxf(1.0f, value)); else value = clampf(value, 0.0f, 1.0f);
    if (e->knob[p] == value) return;
    e->knob[p] = value;
    derive(e);
    /* Type, Bloom and Scan reach ringing notes by crossfading (glide); the ADSR and Shimmer are read as they are */
    if (p == RXY_TUNE || p == RXY_MODES) e->dirty = 2;
    else if ((p == RXY_WHOOP || p == RXY_SPIN || p == RXY_RIPPLE || p == RXY_ROOT) && e->dirty < 1) e->dirty = 1;
}
float rxy_get(const rxy_engine *e, rxy_param p){ return (unsigned)p < RXY_NUM_PARAMS ? e->knob[p] : 0.0f; }
void rxy_note_on(rxy_engine *e, int note, float vel){
    if (note < 0 || note > 127) return;
    if (!(vel > 0.0f)){ rxy_note_off(e, note); return; }   /* MIDI: velocity 0 is a note-off */
    vel = fminf(vel, 1.0f);
    rxy_voice *v = 0;
    for (int i = 0; i < RXY_VOICES; i++) if (!e->v[i].on){ v = &e->v[i]; break; }
    if (!v){                                           /* steal the oldest that is not already being taken over */
        for (int i = 0; i < RXY_VOICES; i++){ rxy_voice *c = &e->v[i]; if (c->pend) continue; if (!v || c->age < v->age) v = c; }
        if (!v) v = &e->v[0];
    }
    if (v->on){ v->fade = STEAL_FADE; v->pend = 1; v->pend_note = note; v->pend_vel = vel; v->pend_off = 0; }
    else start_voice(e, v, note, vel);
}
void rxy_note_off(rxy_engine *e, int note){
    for (int i = 0; i < RXY_VOICES; i++){
        rxy_voice *v = &e->v[i];
        if (v->pend && v->pend_note == note) v->pend_off = 1;
        else if (v->on && v->gate && v->note == note && !v->fade){ v->gate = 0; v->stage = 4; }
    }
}
void rxy_all_off(rxy_engine *e){
    for (int i = 0; i < RXY_VOICES; i++){ e->v[i].on = 0; e->v[i].pend = 0; e->v[i].fade = 0; }
    memset(e->dl, 0, sizeof e->dl); memset(e->ob, 0, sizeof e->ob); e->lg = 1.0f;
}
int rxy_active_voices(const rxy_engine *e){ int n = 0; for (int i = 0; i < RXY_VOICES; i++) n += e->v[i].on; return n; }

/* the mode budget: at most e->o_budget modes ring across all voices; the quietest beyond it fade out over the next
   block and stop. Modes being struck right now are never picked. */
typedef struct { float a; short v, s, k; } mref;
static void mref_sort(mref *L, int n){             /* Shell sort, quietest first */
    static const int gaps[] = { 132, 57, 23, 10, 4, 1 };
    for (int g = 0; g < 6; g++){ const int h = gaps[g];
        for (int i = h; i < n; i++){ const mref t = L[i]; int j = i; while (j >= h && L[j - h].a > t.a){ L[j] = L[j - h]; j -= h; } L[j] = t; } }
}
static void budget(rxy_engine *e){
    static mref L[RXY_VOICES * 2 * M];
    const float stopE = e->o_silent ? 1e-9f : 1e-14f;
    int n = 0, total = 0;
    for (int i = 0; i < RXY_VOICES; i++){ rxy_voice *v = &e->v[i]; if (!v->on) continue;
        const int striking = v->pI < v->pN || v->nA > 1e-6f;
        int nv = 0;
        for (int s = 0; s < 2; s++){ rxy_slot *sd = &v->sl[s];
            for (int k = 0; k < sd->top; k++){
                if (sd->lk[k] || (k < v->sl[1 - s].top && v->sl[1 - s].lk[k])){ total++; nv++; continue; }   /* Scan link: kept */
                const float x = sd->x[k], y = sd->y[k], b = striking ? sd->b[k] : 0.0f;
                if (b == 0.0f && (x * x + y * y < stopE || (sd->rr[k] == 0.0f && sd->og[k] == 0.0f && sd->tog[k] == 0.0f))) continue;
                total++; nv++;
                if (b != 0.0f) continue;               /* being struck: kept */
                const float g = fmaxf(fabsf(sd->og[k]), fabsf(sd->tog[k]));
                L[n].a = (x * x + y * y) * g * g; L[n].v = (short)i; L[n].s = (short)s; L[n].k = (short)k; n++;
            }
        }
        v->cost += (float)(C_BUDGET_K * nv);
    }
    int over = total - e->o_budget;
    if (over <= 0) return;
    if (over > n) over = n;
    mref_sort(L, n);
    for (int j = 0; j < over; j++) e->v[L[j].v].sl[L[j].s].cull[L[j].k] = 1;
}

/* one block of RXY_BLOCK samples into ob[] */
static void render_block(rxy_engine *e){
    const int n = RXY_BLOCK;
    float *blk = e->ob;
    if (e->dirty){                                     /* Tune or Modes moved: the ringing bodies rebuilt; Whoop, Spin or
                                                          Ripple moved: their gains and pitch set afresh (motion takes over) */
        for (int i = 0; i < RXY_VOICES; i++){ rxy_voice *v = &e->v[i]; if (!v->on) continue;
            if (e->dirty > 1) unlink_voice(v);
            if (e->dirty > 1) for (int s = 0; s < 2; s++) if (v->sl[s].has) v->cost += slot_build(e, &v->sl[s]);
            tune_voice(e, v);
            if (e->dirty > 1 && e->o_scan){            /* Scan glide: the rebuilt bodies' gains back to the current focus */
                for (int s = 0; s < 2; s++) if (v->sl[s].has) glide_gains(v, &v->sl[s], v->sl[s].Scg);
            } }
        e->dirty = 0;
    }
    glide(e, n);
    motion(e);
    /* the LFOs move on at this block's rates, and the knobs glide on: a turned Spin or Ripple speeds its LFO up or
       slows it down smoothly (rate x time from the strike would jump it about as the rate changes) */
    { const double sr = e->sr, rs = spin_consts(e->spin).rate * (double)n / sr, rr = ripple_rate(e->ripple) * (double)n / sr;
      for (int i = 0; i < RXY_VOICES; i++){ rxy_voice *v = &e->v[i]; if (!v->on) continue;
          v->sph += rs; v->sph -= floor(v->sph); v->rph += rr; v->rph -= floor(v->rph); } }
    { const int wasS = e->spin > 0.005f, wasR = e->ripple > 0.005f;
      const float ds = e->spinT - e->spin, dr = e->rippleT - e->ripple;
      e->spin = fabsf(ds) < 2e-4f ? e->spinT : e->spin + 0.0625f * ds;
      e->ripple = fabsf(dr) < 2e-4f ? e->rippleT : e->ripple + 0.0625f * dr;
      if (((wasS && !(e->spin > 0.005f)) || (wasR && !(e->ripple > 0.005f))) && e->dirty < 1) e->dirty = 1; }   /* gone: gains back */
    if (e->o_shv){                                     /* Shimmer on the newest voices only */
        for (int i = 0; i < RXY_VOICES; i++){ rxy_voice *v = &e->v[i]; if (!v->on){ v->shok = 1; continue; }
            int newer = 0; for (int j = 0; j < RXY_VOICES; j++) if (e->v[j].on && e->v[j].age > v->age) newer++;
            v->shok = newer < e->o_shv; }
    } else for (int i = 0; i < RXY_VOICES; i++) e->v[i].shok = 1;
    if (e->o_budget) budget(e);
    memset(blk, 0, sizeof(float) * n);
    for (int i = 0; i < RXY_VOICES; i++) if (e->v[i].on) voice_block(e, &e->v[i], blk, n);
    /* output gain, then the limiter one block behind: below -1 dBFS it does nothing */
    if (e->o_soft){                                    /* option: a soft knee, no look-ahead (the delay kept to line up):
                                                          untouched below 0.6, bending smoothly to a ceiling at -1 dBFS */
        const float T = 0.6f, w = 2.0f * (LIM_THR - T);
        for (int i = 0; i < n; i++){
            const float x = e->dl[i], ax = fabsf(x), t = ax - T;
            const float y = t <= 0.0f ? ax : t < w ? T + t - t * t / (2.0f * w) : LIM_THR;
            e->dl[i] = blk[i] * OUT_GAIN; blk[i] = x < 0.0f ? -y : y;
        }
        e->lg = 1.0f; return;
    }
    float pn = 0.0f, pd = 0.0f;
    for (int i = 0; i < n; i++){ const float x = blk[i] * OUT_GAIN; e->nx[i] = x; pn = fmaxf(pn, fabsf(x)); }
    for (int i = 0; i < n; i++) pd = fmaxf(pd, fabsf(e->dl[i]));
    const float g0 = e->lg, g1 = fminf(fminf(1.0f, e->lg * e->rec), fminf(LIM_THR / fmaxf(pd, 1e-9f), LIM_THR / fmaxf(pn, 1e-9f)));
    for (int i = 0; i < n; i++){ blk[i] = e->dl[i] * (g0 + (g1 - g0) * (float)(i + 1) / (float)n); e->dl[i] = e->nx[i]; }
    e->lg = g1;
}
void rxy_process(rxy_engine *e, float *out, int frames){
    int o = 0;
    while (o < frames){
        if (e->opos >= RXY_BLOCK){ render_block(e); e->opos = 0; }
        int n = RXY_BLOCK - e->opos; if (n > frames - o) n = frames - o;
        memcpy(out + o, e->ob + e->opos, sizeof(float) * n);
        e->opos += n; o += n;
    }
}
