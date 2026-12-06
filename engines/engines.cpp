// Synthlab engines: resonator, additive, barcode, ether, twist, gem (docs/ENGINES.md for what each knob does).
// Each one: a control routine once per 64-sample block (pitch, knob curves, coefficients, all in log2 through
// one exp2 table), then short sample loops with their state in registers, as stock's voices do.
// Change anything here, then run tools/test.sh: the golden test says whether any engine's sound changed.
#include "engines.h"

// Gem's anti-alias taper for an operator at increment inc, 20 (0.5 - f/fs)^4, Q30 (barcode and gem)
static inline q31 fm_nf(u32 inc) {
    if (inc >= 0x80000000u) return 0;
    q31 u = HALF - (q31)(inc >> 1);
    return mul(sq(sq(u)), QF(0.625)) << 4;
}
#define L2_FS Q16(15.428491)            // log2(44100)
#define L2_NYQ Q16(30.728)                    // log2 of ~18.3 kHz as a phase increment, Q16
#define NYQ_CAP 0x6a000000u             // ~18.3 kHz as a phase increment
#define HALF_CAP 0x3a000000u            // ~10 kHz: the half rate's top (resonator)
#define ADDITIVE_CAP 0x33ac0000u  // ~8.9 kHz: additive's, two semitones under (additive_set)

static void zero(void *p, int bytes) {
    u32 *w = (u32 *)p;
    for (int i = 0; i < bytes / 4; ++i) w[i] = 0;
}
// The segment of a knob split into n equal parts, and the fraction inside it (clamped at the top).
INL int seg_of(q31 v, int n, q31 *frac) {
    int i = stepn(v, n);
    if (i >= n) { *frac = Q1; return n - 1; }
    *frac = stepfrac(v, n);
    return i;
}
// sqrt(eps) for a ring time, as eps_t60 gives eps.
INL q31 sqrt_eps_t60(i32 t60) { return (q31)exp2s((Q16(18.36) - t60 + Q16(31)) >> 1, 0); }
// A half-sine mallet: increment and amplitude for a hit lasting 2^l2t seconds, its area held.
INL void mallet(i32 l2t, q31 level, u32 *inc, q31 *amp) {
    *inc = exp2s(Q16(32) - l2t - L2_FS, 0);                  // (at the half rate)
    if (*inc > 0x2aaaaaaau) *inc = 0x2aaaaaaau;              // at least three samples, or the pulse falls between them
    *amp = mul(mul(QF(0.9), (q31)*inc), level);
}

#define NOINL static __attribute__((noinline))
// To the output rate: the half-band's two allpass paths at the half rate (each 2 first-order sections; old Resonator's),
// the even outputs from one, the odd from the other. Worked at half scale, so no state overflows.
static const q31 HB_C[4] = { 291422081, 914074010, 1498467125, 1944787603 };
// (Q4 1: the input is at a quarter scale, as resonator sums it, so it is doubled, saturating, where the others are halved;
// Q4 2: at half scale already, as ether sums it.)
template <int Q4> NOINL q31 half_up(Half *z, const q31 *in, q31 *out) {
    q31 pk = 0;
    q31 h = z->h, a0 = z->a0, a1 = z->a1, b0 = z->b0, b1 = z->b1;
    const q31 c0 = HB_C[0], c1 = HB_C[1], c2 = HB_C[2], c3 = HB_C[3];
    for (int n = HB; n; --n) {
        const q31 s = Q4 == 1 ? adds(in[0], in[0]) : Q4 == 2 ? in[0] : in[0] >> 1; ++in;
        const q31 t0 = adds(mul(c0, subs(s, a0)), h), t1 = adds(mul(c2, subs(t0, a1)), a0);   // (saturating: a full-scale
        const q31 u0 = adds(mul(c1, subs(s, b0)), h), u1 = adds(mul(c3, subs(u0, b1)), b0);   // pulse swings the states past it)
        h = s; a0 = t0; a1 = t1; b0 = u0; b1 = u1;
        if (Q4 == 1) { out[0] = t1; out[1] = u1; out += 2;   // (rounded and doubled after: rs_pass, from the peak)
            const q31 ax = t1 ^ (t1 >> 31), ay = u1 ^ (u1 >> 31); pk = ax > pk ? ax : pk; pk = ay > pk ? ay : pk; continue; }
        out[0] = adds(t1, t1); out[1] = adds(u1, u1); out += 2;
    }
    z->h = h; z->a0 = a0; z->a1 = a1; z->b0 = b0; z->b1 = b1;
    return pk;
}
// ============================================================================
// 1. resonator: six resonators struck by a mallet or rubbed by a bow.
//   body      fifteen bodies by how far the first overtone sits, from close and clangy to far and pure (RESONATOR_ORD); the knob
//             steps through them.
//   color     a light on the body's modes, set by the knob (no movement): on the fundamental at 00, climbing to the top mode
//             at 99, the modes under it louder, the rest dimmed (the fundamental always keeps a share); the level kept.
//   material  00 a clean hard strike; towards 99 a bow takes over, speaking at once (the old knob's 50 .. 99: its soft half went).
//   warble    each mode beats against a twin a few hertz away (1.2 .. 5.5 Hz), deeper to 70; from 70 to 99 the depth holds and the
//             twins drift further off, every mode beating faster, to 2.5x at 99.
// Only levels move: every mode stays where the body puts it and the total level is kept. The fundamental (each body's lowest
// mode) sits on the note, as a tuned bar or bell is tuned: from C3 up it is what the ear hears.
// ============================================================================
// Resonator's rounding (rs_round), at the half-band's half scale: up to 0.8 of full scale untouched, then rounded over to 0.99
// (y = T + R p(u), u = (x - T) / R, p(u) = u (27 + u^2) / (27 + 9 u^2), tanh's Pade: slope 1 at 0, 1 and level at 3), so the lift
// over RS_LEVEL (RS_LIFT, +3 dB, resonator_light) can't reach full scale. Memoryless and rising, so resonator_level.cpp reads the
// peak before it back from the peak after. 17 points over u 0 .. 3, Q31 (R p(u), R = 0.095), drawn straight between.
static const q31 RS_KNEE[17] = { 0, 37858209, 73459165, 105024186, 131533373, 152738558, 168981594, 180945813, 189438736,
                                 195246448, 199057443, 201436091, 202824836, 203559743, 203890087, 203997251, 204010947 };
