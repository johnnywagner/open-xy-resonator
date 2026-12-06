// resonator: the Hollow machine's screen, the turned form, ported line for line from
// hollow_opxy_final/ui/hollow/display.cpp (C++ on the SDK) to this shim, with the user's dialed-in look
// from the Hollow look lab (saved 2026-11-23: `lab_look` below) built in.
//
// A tower and fourteen hairline rings stacked on it. Hollow had eight controls; resonator has four. Resonator's
// knobs set the widths Hollow's first page set (Hollow's control in brackets):
// (Shown as resonator since 25 Nov; its knobs now body, color, texture, warble.)
//   body       the base [Type]; the header shows its value 00..99
//   color      the lower middle [Stretch]
//   texture    the upper middle [Tone]
//   warble     the top [Shimmer]
// Hollow's second page stays where the user left it in the lab (Ripple 00, Spin 00, Whoop 50, Scan 99)
// with the lab's effects; every note swells up the stack, timed by the amp envelope, as the lab had it.
#include "common.h"

enum {   // Hollow's look switches (display.cpp form::Look)
    lab_marker, tower_look, width_look, bar_look, height_look, life_look, swell_attack,
    ripple_mode, spin_mode, whoop_mode, scan_mode, ripple_amount, spin_amount, whoop_amount_look, scan_amount,
    shade_look, stroke_look, strike_look, solo_look, past_look, ripple_speed, spin_speed, whoop_speed, scan_speed,
    spread_look, effect_set, tip_angle, tip_lean, tip_width, tip_trail, tip_way, tip_side,
    env_scale, swell_decay, swell_release, swell_smallest, swell_base, swell_full, swell_overlap, spare_39, looks
};
enum { alternate, stretch_lag, wobble, orbit, approach, bounce, surface_wave, light_orbit, no_effect };
// the user's dialed-in look, from the Hollow look lab's saved settings (2026-11-23)
static const u8 lab_look[looks] = {0, 1, 91, 0, 129, 0, 56, 0, 6, 1, 8, 0, 0, 0, 1, 0, 0, 0, 0, 1,
                                   101, 48, 159, 164, 0, 3, 102, 96, 73, 38, 0, 0, 130, 63, 61, 76, 27, 166, 1, 0};
// and its second page
static const i32 lab_ripple = 0, lab_spin = 0, lab_whoop = 0x3fffffff, lab_scan = 2126008810;   // 00, 00, 50, 99

#define RINGS 14
#define FIRST_RING 0
#define PLATE 14          // the plate's left side, right side, top
#define TOWER 17          // the tower's left and right sides
#define RING_OUT 640      // ms: the quickest a swell's ringing fades, so a short release still finishes its swell
#define PACE_CAP 1229     // Q10 s: the most a stage adds to a swell's pace (soft), so long envelopes don't drag
#define HELD 640          // Q10 s: what a held, sustaining note adds at the least: a middling swell (27 Nov; was 2 s, the
                          // widest), the widest and slowest kept for long attacks and releases

typedef struct {
    u32 initialized, track, serial, off, newest;
    i32 since, level, climb[4];   // climb: each swell's time to the top at its pace, Q10 s
    sc_env env[4];                // each swell's note: the OP-XY's amp envelope, run as its voice runs it (common.h)
    i32 pulse[4];
    i32 fade[4];                  // each swell's ringing as drawn, Q12: its note's loudness, falling no faster than RING_OUT
    u32 phase[4];
} resonator_state;

static i32 clampi(i32 v, i32 lo, i32 hi) { return v < lo ? lo : v > hi ? hi : v; }
static i32 smooth12(i32 a) { a = clampi(a, 0, 4096); return (((a * a) >> 12) * (12288 - 2 * a)) >> 12; }
static const i32 log_table[17] = {0, 5732, 11136, 16248, 21098, 25711, 30109, 34312, 38336,
                                  42196, 45904, 49472, 52911, 56229, 59434, 62534, 65536};
static const u32 exp_table[17] = {65536, 68438, 71468, 74632, 77936, 81386, 84990, 88752, 92682,
                                  96785, 101070, 105545, 110218, 115098, 120194, 125515, 131072};
