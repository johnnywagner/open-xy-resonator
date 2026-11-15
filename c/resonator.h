/*
 * Resonator: a struck modal resonator synth engine (mallet -> 1..32 modes).
 * Portable C99, single precision, no allocation, no dependencies beyond <math.h>.
 *
 *   res_engine e;                       // ~46 KB: allocate it statically or on the heap
 *   res_init(&e, 48000.0f);
 *   res_set(&e, RES_TYPE, 0.5f);        // every control is 0..1, except RES_MODES (1..32)
 *   res_note_on(&e, 60, 0.8f);          // MIDI note, velocity 0..1
 *   res_process(&e, out, frames);       // mono, overwrites out[]
 *
 * Call everything from one thread (the audio thread), or guard it yourself.
 */
#ifndef RESONATOR_H
#define RESONATOR_H

#ifdef __cplusplus
extern "C" {
#endif

#define RES_MAX_MODES 32        /* modes per body; the crossfade holds two bodies per voice */
#define RES_VOICES    8
#define RES_BLOCK     64        /* control rate: coefficients, motion and envelopes of the bodies move per block */

typedef enum {
    RES_TYPE = 0,   /* body: gong .. drum .. string .. bar .. marimba .. tine (continuous)        default 0.50 */
    RES_BLOOM,      /* overtone spread and warp in one: tight knot .. natural (50) .. bright cloud default 0.50 */
    RES_TUNE,       /* free . sour caught . fifths . fifths & octaves . octaves (detents)        default 0.50 */
    RES_SHIMMER,    /* formant layer over the harmonics + a brighter, harder strike              default 0.50 */
    RES_RIPPLE,     /* a wave of loudness running up through the overtones                       default 0.00 */
    RES_SPIN,       /* the sound pulses, overtones out of step                                   default 0.00 */
    RES_WHOOP,      /* pitch steps onto the note through fifths/octaves: <50 from below, >50 above default 0.50 */
    RES_SCAN,       /* 0..50 a spotlight held fundamental .. top; 51..99 it sweeps down each note default 0.50 */
    RES_ATTACK,     /* 0.5 ms .. 2 s                                                             default 0.00 */
    RES_DECAY,      /* 20 ms .. 10 s (to the sustain level)                                      default 0.75 */
    RES_SUSTAIN,    /* level                                                                     default 1.00 */
    RES_RELEASE,    /* 20 ms .. 10 s                                                             default 0.72 */
    RES_MODES,      /* mode count 1..32 (an integer; the cost scales with it)                    default 4    */
    RES_ROOT,       /* the root (the body's fundamental) level: 0 off .. 1 as designed (the reference) default 1.00 */
    RES_NUM_PARAMS
} res_param;

/* One body: what a slot of a voice rings. */
typedef struct {
    float ratio[RES_MAX_MODES];   /* overtone frequency / note frequency */
    float gain[RES_MAX_MODES];    /* strike gain (normalised) */
    float tmul[RES_MAX_MODES];    /* ring time as a share of the body's 12 s */
    float rb[RES_MAX_MODES], gb[RES_MAX_MODES];   /* ratios before Tune, levels before Scan's spotlight (the sweep's follow) */
    float spTop;                  /* the spotlight's top */
    int   used;                   /* modes in use */
} res_body;

/* A voice holds two slots: the body it rings, and the one it is crossfading to when a knob moves. */
typedef struct {
    res_body body;
    int   has;                    /* holds a body */
    int   id, bt;                 /* this body's id; the id the mode states below belong to (-1: none) */
    int   fin;                    /* blocks left of a fade-in (a body brought into a ringing note) */
    int   geo;                    /* the per-mode frequencies and decays below are worked out for this body */
    float T, Y, Q, Sc;            /* its own Bloom, Type position, Scan knob and Scan focus */
    /* per mode: the magic-circle state (x, y) and the angle it is expressed for (th) */
    float x[RES_MAX_MODES], y[RES_MAX_MODES], th[RES_MAX_MODES];
    float e2[RES_MAX_MODES], ch[RES_MAX_MODES];   /* 2 sin(th/2) and cos(th/2), kept with th */
    float tth[RES_MAX_MODES];     /* target angle (2 pi f / sr, Whoop applied) */
    float r64[RES_MAX_MODES];     /* decay over one full block (r^64) */
    float rr[RES_MAX_MODES];      /* decay per sample (0: mode not in use) */
    float ring[RES_MAX_MODES];    /* ring time, s */
    float tb[RES_MAX_MODES];      /* angle before Whoop */
    float gw[RES_MAX_MODES];      /* output gain before the crossfade weight (the ceiling's fold dips) */
    float sg[RES_MAX_MODES];      /* Scan's sweep follow: output gain relative to how the mode was struck (1 = as struck) */
    float gs[RES_MAX_MODES];      /* each mode's strike gain when it was struck */
    float Scg;                    /* the Scan focus those gains are at */
    float f[RES_MAX_MODES];       /* frequency as heard (after the ceiling's fold) */
    float b[RES_MAX_MODES];       /* strike input gain */
    float og[RES_MAX_MODES], tog[RES_MAX_MODES];   /* output gain now, and its target this block */
    float ftg[RES_MAX_MODES];     /* output gain before motion */
    float ogu[RES_MAX_MODES];     /* output gain without the crossfade weight */
    float g[RES_MAX_MODES];       /* strike gain x output gain (for the level make-up) */
    int   top;                    /* modes [0, top) may hold state */
} res_slot;

typedef struct {
    int   on, gate, note, age, fade;
    int   pend, pend_note, pend_off; float pend_vel;
    float vel;
    long long t;                  /* samples since the strike */
    double sph, rph;              /* Spin's and Ripple's LFO phases, in turns (they run at the gliding rates) */
    /* strike pulse and noise */
    int   pN, pI; float pA, tc, amp;
    float nA, nD, nC, nLp;
    /* amp envelope: 1 attack, 2 decay/sustain, 4 release */
    int   stage; float env;
    /* crossfade */
    int   act, xing; float xf, xfT;
    res_slot sl[2];
    /* shimmer layer */
    float lT, lE, lA, lu, lgate; double pph;
    float lc, lcp, lk2; int lcset;   /* the formant's centre as it glides (log2), where the carriers' mix ended, last block's k^2 */
} res_voice;

typedef struct {
    float sr;
    float knob[RES_NUM_PARAMS];
    int   dirty;                  /* knobs changed: 2 rebuild the ringing bodies (Tune, Modes), 1 re-set their gains and pitch (motion) */
    /* derived from the knobs */
    float typePos, stretch, tune, paf, ripple, spin, whoop, scanK, scan, stiff, noise, color;
    float rippleT, spinT;         /* the Ripple and Spin knobs; ripple and spin glide to them (~20 ms) */
    int   modes;
    float root;                   /* RES_ROOT as a gain (knob squared) */
    res_voice v[RES_VOICES];
    int   age, sid;
    unsigned int seed;
    float vb[RES_BLOCK], xb[RES_BLOCK];
    float dl[RES_BLOCK], nx[RES_BLOCK], lg, rec;   /* limiter: one block of delay */
    float ob[RES_BLOCK]; int opos;            /* rendered block not yet handed out: any host buffer size gives the same sound */
} res_engine;

void  res_init(res_engine *e, float sample_rate);
void  res_set(res_engine *e, res_param p, float value);
float res_get(const res_engine *e, res_param p);
void  res_note_on(res_engine *e, int note, float velocity);
void  res_note_off(res_engine *e, int note);
void  res_all_off(res_engine *e);                 /* silence at once */
void  res_process(res_engine *e, float *out, int frames);
int   res_active_voices(const res_engine *e);

#ifdef __cplusplus
}
#endif
#endif
