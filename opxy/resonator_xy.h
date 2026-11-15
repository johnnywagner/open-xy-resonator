/*
 * Resonator: a struck modal resonator synth engine (mallet -> 1..32 modes).
 * Portable C99, single precision, no allocation, no dependencies beyond <math.h>.
 *
 *   rxy_engine e;                       // ~190 KB with the prototype's body grid: allocate it statically or on the heap
 *   rxy_init(&e, 48000.0f);
 *   rxy_set(&e, RXY_TYPE, 0.5f);        // every control is 0..1, except RXY_MODES (1..32)
 *   rxy_note_on(&e, 60, 0.8f);          // MIDI note, velocity 0..1
 *   rxy_process(&e, out, frames);       // mono, overwrites out[]
 *
 * Call everything from one thread (the audio thread), or guard it yourself.
 */
#ifndef RESONATOR_XY_H
#define RESONATOR_XY_H

#ifdef __cplusplus
extern "C" {
#endif

#define RXY_MAX_MODES 32        /* modes per body; the crossfade holds two bodies per voice */
#define RXY_VOICES    8
#define RXY_BLOCK     64        /* control rate: coefficients, motion and envelopes of the bodies move per block */

typedef enum {
    RXY_TYPE = 0,   /* body: gong .. drum .. string .. bar .. marimba .. tine (continuous)        default 0.50 */
    RXY_BLOOM,      /* overtone spread and warp in one: tight knot .. natural (50) .. bright cloud default 0.50 */
    RXY_TUNE,       /* free . sour caught . fifths . fifths & octaves . octaves (detents)        default 0.50 */
    RXY_SHIMMER,    /* formant layer over the harmonics + a brighter, harder strike              default 0.50 */
    RXY_RIPPLE,     /* a wave of loudness running up through the overtones                       default 0.00 */
    RXY_SPIN,       /* the sound pulses, overtones out of step                                   default 0.00 */
    RXY_WHOOP,      /* pitch steps onto the note through fifths/octaves: <50 from below, >50 above default 0.50 */
    RXY_SCAN,       /* 0..50 a spotlight held fundamental .. top; 51..99 it sweeps down each note default 0.50 */
    RXY_ATTACK,     /* 0.5 ms .. 2 s                                                             default 0.00 */
    RXY_DECAY,      /* 20 ms .. 10 s (to the sustain level)                                      default 0.75 */
    RXY_SUSTAIN,    /* level                                                                     default 1.00 */
    RXY_RELEASE,    /* 20 ms .. 10 s                                                             default 0.72 */
    RXY_MODES,      /* mode count 1..32 (an integer; the cost scales with it)                    default 4    */
    RXY_ROOT,       /* the root (the body's fundamental) level: 0 off .. 1 as designed (the reference) default 1.00 */
    /* optimisation toggles (0 off, 1 on): off = exactly the reference */
    RXY_OPT_LEANBUILD,   /* build a body's used modes only, not all 32 */
    RXY_OPT_CACHE,       /* reuse bodies already built for the same knobs (note-on, sweeps) */
    RXY_OPT_SCANGLIDE,   /* Scan (knob and sweep) moves the mode gains in place: no crossfade, no second body */
    RXY_OPT_TYPEGLIDE,   /* Type and Bloom glide the modes in place: no crossfade, no second body */
    RXY_OPT_SHIMMER,     /* Shimmer: 0 the PAF layer; 1 from wavetables of the PAF */
    RXY_OPT_MOTIONTAB,   /* Ripple and Spin from tables, not pow/sin per mode */
    RXY_OPT_SILENT,      /* a voice with nothing left above -100 dB skips its work */
    RXY_OPT_SOFTCLIP,    /* a soft clip in place of the look-ahead limiter */
    RXY_OPT_BODYTAB,     /* bodies from a table worked out ahead (Type x Bloom grid), not built at each note-on */
    RXY_OPT_SHIMVOICES,  /* Shimmer on: 0 every voice; 0.5 the newest 2; 1 the newest only */
    RXY_OPT_BUDGET,      /* modes running across all voices at most: 0 no limit; 0.33 64; 0.67 48; 1 32 */
    RXY_OPT_Q15,         /* modes from 700 Hz to sr/6 ring in 16-bit fixed point (the Blackfin runs two at once) */
    RXY_OPT_STRIKETAB,   /* the strike's pulse and noise read from tables */
    RXY_OPT_SCANLINK,    /* a Scan crossfade runs one oscillator per mode for both bodies (same sound, see README) */
    RXY_OPT_SCANCOPY,    /* a Scan-only crossfade copies the ringing body and its geometry, new spotlight gains only (same sound) */
    RXY_NUM_PARAMS
} rxy_param;

/* One body: what a slot of a voice rings. */
typedef struct {
    float ratio[RXY_MAX_MODES];   /* overtone frequency / note frequency */
    float gain[RXY_MAX_MODES];    /* strike gain (normalised) */
    float tmul[RXY_MAX_MODES];    /* ring time as a share of the body's 12 s */
    float rb[RXY_MAX_MODES], gb[RXY_MAX_MODES];   /* ratios before Tune, levels before Scan's spotlight (Scan glide) */
    float spTop;                  /* the spotlight's top */
    int   used;                   /* modes in use */
} rxy_body;

/* a body kept for reuse, with the knobs it was built for */
typedef struct { float Y, T, Sc, tune; int modes, lean, stamp, ok; rxy_body body; } rxy_cached;

/* A voice holds two slots: the body it rings, and the one it is crossfading to when a knob moves. */
typedef struct {
    rxy_body body;
    int   has;                    /* holds a body */
    int   id, bt;                 /* this body's id; the id the mode states below belong to (-1: none) */
    int   fin;                    /* blocks left of a fade-in (a body brought into a ringing note) */
    int   geo;                    /* the per-mode frequencies and decays below are worked out for this body */
    float T, Y, Q, Sc;            /* its own Bloom, Type position, Scan knob and Scan focus */
    /* per mode: the magic-circle state (x, y) and the angle it is expressed for (th) */
    float x[RXY_MAX_MODES], y[RXY_MAX_MODES], th[RXY_MAX_MODES];
    float e2[RXY_MAX_MODES], ch[RXY_MAX_MODES];   /* 2 sin(th/2) and cos(th/2), kept with th */
    float tth[RXY_MAX_MODES];     /* target angle (2 pi f / sr, Whoop applied) */
    float r64[RXY_MAX_MODES];     /* decay over one full block (r^64) */
    float rr[RXY_MAX_MODES];      /* decay per sample (0: mode not in use) */
    float ring[RXY_MAX_MODES];    /* ring time, s */
    float tb[RXY_MAX_MODES];      /* angle before Whoop */
    float gw[RXY_MAX_MODES];      /* output gain before the crossfade weight (the ceiling's fold dips) */
    float f[RXY_MAX_MODES];       /* frequency as heard (after the ceiling's fold) */
    float b[RXY_MAX_MODES];       /* strike input gain */
    float og[RXY_MAX_MODES], tog[RXY_MAX_MODES];   /* output gain now, and its target this block */
    float ftg[RXY_MAX_MODES];     /* output gain before motion */
    float ogu[RXY_MAX_MODES];     /* output gain without the crossfade weight */
    float g[RXY_MAX_MODES];       /* strike gain x output gain (for the level make-up) */
    int   top;                    /* modes [0, top) may hold state */
    float sg[RXY_MAX_MODES];      /* gain glide: output gain relative to how the mode was struck (1 = as struck) */
    float sgt[RXY_MAX_MODES];     /* ... and where it is gliding to */
    float gs[RXY_MAX_MODES];      /* each mode's strike gain when it was struck */
    float Scg;                    /* the Scan focus the glide gains are at */
    int   sgm;                    /* the glide gains still moving */
    int   gcopy;                  /* Scan copy: take the geometry from the other slot, not work it out */
    unsigned char cull[RXY_MAX_MODES];
    unsigned char lk[RXY_MAX_MODES];   /* Scan link: this mode is the other slot's mode times (kr + i ki), not run itself */
    float kr[RXY_MAX_MODES], ki[RXY_MAX_MODES];   /* mode budget: fade this mode out this block, then stop it */
} rxy_slot;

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
    rxy_slot sl[2];
    /* shimmer layer */
    float lT, lE, lA, lu, lgate; double pph;
    int   shok;                   /* Shimmer allowed on this voice (RXY_OPT_SHIMVOICES) */
    int   nI;                     /* strike noise: place in the noise table (RXY_OPT_STRIKETAB) */
    float cost;                   /* estimated OP-XY instructions spent on this voice since last read (see README) */
    float lc, lcp, lk2; int lcset;   /* the formant's centre as it glides (log2), where the carriers' mix ended, last block's k^2 */
} rxy_voice;

