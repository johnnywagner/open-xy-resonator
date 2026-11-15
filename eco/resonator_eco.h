/*
 * Resonator, eco: the lean engine for low-spec hardware. It is the eco mode of ../opxy/resonator_xy.c on its own,
 * with nothing else in it, and sounds the same sample for sample. ../c/resonator.h is the full-quality reference.
 * Portable C99, single precision, no allocation, no dependencies beyond <math.h>.
 *
 *   eco_engine e;                       // ~270 KB as floats (the body grid and the Shimmer tables): static or heap
 *   eco_init(&e, 48000.0f);
 *   eco_set(&e, ECO_TYPE, 0.5f);        // every control is 0..1, except ECO_MODES (1..32)
 *   eco_note_on(&e, 60, 0.8f);          // MIDI note, velocity 0..1
 *   eco_process(&e, out, frames);       // mono, overwrites out[]
 *
 * Call everything from one thread (the audio thread), or guard it yourself.
 */
#ifndef RESONATOR_ECO_H
#define RESONATOR_ECO_H

#ifdef __cplusplus
extern "C" {
#endif

#define ECO_MAX_MODES 32        /* modes per body; the crossfade holds two bodies per voice */
#define ECO_VOICES    8
#define ECO_BLOCK     64        /* control rate: coefficients, motion and envelopes of the bodies move per block */

typedef enum {
    ECO_TYPE = 0,   /* body: gong .. drum .. string .. bar .. marimba .. tine (continuous)        default 0.50 */
    ECO_BLOOM,      /* overtone spread and warp in one: tight knot .. natural (50) .. bright cloud default 0.50 */
    ECO_TUNE,       /* free . sour caught . fifths . fifths & octaves . octaves (detents)        default 0.50 */
    ECO_SHIMMER,    /* formant layer over the harmonics + a brighter, harder strike              default 0.50 */
    ECO_RIPPLE,     /* a wave of loudness running up through the overtones                       default 0.00 */
    ECO_SPIN,       /* the sound pulses, overtones out of step                                   default 0.00 */
    ECO_WHOOP,      /* pitch steps onto the note through fifths/octaves: <50 from below, >50 above default 0.50 */
    ECO_SCAN,       /* 0..50 a spotlight held fundamental .. top; 51..99 it sweeps down each note default 0.50 */
    ECO_ATTACK,     /* 0.5 ms .. 2 s                                                             default 0.00 */
    ECO_DECAY,      /* 20 ms .. 10 s (to the sustain level)                                      default 0.75 */
    ECO_SUSTAIN,    /* level                                                                     default 1.00 */
    ECO_RELEASE,    /* 20 ms .. 10 s                                                             default 0.72 */
    ECO_MODES,      /* mode count 1..32 (an integer; the cost scales with it)                    default 4    */
    ECO_ROOT,       /* the root (the body's fundamental) level: 0 off .. 1 as designed (the reference) default 1.00 */
    ECO_NUM_PARAMS
} eco_param;

/* One body: what a slot of a voice rings. */
typedef struct {
    float ratio[ECO_MAX_MODES];   /* overtone frequency / note frequency */
    float gain[ECO_MAX_MODES];    /* strike gain (normalised) */
    float tmul[ECO_MAX_MODES];    /* ring time as a share of the body's 12 s */
    float rb[ECO_MAX_MODES], gb[ECO_MAX_MODES];   /* ratios before Tune, levels before Scan's spotlight (sweep follow, Scan copy) */
    float spTop;                  /* the spotlight's top */
    int   used;                   /* modes in use */
} eco_body;

/* A voice holds two slots: the body it rings, and the one it is crossfading to when a knob moves. */
typedef struct {
    eco_body body;
    int   has;                    /* holds a body */
    int   id, bt;                 /* this body's id; the id the mode states below belong to (-1: none) */
    int   fin;                    /* blocks left of a fade-in (a body brought into a ringing note) */
    int   geo;                    /* the per-mode frequencies and decays below are worked out for this body */
    float T, Y, Q, Sc;            /* its own Bloom, Type position, Scan knob and Scan focus */
    /* per mode: the magic-circle state (x, y) and the angle it is expressed for (th) */
    float x[ECO_MAX_MODES], y[ECO_MAX_MODES], th[ECO_MAX_MODES];
    float e2[ECO_MAX_MODES], ch[ECO_MAX_MODES];   /* 2 sin(th/2) and cos(th/2), kept with th */
    float tth[ECO_MAX_MODES];     /* target angle (2 pi f / sr, Whoop applied) */
    float r64[ECO_MAX_MODES];     /* decay over one full block (r^64) */
    float rr[ECO_MAX_MODES];      /* decay per sample (0: mode not in use) */
    float ring[ECO_MAX_MODES];    /* ring time, s */
    float tb[ECO_MAX_MODES];      /* angle before Whoop */
    float gw[ECO_MAX_MODES];      /* output gain before the crossfade weight (the ceiling's fold dips) */
    float f[ECO_MAX_MODES];       /* frequency as heard (after the ceiling's fold) */
    float b[ECO_MAX_MODES];       /* strike input gain */
    float og[ECO_MAX_MODES], tog[ECO_MAX_MODES];   /* output gain now, and its target this block */
    float ftg[ECO_MAX_MODES];     /* output gain before motion */
    float ogu[ECO_MAX_MODES];     /* output gain without the crossfade weight */
    float g[ECO_MAX_MODES];       /* strike gain x output gain (for the level make-up) */
    int   top;                    /* modes [0, top) may hold state */
    float sg[ECO_MAX_MODES];      /* Scan's sweep follow: output gain relative to how the mode was struck (1 = as struck) */
    float gs[ECO_MAX_MODES];      /* each mode's strike gain when it was struck */
    float Scg;                    /* the Scan focus those gains are at */
    int   gcopy;                  /* Scan copy: take the geometry from the other slot, not work it out */
    unsigned char cull[ECO_MAX_MODES];   /* the mode budget: fade this mode out this block, then stop it */
    unsigned char lk[ECO_MAX_MODES];     /* Scan link: this mode is the other slot's mode times (kr + i ki), not run itself */
    float kr[ECO_MAX_MODES], ki[ECO_MAX_MODES];
} eco_slot;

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
    eco_slot sl[2];
    /* shimmer layer */
    float lT, lE, lA, lu, lgate; double pph;
    int   shok;                   /* Shimmer allowed on this voice (the newest 2 only) */
    int   nI;                     /* strike noise: place in the noise table */
    float lc, lcp, lk2; int lcset;   /* the formant's centre as it glides (log2), where the carriers' mix ended, last block's k^2 */
} eco_voice;