INL q31 rs_round(q31 x) {                                     // (no branch: under the knee min() keeps a, as T + knee(0) = T >= a;
    const q31 sg = x >> 31, a = subs(x ^ sg, sg);             // over it the knee, which never passes a - T; |x| saturating)
    const q31 e = a - QF(0.4), u = sat_shl(mul(e > 0 ? e : 0, QF(0.8771930)), 2);   // u / 3 = (a - T) / 3R
    const int i = stepn(u, 16); const q31 f = stepfrac(u, 16);   // (u < 1: i at most 15)
    const q31 k = QF(0.4) + RS_KNEE[i] + mul(RS_KNEE[i + 1] - RS_KNEE[i], f), y = a < k ? a : k;
    return (y ^ sg) - sg;
}
// Resonator's output from half_up<1>: each sample rounded (rs_round) and doubled. A block whose samples all stay under the knee
// (most) is only doubled; one that reaches it takes the rounding, without a branch a sample: rs_round's sums, its table as
// (T + knee, the step to the next) pairs, u clamped before the shift (the same u >> 16, all the table reads).
static const q31 RS_KP[32] = {
    858993459, 37858209, 896851668, 35600956, 932452624, 31565021, 964017645, 26509187, 990526832, 21205185, 1011732017, 16243036, 1027975053, 11964219, 1039939272, 8492923, 1048432195, 5807712, 1054239907, 3810995, 1058050902, 2378648, 1060429550, 1388745, 1061818295, 734907, 1062553202, 330344, 1062883546, 107164, 1062990710, 13696 };