static i32 log2_q16(u32 x) {
    if (!x) return -(32 << 16);
    i32 e = 31;
    while (!(x >> e)) --e;
    const u32 m = e >= 16 ? x >> (e - 16) : x << (16 - e);
    const u32 f = m - 65536u, j = f >> 12, w = f & 4095u;
    return ((e - 16) << 16) + log_table[j] + (((log_table[j + 1] - log_table[j]) * (i32)w) >> 12);
}
static u32 exp2_q16(i32 y) {
    if (y < -(31 << 16)) return 0;
    const i32 whole = y >= 0 ? y >> 16 : -((-y + 65535) >> 16);
    const u32 f = (u32)(y - whole * 65536), j = f >> 12, w = f & 4095u;
    const u32 m = exp_table[j] + (((exp_table[j + 1] - exp_table[j]) * w) >> 12);
    if (whole >= 0) return m << (whole > 14 ? 14 : whole);
    return -whole > 31 ? 0 : m >> -whole;
}
static i32 q12(i32 q31) { return q31 < 0 ? 0 : q31 >> 19; }
static i32 cos_turns(u32 turns) { return xyd_sine((i32)(((turns & 0xffffu) * 3600u) >> 16) + 900) << 2; }   // Q12
static i32 amount(u32 choice) { return choice == 1 ? 8192 : choice == 2 ? 2048 : choice == 3 ? 0 : 4096; }
static i32 near(i32 i, i32 at) {
    const i32 d = i * 4096 - at, dd = d < 0 ? -d : d;
    return dd < 6144 ? 4096 - ((4096 * dd) / 6144) : 0;
}
// Hollow's whoop (off here: resonator has no whoop, its slot sits at 50)
static const i32 whoop_stops[5] = {24, 19, 12, 7, 0};
static i32 whoop_amount(i32 knob) { const i32 u = 4096 - knob; return (u > 2048 ? u - 2048 : 2048 - u) * 2; }
static i32 whoop_steps(i32 knob) {
    const i32 a = whoop_amount(knob);
    if (a < 164) return 0;
    return clampi(sc_sdiv((a - 164) << 14, 3932), 0, 16384);
}
static i32 whoop(i32 knob, i32 since) {
    const i32 st = whoop_steps(knob);
    if (!st) return 0;
    const i32 a = whoop_amount(knob);
    i32 n = (st + 4094) >> 12;
    if (n < 1) n = 1;
    const i32 f = st - (n - 1) * 4096;
    const i32 *s = whoop_stops + (4 - n);
    const i32 length = 113 - ((51 * a) >> 12), glide = 31;
    const i32 first = (length * f) >> 12;
    i32 from, to, local, len;
    if (since < first) { from = s[1] * 4096 + (s[0] - s[1]) * f; to = s[1] * 4096; local = since; len = first; }
    else {
        const i32 j = sc_sdiv(since - first, length);
        if (j >= n - 1) return 0;
        from = s[j + 1] * 4096; to = s[j + 2] * 4096; local = since - first - j * length; len = length;
    }
    const i32 g = glide < len ? glide : len;
    const i32 gg = g > 0 ? smooth12(sc_sdiv((local - (len - g)) << 12, g)) : 4096;
    const i32 semis = from + (((to - from) >> 6) * gg >> 6);
    return knob > 2048 ? semis : -semis;
}