typedef struct {
    float sr;
    float knob[RXY_NUM_PARAMS];
    int   dirty;                  /* knobs changed: 2 rebuild the ringing bodies (Tune, Modes), 1 re-set their gains and pitch (motion) */
    /* derived from the knobs */
    float typePos, stretch, tune, paf, ripple, spin, whoop, scanK, scan, stiff, noise, color;
    float rippleT, spinT;         /* the Ripple and Spin knobs; ripple and spin glide to them (~20 ms) */
    int   modes;
    float root;                   /* RXY_ROOT as a gain (knob squared) */
    rxy_voice v[RXY_VOICES];
    int   age, sid;
    unsigned int seed;
    float vb[RXY_BLOCK], xb[RXY_BLOCK];
    float dl[RXY_BLOCK], nx[RXY_BLOCK], lg, rec;   /* limiter: one block of delay */
    float ob[RXY_BLOCK]; int opos;            /* rendered block not yet handed out: any host buffer size gives the same sound */
    /* optimisations */
    int   o_lean, o_cache, o_scan, o_glide, o_mtab, o_silent, o_soft;
    rxy_cached cache[8]; int cstamp;          /* bodies built lately, by the knobs they were built for */
    float rip_sh, rip_tab[257]; int rip_ok;
    int   o_tab, o_shv, o_budget, o_q15, o_stab, o_wave, o_link, o_copy;
#ifndef WT_N
#define WT_N 512                              /* Shimmer wavetable length */
#endif
    float wt[29][WT_N + 1];                   /* Shimmer wavetables: one cycle at centres 2^(i/4), i = 0..28 */
    /* the body grid (RXY_OPT_BODYTAB): per Type x Bloom point, per mode: log ratio, gain, log ring share */
    int   gN;                                 /* modes the grid holds (0: not built) */
    float grid[21 * 17][3][RXY_MAX_MODES];
    float ntab[4096];                         /* strike noise table */
    float q15th;                              /* angle above which modes ring in 16 bits */
} rxy_engine;

void  rxy_init(rxy_engine *e, float sample_rate);
void  rxy_set(rxy_engine *e, rxy_param p, float value);
float rxy_get(const rxy_engine *e, rxy_param p);
void  rxy_note_on(rxy_engine *e, int note, float velocity);
void  rxy_note_off(rxy_engine *e, int note);
void  rxy_all_off(rxy_engine *e);                 /* silence at once */
void  rxy_process(rxy_engine *e, float *out, int frames);
int   rxy_active_voices(const rxy_engine *e);

#ifdef __cplusplus
}
#endif
#endif