NOINL void rs_pass(q31 *o, q31 pk) {
    if (pk < QF(0.4))   // (pk from |x| - 1 for a negative x: under the knee still)
        { for (int n = BLOCK; n; --n) { const q31 x = *o; *o++ = adds(x, x); } return; }
    for (int n = BLOCK; n; --n) {
        const q31 x = *o, sg = x >> 31, a = subs(x ^ sg, sg), e = a - QF(0.4);
        q31 v = mul(e > 0 ? e : 0, QF(0.8771930)); v = v < 0x1fffffff ? v : 0x1fffffff;
        const u32 u = (u32)v << 2; const q31 *kp = RS_KP + ((u >> 27) << 1);
        const q31 k = kp[0] + mul(kp[1], (q31)((u << 4) & 0x7ff00000u)), y = a < k ? a : k;
        const q31 r = (y ^ sg) - sg; *o++ = adds(r, r);
    }
}
// Where a position sits among Hollow's six bodies: the body below it (0..4) and how far toward the next (Q31), on Hollow's own
// spacing (TYPE_AT).
INL int type_of(q31 t, q31 *f) {
    int i = 0;
    while (i < 4 && t > TYPE_AT[i + 1]) i++;
    i32 r = mul(t - TYPE_AT[i], TYPE_INV[i]);
    *f = r >= (1 << 27) ? Q1 : r <= 0 ? 0 : r << 4;
    return i;
}
static const u32 WARBLE_INC[NM] = { 7480000, 12780000, 18080000, 23380000, 28680000, 33980000 };  // 1.2 .. 5.5 Hz, a block's step
// The exciters, a block at a time, out of line so the resonators' loops keep their registers.
NOINL void resonator_strike(Resonator *s, q31 *ex) {
    for (int n = 0; n < HB; ++n) {
        q31 e = 0;
        if (s->mph < 0x80000000u) {
            e = mul(sin_fast(s->mph), s->mamp);
            s->mph += s->minc;
        }
        ex[n] = e;
    }
}
// Two samples a pass, the resonator's two states taking turns as the newer one (reso_tick's sums, without moving them about).
// Saturating, so a state that grows too big (a fast bend down) clips instead of wrapping round; the same bits otherwise.
// One mode over the block, two samples a pass. Its own function per kind of input, so the compiler keeps a hardware loop and
// adds an input only where there is one.
#define RESONATOR_RING2(NAME, X0, X1) \
NOINL void NAME(Reso *m, Ramp *g, q31 gs, q31 gb, const q31 *e, const q31 *w, q31 *o) { \
    q31 a = m->y2, b = m->y1; const q31 c = m->c, r2 = m->r2, gd = g->d << 1; q31 gv = g->v;   /* (a block's ramp in HB) */ \
    (void)gs; (void)gb; (void)e; (void)w; \
    for (int n = HB / 2; n; --n) { \
        a = X0(subs(sat_shl1(mul(c, b)), mul(r2, a))); gv += gd; o[0] = adds(o[0], mul(a, gv)); \
        b = X1(subs(sat_shl1(mul(c, a)), mul(r2, b))); gv += gd; o[1] = adds(o[1], mul(b, gv)); \
        o += 2; e += 2; w += 2; \
    } \
    m->y2 = a; m->y1 = b; g->v = gv; \
}
#define RING_IN0(v) adds(v, e[0])                               // an input already scaled (struck and bowed at once)
#define RING_IN1(v) adds(v, e[1])
#define RING_BOWN0(v) adds(v, mul(w[0], gb))                  // bowed, the strike over (its term would be mul(0, gs) + ..., the same)
#define RING_BOWN1(v) adds(v, mul(w[1], gb))
#define RING_HIT0(v) adds(v, mul(e[0], gs))
#define RING_HIT1(v) adds(v, mul(e[1], gs))
#define RING_FREE(v) (v)
RESONATOR_RING2(ring_in, RING_IN0, RING_IN1)
RESONATOR_RING2(ring_bown, RING_BOWN0, RING_BOWN1)
RESONATOR_RING2(ring_hit, RING_HIT0, RING_HIT1)
RESONATOR_RING2(ring_free, RING_FREE, RING_FREE)
NOINL void ring_mix(q31 *d, const q31 *e, const q31 *w, q31 gs, q31 gb) {
    for (int n = HB; n; --n) *d++ = mul(*e++, gs) + mul(*w++, gb);
}
static void resonator_ring(Resonator *s, const q31 *ex, const q31 *bw, int striking, int bowing, q31 *out) {
    for (int k = 0; k < NM; ++k) {
        if (bowing && striking) {                             // the two inputs summed first, as the ring would
            q31 in[HB];
            ring_mix(in, ex, bw, s->gs[k], s->gb[k]);
            ring_in(&s->m[k], &s->g[k], 0, 0, in, bw, out);
        }
        else if (bowing) ring_bown(&s->m[k], &s->g[k], s->gs[k], s->gb[k], ex, bw, out);
        else if (striking) ring_hit(&s->m[k], &s->g[k], s->gs[k], s->gb[k], ex, bw, out);
        else ring_free(&s->m[k], &s->g[k], 0, 0, ex, bw, out);
    }
}
// One mode's tuning, when its pitch or ring time moves (out of line: kept apart from the body's loop, which the Blackfin
// compiler otherwise builds differently from the computer's when the loop is all inline). The decay's two exp2s only when
// the ring time moved (a bend moves only the pitch).
NOINL void resonator_tune(Resonator *s, int k, u32 inc, i32 tk) {
    Reso *m = &s->m[k];
    const q31 qd = s->kinc[k] && inc != s->kinc[k] ? subs(mul(m->c, m->y1), m->y2) : 0;   // A cos(phase) sin(w), old w
    if (!s->kinc[k] || tk != s->ktk[k]) {
        s->keps[k] = eps_t60(tk - Q16(1));                    // (a half-rate sample's decay: twice a full one's)
        s->ksq[k] = sqrt_eps_t60(tk - Q16(1));
    }
    reso_tune(m, inc, s->keps[k]);
    const q31 sn = sin_hq(inc);
    if (qd && sn > 0 && s->ksin[k] > 0) {                     // a new pitch mid-note: keep the mode's level (else a bend down
        const Recip ro = recip(s->ksin[k]);                   // jumps it up by the pitch ratio): the same phase and level at w'
        const int ns = norm_bits(sn);
        const q31 rv = mul(sn << ns, ro.m);                   // sin w' / sin w = rv * 2^(2 + ro.sh - ns)
        const int sh = 2 + ro.sh - ns;
        q31 q2 = mul(qd, rv);
        q2 = sh >= 0 ? sat_shl(q2, sh > 15 ? 15 : sh) : q2 >> (-sh > 31 ? 31 : -sh);
        m->y2 = subs(mul(m->c, m->y1), q2);
    }
    s->ksin[k] = sn; s->kinc[k] = inc; s->ktk[k] = tk;
}
// What the body's step and velocity decide (the modes' places and shares, and the light's geometry): worked out only when
// the body moves to another step (a sweep of the knob inside one step changes nothing here), in two halves (a block each).
NOINL void resonator_shape_a(Voice *v, int place) {
    Resonator *s = &v->u.resonator;
    // body: fifteen places, gong, gong-drum, drum, drum-string, string, string-bar, bar, marimba, tine (Hollow's places), then
    // kettle, plate, tube, bell, glass, bowl, each on its own (no blends), ordered by sound (RESONATOR_ORD)
    q31 tf;
    int ti;
    const int st = RESONATOR_ORD[place];                      // knob place -> body
    {
        static const uint8_t OLD[9] = { 0, 1, 2, 3, 4, 5, 6, 8, 10 };   // Hollow's places among its eleven
        if (st < 9) {
            const int so = OLD[st], bi = so >> 1;
            const q31 pt = bi >= 5 ? TYPE_AT[5] : TYPE_AT[bi] + ((so & 1) ? (TYPE_AT[bi + 1] - TYPE_AT[bi]) >> 1 : 0);
            ti = type_of(pt, &tf);
        } else { ti = st - 3; tf = 0; }
    }
    const i32 *rb = HOL_R + (ti + 1) * NM, *ra = st == 3 ? DS_R : rb - NM;   // (drum-string: from its own drum end, DS_R)
    const q31 *aa = HOL_A + ti * NM, *ab = aa + NM;
    i32 *lrs = s->blrs, top = 0;
    q31 *nk = s->bnk, at[NM];
    for (int k = 0; k < NM; ++k) {                            // the body's modes
        lrs[k] = ra[k] + mul(rb[k] - ra[k], tf);              // between two bodies in log ratio, as Hollow does
        if (lrs[k] > top) top = lrs[k];
    }
    {                                                         // the strike's share for each mode, its total level held
        i32 S = mul(Q16(2), Q1 - v->vel);
        Recip rt = recip(top << 11);
        q31 e = 0;
        for (int k = 0; k < NM; ++k) {
            at[k] = sat_shl(mul(lrs[k] << 11, rt.m), rt.sh + 2 > 15 ? 15 : rt.sh + 2);   // where it is in the body, 0 .. 1
            // |sin((k + 1) pos)|, struck near the edge (0.11 of the way) where every mode answers; worked out once
            static const q31 SHK[NM] = { 1366455783, 1368858634, 1848429160, 2109446132, 2121045330, 1881853714 };
            nk[k] = mul(mul(lerp(aa[k], ab[k], tf), SHK[k]), exp2q(-mul(S, at[k])));
            e += sq(nk[k]) >> 3;
        }
        s->se = e;
    }
    s->sti = ti; s->stf = tf; s->btop = top;
}
NOINL void resonator_shape_b(Resonator *s) {
    const i32 ti = s->sti, top = s->btop; const q31 tf = s->stf;
    const i32 *ta = HOL_T + ti * 3, *tb = ta + 3;
    q31 *nk = s->bnk;
    {
        const q31 e = s->se;
        Recip rn = recip(sqrt_q31(e > 0x1000 ? e : 0x1000));
        for (int k = 0; k < NM; ++k) nk[k] = sat_shl(mul(mul(nk[k], QF(0.4716)), rn.m), rn.sh + 2);   // (0.3535 until 26 Nov 2026: +2.5 dB)
        q31 e0 = 0;
        for (int k = 0; k < NM; ++k) { q31 w = nk[k] >> 2; e0 += mul(w, w); }
        s->be0 = sqrt_q31(e0);                                // (the light's level kept against it)
    }
    i32 wd = mul(top, QF(0.3));                               // the light's width, 0.3 of the body's span
    wd = wd < Q16(0.09) ? Q16(0.09) : wd > Q16(0.5) ? Q16(0.5) : wd;
    s->boff = mul(wd, QF(0.65)) << 2;                         // 2.6 widths: where the light touches no mode
    s->bhiR = mul(top, QF(0.93));                             // where the fall starts
    s->bover = top + s->boff;                                 // past the top mode, out of reach
    { const Recip rw = recip(wd << 12); s->brw = rw.m; s->brsh = rw.sh; }   // 1 / w, once
    for (int kk = 0; kk < 3; ++kk) s->btk[kk] = Q16(5.3219) + ta[kk] + mul(tb[kk] - ta[kk], tf);   // the fundamental rings
}                                                                                                   // 40 s, the overtones their share (resonator_tk)
// Mode k's ring time (log2 s): the body's (btk), shorter as texture bows (2 s at 99, so the bow speaks at once and holds its
// level), and a struck one an octave longer (fundamental 80 s; 40 s until 3 Dec 2026, which faded out of hearing in a held
// note) fading out by texture 25, so the bowed textures ring as they did.
INL i32 resonator_tk(const Resonator *s, int k, q31 bow) {
    const q31 ext = bow >= QF(0.25) ? 0 : Q1 - (bow << 2);
    return s->btk[k < 2 ? k : 2] - mul(Q16(4.2), bow) + mul(Q16(1), ext);
}
// Mode k to the latest pitch, body and material: its tuning and its strike's and bow's gains.
NOINL void resonator_mode(Resonator *s, int k) {
    const q31 bow = s->bbow;
    u32 inc = exp2s(s->bx + s->blrs[k], 0);
    if (inc > HALF_CAP) { s->gs[k] = s->gb[k] = 0; s->bcap |= 1u << k; return; }   // above ~10 kHz: the mode fades out
    s->bcap &= ~(1u << k);
    inc <<= 1;                                                // the modes ring at the half rate
    const i32 tk = resonator_tk(s, k, bow);
    if (inc != s->kinc[k] || tk != s->ktk[k]) resonator_tune(s, k, inc, tk);   // again only when the pitch or ring time moves
    const q31 gin = mul(s->ksin[k], s->bnk[k]);
    s->gs[k] = gin;
    s->gb[k] = mul(mul(mul(s->ksq[k], gin), bow), QF(0.75)) << 2;       // bowed modes settle near sigma / 2 sqrt(eps)
}
// The body, material and note, kept while they hold. A note's first block works them all out. After that a change only
// marks what it touches: the body's two halves, the light (color, material or the body moved) and which modes to retune
// (the pitch, body or material moved). resonator_slot then does them a piece a block, so a moving knob or a bend costs a held
// note's block or barely more (each mode retunes within six blocks, 9 ms, of a change: inaudible).
INL void resonator_body(Voice *v, const q31 *p) {
    Resonator *s = &v->u.resonator;
    const i32 place = (((u32)p[0] >> 16) * 15u) >> 15;
    if (!s->bset) {
        resonator_shape_a(v, place); resonator_shape_b(s);
        s->bkey[0] = place; s->bkey[1] = s->bbow = p[2]; s->bkey[2] = v->note; s->bx = note_log2inc(v->note);
        for (int k = 0; k < NM; ++k) resonator_mode(s, k);
        s->bset = 1;
        return;
    }
    if (place != s->bkey[0]) { s->bkey[0] = place; s->pend |= 1; }
    if (p[2] != s->bkey[1]) { s->bkey[1] = s->bbow = p[2]; s->pend |= 4; s->tq = 0x3f; }
    if (v->note != s->bkey[2]) { s->bkey[2] = v->note; s->bx = note_log2inc(v->note); s->tq = 0x3f; }
    if (p[1] != s->lc) s->pend |= 4;
}
// The next modes' retuning, in turn: up to m, or one whose ring time moved too (material: the costlier kind).
NOINL void resonator_tunes(Resonator *s, int m) {
    for (int n = 0; n < m && s->tq; ++n) {
        int k = s->tr;
        while (!(s->tq >> k & 1)) k = k == NM - 1 ? 0 : k + 1;
        const int ring = s->ktk[k] != resonator_tk(s, k, s->bbow);
        if (ring && n) return;
        resonator_mode(s, k);
        s->tq &= ~(1 << k); s->tr = k == NM - 1 ? 0 : k + 1;
        if (ring) return;
    }
}
NOINL void resonator_light(Resonator *s, const q31 *p);
// The light's half of the control: what is waiting, in turn (the body's first half, its second, the light, two modes'
// tuning), one a block. Nothing waits while the knobs and the pitch hold, so a held note never runs it (the light it would
// work out is the one it already has: the same sound).
NOINL void resonator_slot(Voice *v, const q31 *p) {
    Resonator *s = &v->u.resonator;
    for (int i = 0; i < 4; ++i) {
        const int kd = (s->rot + i) & 3;
        if (kd == 0 && (s->pend & 1)) { resonator_shape_a(v, s->bkey[0]); s->pend = (s->pend & ~1) | 2; }
        else if (kd == 1 && (s->pend & 2)) { resonator_shape_b(s); s->pend = (s->pend & ~2) | 4; s->tq = 0x3f; }
        else if (kd == 2 && (s->pend & 4)) { resonator_light(s, p); s->pend &= ~4; }
        else if (kd == 3 && s->tq && !(s->pend & 3)) resonator_tunes(s, s->bbow ? 1 : 2);
        else continue;
        s->rot = kd + 1;
        return;
    }
}
// The per-block control, in two halves taking turns (each block runs one, the note's first runs both): the light (where
// color's light is and each mode's lit level) and the levels (warble and each mode's gain), every ramp over the
// two blocks to the next.
INL void ramp_to2(Ramp *r, q31 target) { r->d = ((target >> 1) - (r->v >> 1)) >> 6; }
// Resonator's level, set in the synthesis with no limiter after it (as stock's engines are): by body place x color x material
// (9 x 9 each, read between), Q8 octaves under the full level (1.68: +4.5 dB on 0.92), what holds the place's loudest peak,
// its worst note (C1 .. C7) and warble (00 .. 99) at full velocity, at 0.92 of full scale. tools/measure/resonator_level.cpp
// measures it and prints the table (paste it in and run again to check).
static const int16_t RS_LEVEL[15][9][9] = {
    {
        {    0,    0,    0,    0,  -23,  -26, -105, -204, -222, },
        {    0,    0,  -11,  -40,  -81, -106, -133, -208, -228, },
        {  -13,  -38,  -64,  -92, -120, -150, -182, -257, -235, },
        {  -39,  -64,  -89, -117, -143, -173, -200, -302, -298, },
        {  -48,  -70,  -94, -120, -146, -173, -200, -225, -249, },
        {  -54,  -75,  -97, -121, -144, -170, -195, -218, -237, },
        {  -52,  -74,  -96, -118, -141, -167, -192, -216, -237, },
        {  -42,  -63,  -85, -107, -132, -158, -184, -209, -232, },
        {  -22,  -45,  -66,  -91, -119, -147, -175, -200, -232, },
    },
    {
        {    0,    0,    0,    0,    0,    0,  -97, -154, -197, },
        {    0,    0,    0,    0,  -21,  -64, -110, -157, -204, },
        {    0,    0,   -9,  -34,  -71, -109, -150, -191, -232, },
        {  -16,  -38,  -60,  -82, -106, -140, -176, -211, -247, },
        {  -48,  -70,  -91, -113, -135, -160, -194, -228, -261, },
        {  -54,  -76,  -99, -121, -142, -163, -193, -226, -259, },
        {  -58,  -82, -104, -126, -148, -168, -190, -212, -242, },
        {  -56,  -80, -102, -124, -146, -166, -188, -210, -229, },
        {  -40,  -62,  -86, -108, -127, -154, -184, -214, -241, },
    },
    {
        {    0,    0,    0,    0,    0,  -31,  -90, -143, -184, },
        {    0,    0,    0,    0,   -1,  -38,  -92, -141, -189, },
        {    0,    0,    0,  -11,  -43,  -82, -122, -161, -212, },
        {    0,    0,  -17,  -43,  -73, -108, -138, -172, -210, },
        {  -27,  -50,  -72,  -94, -116, -137, -158, -179, -223, },
        {  -53,  -75,  -98, -120, -142, -163, -184, -206, -223, },
        {  -54,  -77,  -99, -121, -143, -164, -186, -207, -229, },
        {  -57,  -81, -103, -125, -147, -168, -190, -210, -232, },
        {  -46,  -71,  -93, -115, -137, -158, -180, -200, -238, },
    },
    {
        {    0,    0,    0,    0,    0,  -22,  -87, -141, -182, },
        {    0,    0,    0,    0,   -2,  -44,  -89, -150, -201, },
        {    0,    0,    0,  -21,  -55,  -94, -132, -172, -215, },
        {    0,    0,  -25,  -55,  -89, -123, -159, -195, -232, },
        {   -1,  -27,  -58,  -88, -118, -149, -184, -206, -236, },
        {  -17,  -39,  -68,  -97, -126, -157, -189, -288, -251, },
        {  -39,  -58,  -80, -105, -132, -161, -193, -219, -249, },
        {  -53,  -70,  -92, -115, -137, -161, -188, -211, -242, },
        {  -51,  -67,  -87, -109, -131, -150, -182, -212, -246, },
    },
    {
        {    0,    0,    0,    0,    0,  -25,  -88, -140, -184, },
        {    0,    0,    0,    0,    0,  -29,  -211, -265, -186, },
        {    0,    0,   -3,  -21,  -56,  -94, -134, -171, -200, },
        {    0,    0,  -18,  -57,  -89, -136, -189, -237, -273, },
        {   -4,  -28,  -57,  -88, -113, -138, -192, -246, -288, },
        {  -15,  -39,  -64,  -89, -113, -128, -149, -194, -244, },
        {  -22,  -45,  -68,  -90, -111, -135, -162, -218, -258, },
        {  -28,  -51,  -73,  -95, -116, -138, -173, -226, -266, },
        {   -4,  -28,  -52,  -75, -102, -128, -151, -177, -233, },
    },
    {
        {    0,    0,    0,    0,    0,  -28,  -87, -138, -178, },
        {    0,    0,    0,    0,    0,  -36,  -94, -144, -184, },
        {    0,    0,    0,    0,  -24,  -78, -127, -168, -211, },
        {    0,    0,    0,    0,  -40,  -98, -153, -203, -243, },
        {    0,    0,    0,  -21,  -57,  -94, -148, -219, -273, },
        {    0,    0,   -4,  -39,  -76, -115, -155, -195, -235, },
        {    0,    0,  -36,  -73, -115, -157, -201, -247, -290, },
        {    0,    0,  -35,  -72, -110, -146, -185, -226, -264, },
        {    0,    0,   -2,  -19,  -60,  -96, -134, -169, -206, },
    },
    {
        {    0,    0,    0,    0,    0,    0,  -59, -146, -181, },
        {    0,    0,    0,    0,    0,    0, -101, -149, -192, },
        {    0,    0,    0,  -12,  -55, -106, -162, -208, -244, },
        {    0,    0,  -14,  -58,  -95, -131, -180, -228, -265, },
        {    0,  -13,  -41,  -77, -115, -151, -186, -219, -246, },
        {  -18,  -41,  -63,  -93, -129, -164, -197, -227, -253, },
        {   -6,  -26,  -53,  -81, -115, -150, -187, -225, -259, },
        {    0,    0,  -17,  -56,  -98, -142, -189, -236, -279, },
        {    0,    0,   -7,  -46,  -88, -132, -177, -222, -265, },
    },
    {
        {    0,    0,    0,    0,    0,   -3,  -92, -142, -183, },
        {    0,    0,    0,    0,   -3,  -39,  -96, -149, -191, },
        {    0,    0,   -8,  -40,  -75, -101, -124, -163, -201, },
        {    0,    0,   -6,  -18,  -57,  -89, -120, -159, -197, },
        {  -27,  -56,  -84, -114, -203, -202, -224, -258, -285, },
        {  -31,  -61,  -89, -120, -206, -187, -214, -241, -274, },
        {  -16,  -43,  -70,  -98, -127, -215, -187, -217, -248, },
        {  -38,  -65,  -92, -123, -153, -180, -280, -281, -303, },
        {  -10,  -34,  -64,  -94, -126, -157, -188, -218, -246, },
    },
    {
        {    0,    0,    0,    0,    0,    0,  -47,  -98, -134, },
        {    0,    0,    0,    0,    0,  -28,  -86, -144, -173, },
        {    0,    0,    0,    0,    0,  -29,  -81, -137, -164, },
        {    0,    0,    0,    0,  -12,  -26,  -62, -128, -158, },
        {    0,    0,    0,    0,  -12,  -24,  -68, -148, -190, },
        {    0,    0,    0,    0,    0,  -12,  -71, -137, -183, },
        {    0,    0,    0,    0,    0,   -1,  -51, -117, -170, },
        {    0,    0,    0,    0,    0,   -1,  -59, -117, -175, },
        {    0,    0,    0,    0,    0,    0,  -49, -104, -150, },
    },
    {
        {    0,    0,    0,    0,    0,  -32,  -91, -141, -180, },
        {    0,    0,    0,    0,    0,  -40,  -99, -150, -190, },
        {    0,    0,    0,    0,  -38,  -86, -138, -189, -236, },
        {    0,    0,    0,   -6,  -58, -112, -167, -218, -264, },
        {    0,    0,  -24,  -62, -102, -150, -200, -249, -291, },
        {    0,   -8,  -24,  -49,  -77, -105, -140, -177, -214, },
        {    0,  -26,  -50,  -76,  -93, -117, -157, -183, -229, },
        {   -6,  -38,  -64,  -86, -106, -130, -158, -191, -227, },
        {    0,  -10,  -24,  -54,  -79, -104, -126, -166, -211, },
    },
    {
        {    0,    0,    0,    0,    0,  -34,  -87, -134, -177, },
        {    0,    0,    0,    0,   -8,  -58, -113, -167, -212, },
        {    0,    0,    0,  -24,  -60,  -97, -152, -199, -234, },
        {    0,  -13,  -24,  -51,  -75, -100, -134, -184, -220, },
        {    0,  -13,  -48,  -90, -101, -135, -171, -215, -271, },
        {    0,  -16,  -38,  -59,  -84, -108, -151, -224, -244, },
        {    0,  -16,  -41,  -67,  -91, -111, -151, -263, -285, },
        {    0,   -5,  -42,  -73,  -97, -117, -137, -171, -225, },
        {    0,    0,  -10,  -30,  -60,  -85, -118, -166, -212, },
    },
    {
        {    0,    0,    0,    0,    0,  -20,  -77, -127, -165, },
        {    0,    0,    0,    0,    0,  -34,  -96, -146, -182, },
        {    0,    0,    0,    0,  -18,  -65, -120, -172, -218, },
        {    0,    0,    0,   -3,  -21,  -57,  -87, -140, -186, },
        {    0,    0,   -1,  -37,  -77, -117, -151, -219, -233, },
        {    0,    0,    0,  -14,  -47,  -81, -133, -189, -250, },
        {    0,    0,    0,  -11,  -41,  -57, -112, -178, -238, },
        {    0,    0,    0,    0,  -21,  -54,  -86, -144, -191, },
        {    0,    0,    0,    0,    0,  -34, -102, -155, -187, },
    },
    {
        {    0,    0,    0,    0,    0,  -28,  -87, -139, -180, },
        {    0,    0,    0,    0,    0,  -27,  -89, -142, -182, },
        {    0,    0,    0,    0,    0,  -23,  -87, -145, -187, },
        {    0,    0,    0,    0,    0,  -26,  -81, -133, -185, },
        {    0,    0,    0,    0,    0,  -36,  -85, -136, -180, },
        {    0,    0,    0,    0,  -14,  -69, -114, -153, -196, },
        {    0,    0,    0,   -4,  -50, -100, -148, -197, -234, },
        {    0,    0,    0,   -4,  -33,  -72, -112, -153, -199, },
        {    0,    0,    0,    0,    0,   -5,  -56, -114, -166, },
    },
    {
        {    0,    0,    0,    0,    0,  -16,  -74, -128, -165, },
        {    0,    0,    0,    0,    0,  -17,  -75, -128, -173, },
        {    0,    0,    0,    0,  -13,  -71, -180, -221, -263, },
        {    0,    0,    0,    0,  -52, -109, -237, -237, -269, },
        {    0,    0,    0,    0,  -18,  -61, -112, -230, -254, },
        {    0,    0,    0,    0,  -21,  -68, -107, -157, -204, },
        {    0,    0,    0,    0,  -21,  -43,  -87, -130, -176, },
        {    0,    0,    0,    0,    0,   -9,  -73, -133, -178, },
        {    0,    0,    0,    0,    0,  -25,  -86, -141, -173, },
    },
    {
        {    0,    0,    0,    0,    0,  -18,  -77, -130, -164, },
        {    0,    0,    0,    0,    0,  -24,  -83, -138, -173, },
        {    0,    0,    0,    0,    0,  -30,  -90, -155, -191, },
        {    0,    0,    0,    0,   -3,  -43, -109, -191, -210, },
        {    0,    0,    0,    0,    0,  -42, -109, -180, -217, },
        {    0,    0,    0,    0,    0,  -25,  -93, -142, -166, },
        {    0,    0,    0,    0,    0,  -32,  -89, -135, -170, },
        {    0,    0,    0,    0,    0,  -23,  -81, -140, -186, },
        {    0,    0,    0,    0,    0,  -21,  -82, -137, -175, },
    },
};
INL i32 resonator_level1(int place, q31 c, q31 m) {
    q31 fa, fb;
    const int a = seg_of(c, 8, &fa), b = seg_of(m, 8, &fb);
    const int16_t *r0 = RS_LEVEL[place][a], *r1 = r0 + 9;
    const i32 x0 = r0[b] + mul(r0[b + 1] - r0[b], fb), x1 = r1[b] + mul(r1[b + 1] - r1[b], fb);
    return x0 + mul(x1 - x0, fa);
}
NOINL void resonator_light(Resonator *s, const q31 *p) {
    const q31 *nk = s->bnk;
    s->lc = p[1];
    const i32 *lrs = s->blrs;
    q31 sp[NM];
    const q31 bonus = QF(0.15);                               // the fundamental's own share, once the light has left it, so
                                                              // the root still leads an inharmonic body (a third of this until
                                                              // 27 Nov 2026); all three at half scale, the level kept below
    const q31 fl = QF(0.02);                                  // the dark between
    const i32 R = mul(s->btop, p[1]);                         // color: where the light is, octaves over the fundamental, from the
                                                              // fundamental at 00 to the top mode at 99
    q31 e1 = 0;
    const Recip rw = { s->brw, s->brsh };                     // 1 / w
    for (int k = 0; k < NM; ++k) {
        i32 d = lrs[k] - R; if (d < 0) d = -d;
        q31 dm = mul(d << 8, rw.m); int t = rw.sh - 9;
        i32 u = t >= 0 ? sat_shl(dm, t > 15 ? 15 : t) : dm >> -t;   // |d| / w, Q16
        q31 G = 0;
        if (u < Q16(3.9)) { int gi = u >> 12; q31 gf = (u & 0xfff) << 19; G = GAUSS[gi] + mul(GAUSS[gi + 1] - GAUSS[gi], gf); }
        sp[k] = fl + (k == 0 ? bonus : 0) + mul(G, QF(0.415));  // (0.415: the light's peak, so it stays under 1)
        q31 w = nk[k] >> 2, w2 = mul(w, w);
        e1 += mul(mul(w2, sp[k]), sp[k]);
    }
    Recip rr = recip(sqrt_q31(e1 > 0x100 ? e1 : 0x100));
    q31 F = mul(s->be0, rr.m);                                // sqrt(e0 / e1) as F * 2^(sh - 29): the level kept
    int fs = rr.sh - 29 + 24;                                 // to Q24
    q31 F24 = fs >= 0 ? sat_shl(F, fs > 15 ? 15 : fs) : F >> (-fs > 31 ? 31 : -fs);
    F24 += mul(F24, mul(s->bbow, QF(0.3)));                   // texture lifts the level a little, to +2.3 dB at 99
    F24 = mul(F24, exp2q(resonator_level1(s->bkey[0], p[1], s->bbow) << 8));   // the level that keeps the peaks in (RS_LEVEL)
    for (int k = 0; k < NM; ++k) s->lit[k] = sat_shl(mul(mul(sp[k], F24), QF(1.68 * 1.4125375 / 4)), 7);   // the mode's level,
                                                              // / 4 (Q31), at most 1.68 times (+4.5 dB, 30 Nov 2026) and RS_LIFT
                                                              // over that (+3 dB, 3 Dec 2026), rs_round taking the peaks past 0.8
}
// Warble's level (tools/measure/resonator_warble.cpp measures it and fits these): log2 of the gain (Q8 octaves) at warble 00,
// 10 .. 90, 100, drawn straight between. Warble's beating takes each mode down through silence, so its top was heard 4 to
// 5 dB under 00 (long-term loudness, every body, color and texture); a strike's first peak is the same at every warble
// and already at 0.92 of full scale (RS_LEVEL), so the top can't come up: the low warble comes down to meet it instead, most
// of the way (4 dB at 00, chosen by ear after 2.5 and 3.5, 2 Dec 2026). 0 at 100: 99, the default, within 0.03 dB of before.
static const int16_t RS_WARBLE[11] = { -171, -165, -153, -134, -107, -75, -40, -18, -12, -11, 0 };
NOINL void resonator_levels(Voice *v, const q31 *p, int first) {
    Resonator *s = &v->u.resonator;
    q31 wf; const int wi = seg_of(p[3], 10, &wf);
    const q31 wl = exp2q((RS_WARBLE[wi] + mul(RS_WARBLE[wi + 1] - RS_WARBLE[wi], wf)) << 8);   // warble's level (RS_WARBLE)
    // warble: to 70 the depth (1.275: each mode's gain swings from 1 down through 0 to -1, held there) by the knob squared;
    // 70 .. 99 the depth holds and the beating speeds up
    const q31 pw = p[3] >= QF(0.7) ? Q1 : sat_shl(mul(p[3], QF(0.7142857)), 1);   // p / 0.7
    q31 wob = mul(sq(pw), QF(1.275 / 4));                     // Q29
    const q31 wm = p[3] > QF(0.7) ? sat_shl(mul(p[3] - QF(0.7), QF(0.8333)), 2) : 0;   // 0 .. 1 over 70 .. 99 (0.3 * 0.8333 * 4)
    for (int k = 0; k < NM; ++k) {
        if (s->bcap >> k & 1) {                               // above ~10 kHz (HALF_CAP): the mode fades out (its level held still, it once grew)
            if (first) ramp_set(&s->g[k], 0);
            ramp_to2(&s->g[k], 0);
            continue;
        }
        const q31 wb = (q31)WARBLE_INC[k];
        s->wph[k] += (wb + (mul(wb, mul(wm, QF(0.75))) << 1)) << 1;   // 1x .. 2.5x (two blocks to the next)
        q31 ah = (Q1 >> 1) - (mul(wob, (Q1 >> 1) - (sin_fast(s->wph[k]) >> 1)) << 1);   // half the gain, so it can pass zero
        if (ah < -(Q1 >> 1)) ah = -(Q1 >> 1);
        q31 am = mul(mul(ah, wl) << 1, s->lit[k]);
        if (first) ramp_set(&s->g[k], am);
        ramp_to2(&s->g[k], am);
    }
}
static void resonator_render(Voice *v, const q31 *p, q31 *final) {
    Resonator *s = &v->u.resonator;
    q31 out[HB];                                              // the modes, at the half rate, a quarter scale
    resonator_body(v, p);
    // a note's first block works out the body, its second the control and the mallet; the strike sounds from the third
    // (2.9 ms later), which runs neither half of the control
    if (v->first || s->st < 2) {
        if (v->first) s->st = 1;
        else {
            s->ph = 1; s->st = 2;
            resonator_light(s, p);
            resonator_levels(v, p, 1);
            // a hard contact, the tip's softness already in the modes' shares; velocity harder still (but not louder: the
            // OP-XY's own velocity sets the level, so the strike's is the one velocity 0.8 gave before)
            mallet(-(s->bx - LOG2_HZ2INC) - Q16(4.3) - mul(Q16(0.8), v->vel), mul(QF(0.8), HALF + mul(s->bbow, QF(0.1))),
                   &s->minc, &s->mamp);
            s->mph = 0;
        }
        for (int n = 0; n < BLOCK; ++n) final[n] = 0;
        return;
    }
    if (s->st == 2) s->st = 3;
    else if (s->ph ^= 1) resonator_slot(v, p);
    else { resonator_levels(v, p, 0); if (!s->bbow && !(s->pend & 3)) resonator_tunes(s, 1); }
    q31 ex[HB], bw[HB];
    int striking = s->mph < 0x80000000u, bowing = s->bbow != 0;
    for (int n = 0; n < HB; ++n) out[n] = 0;
    if (striking) resonator_strike(s, ex);                    // (only a struck ring reads ex)
    if (bowing) for (int n = 0; n < HB; ++n) { s->nlp += (mul((q31)rnd(&v->rng), QF(0.15)) - s->nlp) >> 1; bw[n] = s->nlp; }   // (~2 kHz)
    resonator_ring(s, ex, bw, striking, bowing, out);
    rs_pass(final, half_up<1>(&s->up, out, final));
}