typedef struct {
    float sr;
    float knob[ECO_NUM_PARAMS];
    int   dirty;                  /* knobs changed: 2 rebuild the ringing bodies (Tune, Modes), 1 re-set their gains and pitch (motion) */
    /* derived from the knobs */
    float typePos, stretch, tune, paf, ripple, spin, whoop, scanK, scan, stiff, noise, color;
    float rippleT, spinT;         /* the Ripple and Spin knobs; ripple and spin glide to them (~20 ms) */
    int   modes;
    float root;                   /* ECO_ROOT as a gain (knob squared) */
    eco_voice v[ECO_VOICES];
    int   age, sid;
    float vb[ECO_BLOCK], xb[ECO_BLOCK];
    float ob[ECO_BLOCK]; int opos;            /* rendered block not yet handed out: any host buffer size gives the same sound */
    /* tables */
    float rip_sh, rip_tab[257]; int rip_ok;   /* Ripple's flash shape for its current setting */
#ifndef WT_N
#define WT_N 512                              /* Shimmer wavetable length */
#endif
    float wt[29][WT_N + 1];                   /* Shimmer wavetables: one cycle at centres 2^(i/4), i = 0..28 */
    /* the body grid: per Type x Bloom point, per mode: log ratio, gain, log ring share */
    int   gN;                                 /* modes the grid holds (0: not built) */
    float grid[21 * 17][3][ECO_MAX_MODES];
    float ntab[4096];                         /* strike noise table */
    float q15th;                              /* angle above which modes ring in 16 bits */
} eco_engine;

void  eco_init(eco_engine *e, float sample_rate);
void  eco_set(eco_engine *e, eco_param p, float value);
float eco_get(const eco_engine *e, eco_param p);
void  eco_note_on(eco_engine *e, int note, float velocity);
void  eco_note_off(eco_engine *e, int note);
void  eco_all_off(eco_engine *e);                 /* silence at once */
void  eco_process(eco_engine *e, float *out, int frames);
int   eco_active_voices(const eco_engine *e);

#ifdef __cplusplus
}
#endif
#endif