static void art(xyd_art *a) {
    float p[2 * 64];
    art_begin(a, 0, 0, RINGS + 5, 16);
    const float lx[] = {153.4f, 156, 240, 206, 240, 212, 153.4f, 162};
    art_path(a, PLATE, lx, 4, G_32, G_K, .5f);
    const float rx[] = {326.6f, 156, 240, 206, 240, 212, 326.6f, 162};
    art_path(a, PLATE + 1, rx, 4, G_19, G_K, .5f);
    const float tx[] = {240, 106, 326.6f, 156, 240, 206, 153.4f, 156};
    art_path(a, PLATE + 2, tx, 4, G_32, G_K, .5f);
    const float tl[] = {153.4f, 156, 240, 206, 240, 320, 153.4f, 320};   // the tower, running off the bottom
    art_path(a, TOWER, tl, 4, G_32, G_K, .5f);
    const float tr[] = {326.6f, 156, 240, 206, 240, 320, 326.6f, 320};
    art_path(a, TOWER + 1, tr, 4, G_19, G_K, .5f);
    for (u32 i = 0; i < RINGS; i++) {   // an isometric circle of radius 44, hollow
        u32 n = pts_ellipse(p, 0, 0, 44 * 1.2247f, 44 * .7071f, 32);
        art_path(a, FIRST_RING + (int)i, p, n, ART_NONE, G_32, .88f);
    }
    // three stroke widths (27 Nov; was thin and thick): the rings' six greys thin, and five at mid and thick, where
    // the top two greys share one between them (shade() picks the entry)
    static const u32 grey[6] = {G_4B, G_64, G_7D, G_96, G_AF, G_CD};
    static const u32 deep[5] = {G_4B, G_64, G_7D, G_96, 0xBEBEBEu};
    for (u32 g = 0; g < 6; g++) art_palette(a, g, grey[g], grey[g], .88f);
    for (u32 g = 0; g < 5; g++) {
        art_palette(a, 6 + g, deep[g], deep[g], 1.5f);
        art_palette(a, 11 + g, deep[g], deep[g], 2.6f);
    }
}
// the palette entry for grey 1..6 at a width: 0 thin, 1 mid, 2 thick
static u32 shade(i32 grey, u32 width) {
    const u32 g = (u32)clampi(grey, 1, 6) - 1;
    return width == 0 ? g : (width == 1 ? 6 : 11) + (g < 4 ? g : 4);
}
static void reset(void *s) { ((resonator_state *)s)->initialized = 0; }