// ============================================================================
typedef void (*RenderFn)(Voice *, const q31 *, q31 *);
static const RenderFn RENDER[ENGINE_COUNT] = {
    resonator_render, resonator_render, resonator_render, resonator_render, resonator_render, resonator_render,
};
// Each engine's state: syn_start clears only the voice's header and that (additive's less its tables, the others are under 400 bytes).
static const int STATE_BYTES[ENGINE_COUNT] = {
    (int)sizeof(Resonator), (int)sizeof(Resonator), (int)sizeof(Resonator), (int)sizeof(Resonator), (int)sizeof(Resonator), (int)sizeof(Resonator),
};
SYN_API void syn_start(Voice *v, i32 engine, i32 note_q8, q31 velocity, u32 seed) {
    engine = engine < 0 || engine >= ENGINE_COUNT ? 0 : engine;
    zero(v, (int)((char *)&v->u - (char *)v) + STATE_BYTES[engine]);
    v->engine = engine;
    v->note = note_q8;
    v->vel = clampq(velocity, 0, Q1);
    v->rng = seed ? seed : 0x9e3779b9u;
    v->first = 1;
}

// Which knobs glide (a bit each, knob 1 the lowest): as stock's engines do, each continuous knob follows the host's word through
// a one-pole, a fifth of the way a block (6.5 ms, stock Wavetable's), so an LFO, a turn or a p-lock, which the OP-XY steps once a
// block, moves the sound smoothly. The three that change the sound most a step (barcode's depth and feedback, twist's res;
// KNOB_SLOW) go a tenth of the way (13.8 ms, stock Hardsync's). It takes the word at once on a note's first block, and once within 1/1024 of it, so a
// held knob is exactly the host's (and the engines' change detectors rest). The stepped knobs take it as it is, as stock's do:
// resonator's body, barcode's ratio and color, ether's light, gem's cut. Additive's are all left as they are: it takes its
// knobs once a table round (99 ms) and crossfades.
#define KNOB_SMOOTH 0xefd60eu                                 // four bits an engine, resonator's the lowest: 0xe 0x0 0x6 0xd 0xf 0xe
#define KNOB_SLOW 0x040600u                                   // of those, the slow ones: barcode 0x6, twist 0x4
SYN_API void syn_render(Voice *v, const q31 *params, q31 *out) {
    u32 sm = v->first ? 0 : KNOB_SMOOTH >> (v->engine << 2), sl = KNOB_SLOW >> (v->engine << 2);
    q31 *kp = v->kp;
    for (int i = 4; i; --i, sm >>= 1, sl >>= 1, ++kp) {
        const q31 w = clampq(*params++, 0, Q1), d = w - *kp;
        if (UNLIKELY(d != 0))                                 // (a held knob: nothing to do)
            *kp = sm & 1 && (u32)d + (1u << 21) >= (1u << 22) ? *kp + mul(d, sl & 1 ? QF(0.1) : QF(0.2)) : w;
    }
    RENDER[v->engine](v, v->kp, out);
    v->first = 0;
}