static void display(void *sv, const xyd_input *input, xyd_frame *frame) {
    resonator_state *state = (resonator_state *)sv;
    const u8 *look = lab_look;
    // resonator's four knobs into Hollow's eight slots
    i32 slots[8];
    slots[0] = input->parameters[0]; slots[1] = input->parameters[1]; slots[2] = input->parameters[2]; slots[3] = input->parameters[3];
    slots[4] = lab_ripple; slots[5] = lab_spin; slots[6] = lab_whoop; slots[7] = lab_scan;   // the second page as the lab left it
    i32 knob[8];
    for (u32 i = 0; i < 8; ++i) knob[i] = q12(slots[i]);
    const i32 ripple = knob[4], spin = knob[5], whoop_u = knob[6], scan = knob[7];

    // header: every knob's own value 00..99 (body reads as a number, not a body's name)
    sc_header_values(frame, input);   // the header shows each knob 00..99, as stock synths do
    const u32 ripple_rate = exp2_q16((ripple * 2277) >> 6);
    const u32 spin_rate = exp2_q16(65536 + spin * 48);
    const int sweeping = scan > 2048;
    i32 tau = 0;
    if (sweeping) {
        const i32 us = scan < 4055 ? scan : 4055;
        tau = 65536 - sc_sdiv((us - 2048) << 12, 2007) * 148;
    }

    // The amp envelope (rebuilt 26 Nov). Each swell belongs to a note and runs that note's own copy of the
    // OP-XY's amp envelope (sc_env, from the firmware's tables): a note starts its swell's attack (each of a
    // chord's notes its own, in the same frame); each key let go releases the oldest note still held; with no
    // key held, every note is in its release. The stage each note is in sets its own swell's pace and size
    // (below), as the lab had it, for as long as that stage really lasts on the device.
    const i32 dt = clampi(input->elapsed, 0, 102);
    if (!state->initialized || state->track != input->track) {
        state->initialized = 1; state->track = input->track; state->serial = input->note_serial;
        state->off = input->note_off_serial; state->newest = 0;
        state->since = 30 << 10; state->level = 0;
        for (u32 k = 0; k < 4; ++k) { state->pulse[k] = 30 << 16; state->fade[k] = 0; state->climb[k] = 0; state->env[k].stage = SC_IDLE; state->env[k].level = 0; state->env[k].from = 0; state->env[k].since = 30 << 10; }
        for (u32 p = 0; p < 4; ++p) state->phase[p] = 0;
    }
    const u32 swells = look[swell_overlap] ? 4 : 1;
    // notes started and keys let go since the last frame: a chord's notes all count, each taking its own
    // swell in the same frame (up to the swells there are; past that the rest are not shown)
    const u32 starts = input->note_serial - state->serial, ends = input->note_off_serial - state->off;
    const int fresh = starts != 0;
    state->serial = input->note_serial;
    state->since = fresh ? 0 : (state->since + dt < (30 << 10) ? state->since + dt : 30 << 10);
    const int held = input->held_notes <= 128 ? input->held_notes != 0 : state->since < 1024;
    const u32 let_go = input->held_notes <= 128 ? (ends < swells ? ends : swells) : 0;
    state->off = input->note_off_serial;
    u32 started = 0;                              // the swells notes took this frame
    for (u32 n = 0; n < (starts < swells ? starts : swells); ++n) {   // each note takes a quiet swell, else the one furthest along
        u32 restart = 0;
        while (restart < swells - 1 && (started >> restart & 1u)) ++restart;
        for (u32 k = restart + 1; k < swells; ++k) {       // a quiet swell is one that has finished, not one still ringing out
            if (state->pulse[restart] == (30 << 16)) break;
            if (started >> k & 1u) continue;
            if (state->pulse[k] == (30 << 16) || state->pulse[k] > state->pulse[restart]) restart = k;
        }
        sc_env_start(&state->env[restart]);
        state->pulse[restart] = 0; state->fade[restart] = 4096; state->climb[restart] = 0;   // its own pace, from its attack
        state->newest = restart;
        started |= 1u << restart;
    }
    if (!held) for (u32 k = 0; k < 4; ++k) sc_env_release(&state->env[k]);
    else for (u32 n = 0; n < let_go; ++n) {       // each key let go releases the oldest note still held
        i32 oldest = -1;
        for (u32 k = 0; k < swells; ++k) {
            const sc_env *e = &state->env[k];
            if (e->stage >= SC_ATTACK && e->stage <= SC_SUSTAIN && !(started >> k & 1u) &&
                (oldest < 0 || e->since > state->env[oldest].since)) oldest = (i32)k;
        }
        if (oldest >= 0) sc_env_release(&state->env[oldest]);
    }
    const sc_env_knobs knobs = sc_env_read(input);
    i32 level = 0;
    for (u32 k = 0; k < 4; ++k) {
        sc_env *e = &state->env[k];
        if (k >= swells) { e->stage = SC_IDLE; e->level = 0; continue; }
        sc_env_step(e, &knobs, dt);
        e->since = xyd_clamp(e->since + dt, 0, 30 << 10);
        if (e->level > level) level = e->level;
    }
    level >>= 8;                                                          // Q12, the loudest note
    // each stage's length, as long as the sound takes to change in it on the device: the attack to full, the
    // decay and the release three time constants (26 dB along), at the lab's time scale
    const i32 times = (i32)(exp2_q16((((i32)look[env_scale] - 128) << 16) / 32) >> 4);   // Q12
#define SCALED(t) clampi(((t) * (times >> 4)) >> 8, 1, 60 << 10)
    const i32 attack = SCALED(knobs.attack <= 0 ? 1 : sc_exp2(461 - sc_env_slope(knobs.attack) - 15799));
    const i32 decay = SCALED(sc_env_span(sc_env_tau(knobs.decay < 1 ? 1 : knobs.decay), 4433));
    const i32 sustain = clampi(knobs.sustain >> 8, 0, 4096);
    const i32 release = SCALED(sc_env_span(sc_env_tau(knobs.release), 4433));
    if (input->reduced_motion) level = 0;
    state->level = level;
    const i32 since = state->since;
    const i32 moving = input->reduced_motion ? 0 : level;
    const u32 solo = look[solo_look] & 15u;

    // the header without its bar, the plate (or tower), moved up or down
    const i32 raise = ((i32)look[height_look] - 128) * 2048;   // Q12 px
    {
        const i32 lift = -(raise >> 2);                         // Q10 y
        for (u32 n = 0; n < 3; ++n) xyd_place(frame, PLATE + n, 0, lift, XYD_UNIT, 0, XYD_KEEP);
        for (u32 n = 0; n < 2; ++n) {
            if (look[tower_look] == 1) xyd_place(frame, TOWER + n, 0, lift, XYD_UNIT, 0, XYD_KEEP);
            else xyd_hide(frame, TOWER + n);
        }
    }
    const i32 top = (16 << 12) + (i32)look[width_look] * 72 * 4096 / 255;
    const i32 smallest = top < (20 << 12) ? top >> 1 : 10 << 12;
    const i32 widest = 88 * 4096;

    // The swells, as the lab had them. A note sends a swell up the stack; at the top the stack rings with it.
    // How fast it moves and how big it is, at every moment, is set by the stage its own note is in, each
    // counting only as much as the sound changes in it: the attack while it builds; held past it, the decay by how
    // far it falls (1 - sustain) and the sustain as a sustained note (HELD, or the release's swell if longer),
    // since it sounds for as long as the key is held; once let go, the release by how loud the note was then, and
    // after it the swells finish at the release's pace and size. A stage of length t paces a swell's climb at
    // base + a share of t (the lab's swell attack, decay and release shares), easing from one stage's pace to the
    // next over a tenth of a second; the ringing runs on the same clock, and the swells grow as the pace slows.
    // So a full sustain held swells middling with a short release and large and slow with a long one; let go, a short release turns it quick
    // and small and rings it out, a long one keeps it slow and large; a quick tap swells at the release's pace.
    // How long it rings (26 Nov): as long as its note sounds, as loud as the note is now in dB, as the ear
    // hears it: holding while the key is held, fading over the release, still once the note can't be heard
    // (48 dB down). The lab rang every swell out on a fixed clock instead, in about a second, so a long
    // release had nothing left to stretch.
    i32 pulse_since[4], strength[4];
    {
        const i32 base = (100 + (i32)look[swell_base] * 1100 / 255) * 1024 / 1000;   // Q10 s to the top at the quickest
#define SHARE(t, v) (((t) * (i32)(v)) >> 7)
        // its size goes with its pace: at the quickest a tight swell (the lab's smallest swell), growing as the pace
        // slows to full at the lab's full-swell time
        const i32 least = (i32)look[swell_smallest] * 4096 / 255;
        const i32 full = (i32)((exp2_q16((i32)look[swell_full] * 1542) * 102u) >> 16);
        // Each swell is paced and sized by its own note (27 Nov; one pace for all, set by the newest note, let a quick
        // later note shrink a long note's swells while they still rang).
        for (u32 k = 0; k < 4; ++k) {
            // a swell lives while its note sounds and then until it has climbed and rung out (RING_OUT at the quickest)
            const int climbing = state->pulse[k] < (307 << 6);
            if (k >= swells || (state->env[k].stage == SC_IDLE && !climbing && state->fade[k] <= 0)) {
                state->pulse[k] = 30 << 16; state->fade[k] = 0; state->climb[k] = 0; pulse_since[k] = 30 << 10; strength[k] = 0;
                continue;
            }
            const sc_env *e = &state->env[k];
            i32 stage = 0;                                                            // the share of the stage shaping its note now
            if (e->stage == SC_ATTACK) stage = SHARE(attack, look[swell_attack]);
            // Held past the attack, the sound is the decay's fall (1 - sustain of it) and then the sustain, which lasts
            // as long as the key is held and then the release: a held note at full sustain swells as a sustained one,
            // at least HELD and at least its release's swell, however short the release.
            else if (e->stage == SC_DECAY || e->stage == SC_SUSTAIN) {
                const i32 rel = SHARE(release, look[swell_release]), sustained = rel > HELD ? rel : HELD;
                stage = SHARE((decay * (4096 - sustain)) >> 12, look[swell_decay]) + ((sustained * sustain) >> 12);
            }
            // Let go, the release takes over at once, and after it the swell finishes at its pace and size. It counts
            // by how loud the note was when let go as the ear hears it, in dB (27 Nov; it was the level, so a note let
            // go at -12 dB late in a long attack counted a quarter, though it still rings three quarters as long).
            else stage = SHARE((release * sc_env_loud(e->from)) >> 12, look[swell_release]);
            const i32 want = clampi(base + stage, base, 60 << 10);                    // Q10 s to the top at this pace
            if (!state->climb[k] || input->reduced_motion) state->climb[k] = want;
            else state->climb[k] += sc_sdiv((want - state->climb[k]) * dt, dt + 102); // eased over about a tenth of a second
            const i32 climb = clampi(state->climb[k], base, 60 << 10);
            // The pace drawn: what a stage adds is eased off towards PACE_CAP (x * cap / (x + cap)), so a long release
            // still swings slower than a short one but never drags. The size follows the stage's whole length.
            const i32 over = climb - base, paced = base + (i32)sc_udiv((u32)over * PACE_CAP, (u32)(over + PACE_CAP));
            const i32 step = (i32)sc_udiv((u32)(307 << 6) * (u32)dt, (u32)paced);
            state->pulse[k] += step < 1 ? 1 : step;
            // the clock runs on while its note sounds: past 30 s it steps back 20 (a whole number of the
            // rings' swings, so they don't jump)
            if (state->pulse[k] >= (30 << 16)) state->pulse[k] -= 20 << 16;
            pulse_since[k] = state->pulse[k] >> 6;
            // climbing: full; at the top, as loud as its note, but fading out over RING_OUT at the quickest
            const i32 loud = pulse_since[k] < 307 ? 4096 : sc_env_loud(e->level);
            const i32 slower = state->fade[k] - (dt * 4096) / RING_OUT;
            state->fade[k] = loud > slower ? loud : slower > 0 ? slower : 0;
            i32 grown = 4096;
            if (full > base) {
                const i32 tt = clampi((i32)sc_udiv((u32)(climb - base) << 12, (u32)(full - base)), 0, 4096);
                grown = (i32)(((exp2_q16(tt << 5) - 65536u) >> 4) / 3u);               // (2^2t - 1) / 3
            }
            strength[k] = least + (((4096 - least) * grown) >> 12);
        }
    }
    i32 struck[4], struck_all = 0;
    for (u32 k = 0; k < 4; ++k) {
        struck[k] = input->reduced_motion || k >= swells || pulse_since[k] >= (30 << 10) ? 0 : (state->fade[k] * strength[k]) >> 12;
        struck_all += struck[k];
    }
    const u32 strike = solo ? 1 : look[strike_look];
    i32 energy = 0;
    if (strike == 2 || strike == 3)
        for (u32 k = 0; k < 4; ++k) if (struck[k])
            energy += pulse_since[k] < 307 ? (smooth12((i32)sc_udiv((u32)pulse_since[k] << 12, 307u)) * strength[k]) >> 12 : struck[k];
    if (energy > 4096) energy = 4096;

    u32 effect[4], speed[4];
    i32 depth[4], kick[4], pace[4];
    for (u32 p = 0; p < 4; ++p)
        pace[p] = (i32)(exp2_q16((((i32)look[ripple_speed + p] - 192) << 16) / 48) >> 4);
    for (u32 p = 0; p < 4; ++p) {
        effect[p] = look[ripple_mode + p];
        if (effect[p] >= no_effect || (solo && !(solo & (1u << p)))) effect[p] = no_effect;
    }
    {
        const i32 u_ripple = ripple > 20 ? 1843 + ((2253 * ripple) >> 12) : 0;
        const i32 u_spin = spin > 20 ? (i32)(exp2_q16((log2_q16((u32)spin << 4) * 45) / 100) >> 4) : 0;
        const int whoop_on = whoop_steps(whoop_u) != 0;
        const i32 raw[4] = {u_ripple, u_spin,
                            whoop_on ? (effect[2] == stretch_lag ? 4096 : whoop_amount(whoop_u)) : 0,
                            sweeping ? 4096 : scan * 2};
        speed[0] = ripple_rate * 3 / 2;
        speed[1] = spin_rate;
        speed[2] = 65536;
        speed[3] = 65536;
        const u32 slowest[4] = {98304, 131072, 65536, 65536};
        const i32 keepv = look[spread_look] == 1 ? 2048 : look[spread_look] == 2 ? 0 : 4096;
        for (u32 p = 0; p < 4; ++p) {
            if (keepv != 4096 && speed[p] > slowest[p]) {
                const i32 base = log2_q16(slowest[p]);
                speed[p] = exp2_q16(base + (((log2_q16(speed[p]) - base) * keepv) >> 12));
            }
            speed[p] = ((speed[p] >> 4) * (u32)pace[p]) >> 8;
        }
        const i32 lively = input->reduced_motion ? 0 : 4096;
        for (u32 p = 0; p < 4; ++p) {
            const i32 fullv = effect[p] == no_effect ? 0 : (raw[p] * amount(look[ripple_amount + p])) >> 12;
            depth[p] = (fullv * (effect[p] == stretch_lag ? moving : lively)) >> 12;
            kick[p] = fullv;
            if (lively) state->phase[p] += ((((speed[p] >> 4) * 4096u) >> 8) * (u32)dt) >> 10;
        }
    }
    i32 scan_band = 0;
    if (sweeping) {
        const i32 tau_q10 = (i32)(exp2_q16(tau) >> 6);
        const i32 paced = ((since < (1 << 18) ? since : (1 << 18)) * pace[3]) >> 12;
        const i32 x = (i32)sc_udiv((u32)paced << 12, (u32)(tau_q10 > 0 ? tau_q10 : 1));
        const i32 fall = (i32)(exp2_q16(-((x > 65535 ? 65535 : x) * 5909 >> 12 << 4)) >> 4);
        scan_band = (1024 + ((3072 * fall) >> 12)) * 13;
    }
    for (u32 i = 0; i < RINGS; ++i) {
        const i32 ii = (i32)i;
        const i32 t = ii * 3 * 4096 / 13, k = (t >> 12) > 2 ? 2 : t >> 12;
        const i32 f = smooth12(t - k * 4096);
        const i32 r0 = smallest + (((top - smallest) >> 12) * knob[k]);
        const i32 r1 = smallest + (((top - smallest) >> 12) * knob[k + 1]);
        i32 r = r0 + (((r1 - r0) * f) >> 12);
        const i32 resting = clampi(r / 176, 1, 2 * XYD_UNIT);
        i32 swell = 0, dx = 0, dy = 0, light = 0;
        if (energy) swell += (energy * 410) >> 12;
        for (u32 n = 0; n < 4; ++n) {
            if (!struck[n]) continue;
            if (strike == 4 || strike == 5) {
                const i32 at = strike == 4 ? pulse_since[n] * 213 : 13 * 4096 - pulse_since[n] * 213;
                const i32 a = (near(ii, at) * struck[n]) >> 12;
                swell += (a * 164) >> 12; dy -= a; light += a;
            }
            if (strike == 0 || strike == 3) {
                const i32 d = pulse_since[n] * 213 - ii * 4096;
                if (d > 0 && d < 3 * 4096) swell += ((xyd_sine((d * 75) >> 9) << 2) * ((614 * struck[n]) >> 12)) >> 12;
            }
        }
        i32 tilt = 0;
        const i32 h = ii * 4096 / 13;
        for (u32 p = 0; p < 4; ++p) {
            const i32 s = depth[p], kk = (kick[p] * (struck_all < 8192 ? struck_all : 8192)) >> 12;
            if (!s && !kk) continue;
            const u32 ph = state->phase[p];
            i32 swing_k = 0;
            for (u32 n = 0; n < 4; ++n) {
                if (!struck[n]) continue;
                const i32 ring_since = pulse_since[n] - ii * 15 > 0 ? pulse_since[n] - ii * 15 : 0;
                swing_k += (((kick[p] * struck[n]) >> 12) * cos_turns((u32)ring_since * 160u)) >> 12;
            }
            if (p == 3 && sweeping) {
                const i32 at = look[tip_way] ? 16 * 4096 - scan_band : scan_band;
                const i32 reach = 2048 + (i32)look[tip_width] * 14336 / 255;
                const i32 behind = reach + (i32)look[tip_trail] * 32768 / 255;
                const i32 d = ii * 4096 - at;
                const int passed = look[tip_way] ? d < 0 : d > 0;
                const i32 dd = d < 0 ? -d : d, span = passed ? behind : reach;
                if (dd >= span) continue;
                i32 a = (((4096 - (i32)sc_udiv((u32)dd << 12, (u32)span)) * (s + kk)) >> 12);
                if (look[tip_side] == 1 || (look[tip_side] == 2 && (i & 1))) a = -a;
                tilt += (a * (i32)look[tip_angle] * 100 / 255) >> 12;
                dx += (a * (i32)look[tip_lean] * 4 / 255);
                continue;
            }
            switch (effect[p]) {
            case alternate: { const i32 w = (cos_turns(ph) * s) >> 12; swell += (((i & 1) ? -w : w) * 205) >> 13; break; }
            case stretch_lag: {
                const i32 lag = ii * 12, tt = since - lag;
                const i32 sw = p == 2 ? whoop(whoop_u, tt <= 0 ? 0 : ((tt < (1 << 18) ? tt : (1 << 18)) * pace[2]) >> 12)
                                      : cos_turns(ph - ((speed[p] * (u32)lag) >> 10)) * 24;
                dy += (((sw / 2) * ii / 13) * s) >> 12;
                break;
            }
            case wobble: {
                const i32 a = ((cos_turns(ph - (u32)ii * 1638u) * s) >> 12) + swing_k;
                tilt += (a * (15 + ((25 * h) >> 12))) >> 12;
                dx += (a * 2 * h) >> 12;
                break;
            }
            case orbit: {
                const u32 at = ph - (u32)ii * 2048u;
                const i32 radius = ((s + (kk * 3 >> 1)) * (1638 + ((2458 * h) >> 12))) >> 12;
                const i32 front = cos_turns(at - 16384u);
                dx += (cos_turns(at) * radius * 5 / 2) >> 12;
                dy -= (front * radius * 3 / 2) >> 12;
                light += (front * radius) >> 12;
                break;
            }
            case approach: {
                const i32 a = ((cos_turns(ph + (u32)ii * 1024u) * s) >> 12) + (kk * 3 >> 1);
                const i32 w = (a * (2048 + (h >> 1))) >> 12;
                swell += (w * 123) >> 12; dy -= (w * 3) >> 1; light += w;
                break;
            }
            case bounce: {
                dy += (cos_turns(ph) * s) >> 13;
                dy -= (swing_k * 3 * h) >> 12;
                swell += (swing_k * (4096 - h) * 82) >> 24;
                break;
            }
            case surface_wave: {
                const i32 travel = since * 80 - ii * 4096;
                const i32 pulse = travel > -6144 && travel < 6144 ? ((near(0, travel) * kk) >> 12) * 2 : 0;
                const i32 a = ((cos_turns(ph - (u32)ii * 4681u) * s) >> 12) + pulse;
                swell += (a * 123) >> 12; dy -= (a * 3) >> 2; light += (a * 3) >> 2;
                break;
            }
            case light_orbit: {
                const i32 circling = (cos_turns(ph - (u32)ii * 2520u) * s * 3) >> 13;
                const i32 travel = since * 120 - ii * 4096;
                const i32 flash = travel > -6144 && travel < 6144 ? (near(0, travel) * kk * 3) >> 12 : 0;
                light += circling + flash;
                break;
            }
            default: break;
            }
        }
        r = (r * (4096 + swell)) >> 12;
        r = clampi(r, 6 * 4096, look[past_look] ? widest : (top < widest ? top : widest));
        r = (r + 512) & ~1023;
        const i32 x = (240 * 4096 + dx + 512) & ~1023;
        const i32 y = clampi((156 - 6 * ii) * 4096 + raise * -1 - dy, -60 * 4096, 316 * 4096);
        const i32 yq = (y + 512) & ~1023;
        const i32 scale = clampi(r / 176, 1, 2 * XYD_UNIT);
        static const u8 ramp[14] = {1, 1, 2, 2, 3, 3, 3, 4, 4, 4, 5, 5, 6, 6};
        i32 grey;
        switch (look[shade_look]) {
        case 1: grey = ramp[13 - i] << 12; break;
        case 2: grey = 4096 + ii * 6 * 4096 / 13; break;
        case 3: grey = 7 << 12; break;
        case 4: grey = 4 << 12; break;
        case 5: grey = (i & 1) ? 2 << 12 : 7 << 12; break;
        case 6: grey = 4096 + 6 * (i32)(sc_udiv((u32)clampi(r - 6 * 4096, 0, top) << 8, (u32)(top > 7 * 4096 ? top - 6 * 4096 : 4096)) << 4); break;
        case 7: grey = (2 << 12) + clampi((swell < 0 ? -swell : swell) * 40, 0, 5 << 12); break;
        case 8: grey = 4096 + ii * 2 * 4096 / 13; break;
        default: grey = ramp[i] << 12;
        }
        grey = clampi(grey + light + 2048, 0, 7 << 12) >> 12;
        // The stroke scales with the ring, so small rings take wider strokes. Three widths (27 Nov): thin down to
        // 27 px across the half-width, mid to 17 px, thick below; on screen a stroke stays between about 0.5 and
        // 1 px (thin then thick had jumped to 1.8 px at 30 px).
        const u32 width = look[stroke_look] == 1 ? 0 : look[stroke_look] == 2 ? 2 : resting >= 628 ? 0 : resting >= 396 ? 1 : 2;
        xyd_place(frame, FIRST_RING + i, x >> 2, yq >> 2, scale, shade(grey, width), XYD_STROKE);
        if (tilt) xyd_turn(frame, FIRST_RING + i, xyd_rotation(clampi(tilt, -120, 120)));
    }
}

typedef resonator_state sc_state;   // the screen's state by one name, so a machine can check it fits its DisplayState
const xyd_screen screen_resonator = {"resonator", {"body", "color", "texture", "warble"}, sizeof(resonator_state), art, reset, display};