SYN_API i32 syn_voice_size(void) { return (i32)sizeof(Voice); }
// log2 of x > 0, Q16: the top bit by a binary search, then the place in EXP2T (2^(i/256), Q30) by another, and a straight
// line inside that 1/256 octave (good to a unit of Q16).
static i32 log2_q16(u32 x) {
    i32 e = 31;
    if (!(x >> 16)) { x <<= 16; e -= 16; }
    if (!(x >> 24)) { x <<= 8; e -= 8; }
    if (!(x >> 28)) { x <<= 4; e -= 4; }
    if (!(x >> 30)) { x <<= 2; e -= 2; }
    if (!(x >> 31)) { x <<= 1; e -= 1; }
    const u32 m = x >> 1;                                     // 1.0 .. 2.0 in Q30, as EXP2T
    u32 i = 0;
    for (u32 step = 128; step; step >>= 1)
        if (EXP2T[i + step] <= m) i += step;
    const u32 a = EXP2T[i], b = EXP2T[i + 1];
    return (e << 16) + (i32)(i << 8) + (i32)(((m - a) << 8) / (b - a));
}
SYN_API i32 syn_note_q8(u32 inc) {
    if (inc == 0) return 0;
    // Equal temperament (12 x 256 Q8 a Q16 octave), so an in-tune key's increment gives that key exactly, as the player
    // plays it (note_log2inc's own step, 5461 / 256, is 0.006% wider: up to 0.4 cent at the keyboard's ends).
    const i32 d = log2_q16(inc) - LOG2_INC_A4;
    return 69 * 256 + ((d * 3 + 32) >> 6);
}
