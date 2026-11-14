function DSP(){
  const MAXM = 48, NV = 8, FADE = 64;
  const BEAM_B = [4.730040745, 7.853204624, 10.99560784, 14.13716549];
  const beamBeta = n => n < 4 ? BEAM_B[n] : (n + 1.5) * Math.PI;

  // free-free beam mode shape, ends = 1, written so large beta stays stable
  function beamShape(b, x){
    const c = Math.cos(b), s = Math.sin(b), den = Math.sinh(b) - s;
    const sigma = (Math.cosh(b) - c) / den;
    const oneMinus = (-Math.exp(-b) - s + c) / den;          // 1 - sigma
    const hyp = (oneMinus * Math.exp(b * x) + (1 + sigma) * Math.exp(-b * x)) / 2;
    return (Math.cos(b * x) - sigma * Math.sin(b * x) + hyp) / 2;
  }
  function besselJ(m, x){
    let t = 1; for (let i = 1; i <= m; i++) t *= x / 2 / i;
    let s = 0; const q = -x * x / 4;
    for (let k = 0; k < 80; k++){ s += t; t *= q / ((k + 1) * (k + 1 + m)); if (k > 6 && Math.abs(t) < 1e-15) break; }
    return s;
  }
  // circular membrane: [zero, m]
  const MEM_UNUSED = [[2.4048,0],[3.8317,1],[5.1356,2],[5.5201,0],[6.3802,3],[7.0156,1],[7.5883,4],[8.4172,2],
    [8.6537,0],[8.7715,5],[9.7610,3],[9.9361,6],[10.1735,1],[11.0647,4],[11.0864,7],[11.6198,2],
    [11.7915,0],[12.2251,8],[12.3386,5],[13.0152,3],[13.3237,1],[13.3543,9],[13.5893,6],[14.3725,4]];

  // the defaults: the saved sound of 2026-11-13 (Type, Bloom, Tune, Shimmer and the rest), so Reset comes back here
  const DEFAULTS = { type:'string', typePos:1.818181818181818, morph:'blend', xfade:true, typeSmooth:false, scanPure:false, wide:false, scan:-1,
    wideAmt:null, scanDepth:null, shapeEnv:true, scanEnv:true, scanK:null, sweepEnd:'natural', sweepCurve:'slow', scanCurve:'exp', shapeWide:true,
    scanEnd:'low', velStiff:0, stiffWide:false, hitScatter:0.06, hitJ:0, hitSrc:'tuned', typeOrder:'v2', inKey:'off', liveGlide:false, snap:'off',
    k4dyn:null, k4u:0, spinCurve:'exp', ripCurve:'exp', lean:false, paf:0.5, pafStyle:'strike', modeN:4, over:'fold', swMode:'bloom', tune:0.5, tuneMode:'clean',
    whoop:0.5, spin:0, ripple:0, k4:0.5, k4mode:'scan', radiusFlip:false, trim:1, play:'strike', hit:0.3, damping:0, material:0, stiff:0.6, stretch:0.5,
    noise:0.08, color:0.6, modes:12, shape:0.5, vel:0.8, vol:0.35, atk:0, dec:0.75, sus:1, rel:0.72, ceiling:20000, damp:false };

  const TYPES = ['membrane', 'string', 'tube', 'plate', 'pipe', 'beam', 'marimba'];   // by measured similarity; Bar and Marimba at the top, for the shine
  // p.typeOrder 'discord': most discordant (furthest from a harmonic series, roughest) to least, as measured
  const ORDERS = { similar:TYPES, discord:['membrane', 'pipe', 'beam', 'plate', 'marimba', 'string', 'tube'],   // discord: tried, dropped
    // nine bodies: the seven, with Bell beside String (nearest in sound) and Bowl between Pipe and Bar; Bar and Marimba at the top
    all:['membrane', 'bell', 'string', 'tube', 'plate', 'pipe', 'bowl', 'beam', 'marimba'],
    v2:['gong', 'membrane', 'string', 'beam', 'marimba', 'tine'] };
  const orderOf = p => ORDERS[p && p.typeOrder] || TYPES;
  // Shape (0..1, natural at 0.5): one knob that bends each body's geometry its own way
  //   marimba  0 shallow cut (xylophone, 1:3:6.5) .. 0.5 marimba (1:4:10) .. 1 deep cut (1:5:13)
  //   beam     0 clamped at one end (a tine) .. 0.5 free bar .. 1 hinged at both ends (1:4:9)
  //   pipe     the far end's opening: 0 closed (odd harmonics) .. 0.5 about 15% .. 1 open (all)
  //   tube     below 0.5 blown further from the end (harmonics drop out); above, a wider bore (upper harmonics flatten)
  //   string   below 0.5 overtones squeezed; above, a stiff wire's (piano-like) stretch
  //   membrane, plate   aspect: 0 long and narrow (0.4) .. 0.5 0.7 .. 1 square
  const CF_B = [1.875104, 4.694091, 7.854757, 10.99554];
  const cfBeta = n => n < 4 ? CF_B[n] : (n + 0.5) * Math.PI;
  const mix = (a, b, t) => Math.exp((1 - t) * Math.log(a) + t * Math.log(b));
  // Stretch and Shape are continuous. Both reach the pitch-defining low overtones only partly: the fundamental
  // never moves, the 1st overtone a quarter as far as the rest, the 2nd half, the 3rd three quarters, from the 4th on fully.
  const ANCHOR = k => Math.min(1, k / 4);
  const stretchExp = v => Math.pow(2, 2 * v - 1);
  const shapeVal = v => Math.min(1, Math.max(0, v));
  function stepInfo(p, type){              // for the screen: the first overtone as it sounds (Shape and Stretch applied)
    const raw = rawModes(Object.assign({}, p, { type, shape:shapeVal(p.shape, type) }));
    return { r: Math.pow(raw[1][0], 1 + (stretchExp(p.stretch) - 1) * ANCHOR(1)) };
  }
  const NAT_CACHE = {};
  const RAW_CACHE = new Map();
  // p.hitJ: this note's scatter, added to Hit
  function buildType(p, type){
    const h0 = p.hit;
    p = Object.assign({}, p, { type, shape:shapeVal(p.shape, type), hit:Math.min(1, Math.max(0, h0 + (p.hitJ || 0))) });
    const rk = type + '|' + p.shape.toFixed(4) + '|' + p.hit.toFixed(4) + '|' + p.material.toFixed(4) + (p.shapeWide ? 'w' : '');
    let raw0 = RAW_CACHE.get(rk);
    if (!raw0){ raw0 = rawModes(p); if (RAW_CACHE.size > 512) RAW_CACHE.clear(); RAW_CACHE.set(rk, raw0); }
    const raw = raw0.map(x => x.slice());
    if (Math.abs(p.shape - 0.5) > 1e-6 && type !== 'membrane' && type !== 'plate' && type !== 'bowl' && type !== 'bell'){
      // Shape moves the low overtones only partly (ANCHOR). Membrane and plate keep theirs: their mode lists
      // are re-sorted by Shape, so a mode's neighbour in the natural body is not the same mode.
      const key = type + Math.round(p.hit * 1000);
      const nat = NAT_CACHE[key] || (NAT_CACHE[key] = rawModes(Object.assign({}, p, { shape:0.5 })));
      // stronger Shape: above Stretch 50 the anchor lets go (all of it by 99), where the body is already bell-like
      const rel = p.shapeWide ? Math.min(1, Math.max(0, (p.stretch - 0.5) * 2)) : 0;
      for (let k = 1; k < raw.length; k++){ const w = ANCHOR(k) + (1 - ANCHOR(k)) * rel; raw[k] = [Math.exp((1 - w) * Math.log(nat[k][0]) + w * Math.log(raw[k][0]))].concat(raw[k].slice(1)); }
    }
    return finishType(p, raw);
  }
  function rawModes(p){
    let raw = [];
    const h = p.hit, sh = Math.min(1, Math.max(0, p.shape));
    const type = p.type;
    if (p.type === 'beam' || p.type === 'marimba'){
      const x = p.wide ? 0.02 + 0.96 * h : 0.5 * h, b0 = BEAM_B[0];
      const ff = n => (beamBeta(n) / b0) ** 2;
      for (let n = 0; n < MAXM; n++){
        const b = beamBeta(n); let r;
        if (p.type === 'marimba'){
          const p2 = sh < 0.5 ? mix(3, 3.99, sh * 2) : mix(3.99, 5, sh * 2 - 1);
          const p3 = sh < 0.5 ? mix(6.5, 9.92, sh * 2) : mix(9.92, 13, sh * 2 - 1);
          r = n === 0 ? 1 : n === 1 ? p2 : n === 2 ? p3 : ff(n) * p3 / ff(2);
        } else {
          const cf = (cfBeta(n) / CF_B[0]) ** 2, pp = (n + 1) ** 2;
          r = sh < 0.5 ? mix(cf, ff(n), sh * 2) : mix(ff(n), pp, sh * 2 - 1);
        }
        raw.push([r, Math.abs(beamShape(b, x) * beamShape(b, 0.11))]);   // struck at x, heard at a fixed pickup
      }
    } else if (p.type === 'string'){
      const x = p.wide ? 0.02 + 0.96 * h : 0.02 + 0.48 * h;           // along the string: end .. middle (wide: end .. end)
      const B = !p.shapeWide ? 0.004 * (2 * sh - 1)                  // stiffness: <0 squeezes, >0 stretches the top
        : sh < 0.5 ? -0.006 * (1 - 2 * sh) : 0.03 * Math.pow(2 * sh - 1, 1.5);   // wider: squeezed to stiff wire (stays in order to 12 modes)
      for (let n = 1; n <= MAXM; n++)
        raw.push([n * Math.exp(0.5 * B * (n * n - 1)), Math.abs(Math.sin(n * Math.PI * x) * Math.sin(n * Math.PI * 0.13))]);
    } else if (p.type === 'pipe' || p.type === 'tube'){
      // air columns: Material acts as Radius (wider = darker, highs lose more)
      const o = p.type === 'tube' ? 1 : Math.pow(sh, 2.74);          // pipe: opening of the far end
      const rad = p.radiusFlip ? -p.material : p.material;
      const fc = 1.5 + 30 * Math.pow(1 - (rad + 1) / 2, 2);
      const flat = p.type === 'tube' ? (p.shapeWide ? 0.15 : 0.05) * (2 * sh - 1) : 0;      // tube bore: narrow sharpens the highs, wide flattens
      // Hit is a mouth shape, as a didgeridoo player's or a talk box's: two formants (vocal-tract resonances) at
      // harmonic numbers F1, F2 lift the harmonics near them over a lowered floor. 00 neutral, then the vowels
      // oo .. oh .. ah .. eh .. ee as Hit rises. Only the column's own harmonics: no extra modes.
      const VOW = [[1.2, 2.6], [1.8, 3.4], [2.8, 4.6], [2.2, 7.0], [1.3, 9.5]];      // oo oh ah eh ee
      const mix = p.wide ? 1 : Math.min(1, Math.max(0, (h - 0.04) / 0.12));           // neutral below ~4, in by ~16
      const vp = Math.min(VOW.length - 1, Math.max(0, (h - 0.12) / 0.87 * (VOW.length - 1)));
      const vi = Math.min(VOW.length - 2, Math.floor(vp)), vf = vp - vi;
      const F1 = Math.exp((1 - vf) * Math.log(VOW[vi][0]) + vf * Math.log(VOW[vi + 1][0]));
      const F2 = Math.exp((1 - vf) * Math.log(VOW[vi][1]) + vf * Math.log(VOW[vi + 1][1]));
      for (let k = 0; k < MAXM; k++){
        const n = k + 1, r = (k + 0.5 + 0.5 * o) / (0.5 + 0.5 * o) / Math.max(0.35, 1 + flat * (n - 1) / Math.sqrt(n));
        const pk = (F) => Math.exp(-Math.pow(Math.log2(r / F) / 0.32, 2));
        let mouth = Math.max(k === 0 ? 0.75 : 0, 0.18 + 1.9 * pk(F1) + 1.5 * pk(F2));   // the fundamental keeps the pitch
        if (p.wide){                                   // wide: struck along the column, end to (near) the far end
          const xs = (p.type === 'pipe' ? 0.85 : 0.96) * h + 0.02;
          mouth = Math.abs(Math.cos(Math.PI * xs * (k + 0.5 + 0.5 * o))) * 0.97 + 0.03;
        }
        raw.push([r, (1 - mix + mix * mouth) / Math.sqrt(1 + (r / fc) ** 2), 1 / (1 + (r / fc) ** 2)]);
      }
    } else if (p.type === 'bell'){
      // a church bell, its hum as the note: hum 1, prime 2, tierce 2.4, quint 3, nominal 4, then the upper partials.
      // Shape: 00 a minor-third bell (tierce 2.38), 50 the usual, 99 a major-third bell (tierce 2.52) with a
      // sharper quint. Hit: where the clapper lands, lip (00, bright: the nominal and above) to waist (99, the hum
      // and prime). The hum rings longest, the upper partials die soonest. Shape also squeezes (heavy bell) or
      // spreads (thin bell) the partials above the nominal. Shape moves it fully: no anchoring.
      const tierce = sh < 0.5 ? mix(2.30, 2.40, sh * 2) : mix(2.40, 2.52, sh * 2 - 1), quint = mix(2.94, 3.10, sh);
      const up = sh < 0.5 ? mix(0.9, 1, sh * 2) : mix(1, 1.15, sh * 2 - 1);      // the partials above the nominal: squeezed (heavy) .. spread (thin)
      const R = [1, 2, tierce, quint, 4, 5.03, 5.34, 6.04, 8.3, 10.6, 12.9, 15.3];
      const G = [0.55, 0.7, 0.9, 0.35, 1, 0.55, 0.45, 0.4, 0.3, 0.22, 0.16, 0.12];
      const T = [2.2, 1.4, 1.1, 0.8, 1, 0.65, 0.55, 0.5, 0.4, 0.33, 0.28, 0.24];
      for (let k = 0; k < MAXM; k++){
        const r0 = k < R.length ? R[k] : R[R.length - 1] * Math.pow(1.17, k - R.length + 1), r = r0 > 4 ? 4 * Math.pow(r0 / 4, up) : r0;
        const g = k < G.length ? G[k] : 0.1 * Math.pow(0.8, k - G.length + 1), t = k < T.length ? T[k] : 0.2;
        const pos = Math.abs(Math.cos(Math.PI * (0.03 + 0.9 * h) * (0.35 + 0.42 * k)));    // nodal rings up the bell
        raw.push([r, g * (0.3 + 0.7 * pos), t]);
      }
    } else if (p.type === 'bowl'){
      // a singing bowl / wine glass: bending modes n = 2, 3, 4… (ratios 1, 2.83, 5.42, 8.77…), each a pair a hair
      // apart, so the bowl shimmers as the pair beats. Shape: how far apart (00 none, still; 50 a slow shimmer;
      // 99 a fast, rough warble). Hit: where round the rim it is struck, which sets how evenly each pair rings,
      // and so which partials beat.
      const base = n => n * (n * n - 1) / Math.sqrt(n * n + 1), b2 = base(2), d = 0.014 * sh * sh, ph = 0.6;
      const th = h * Math.PI / 2;
      for (let n = 2; raw.length < MAXM; n++){
        const r = base(n) / b2, dn = d * (1 + 0.15 * (n - 2)), fall = 1 / Math.pow(n - 1, 0.9);
        const a = Math.abs(Math.cos(n * th) * Math.cos(n * ph)), b = Math.abs(Math.sin(n * th) * Math.sin(n * ph));
        raw.push([r * (1 - dn / 2), (0.15 + a) * fall]);
        raw.push([r * (1 + dn / 2), (0.15 + b) * fall]);
      }
    } else {
      // rectangular membrane (f ~ sqrt(m^2 + (n/a)^2)) or plate (f ~ m^2 + (n/a)^2); Shape sets the aspect a
      const mem = p.type === 'membrane';
      const a = 0.4 + 0.6 * sh, L = [];
      const x = p.wide ? 0.05 + 0.9 * h : 0.07 + 0.43 * h, y = p.wide ? 0.88 - 0.8 * h : 0.09 + 0.36 * h;   // wide: corner to corner
      for (let m = 1; m <= 14; m++) for (let n = 1; n <= 14; n++){
        const q = m * m + (n * n) / (a * a);
        L.push([mem ? Math.sqrt(q) : q, Math.abs(Math.sin(m * Math.PI * x) * Math.sin(n * Math.PI * y) * Math.sin(m * Math.PI * 0.21) * Math.sin(n * Math.PI * 0.33))]);
      }
      L.sort((u, v) => u[0] - v[0]);
      const f0 = L[0][0];
      raw = L.slice(0, MAXM).map(([f, g]) => [f / f0, g]);
    }
    return raw;
  }
  function finishType(p, raw){
    const st = stretchExp(p.stretch);                   // Metal's STRETCH: ratio^(1/2) .. ratio .. ratio^2, anchored
    const count = Math.max(1, Math.min(MAXM, p.modes));
    const ratio = new Float64Array(MAXM), gain = new Float64Array(MAXM), tmul = new Float64Array(MAXM);
    let e = 0;
    for (let k = 0; k < MAXM; k++){
      const r = Math.pow(raw[k][0], 1 + (st - 1) * ANCHOR(k));
      const w = k < Math.floor(count) ? 1 : k === Math.floor(count) ? count - Math.floor(count) : 0;
      ratio[k] = r;
      let gk = raw[k][1];
      const wa = p.wide ? (p.wideAmt == null ? 1 : p.wideAmt) : 0;
      if (wa > 0){                                     // deeper nodes, and edge strikes bright, centre strikes dark
        gk = Math.pow(gk, 1 + 0.6 * wa);
        if (k === 0) gk = Math.max(gk, 0.3 * wa * Math.pow(raw[0][1] || 1, 1));   // deeper notches never silence the fundamental
        const edge = Math.abs(2 * p.hit - 1);          // 1 at either end, 0 at the middle
        gk *= Math.pow(r, wa * (0.55 * edge - 0.35 * (1 - edge)));
      }
      if (p.scan >= 0){                                // Scan: a focus up through the modes, from the fundamental to the top one
        // stronger Shape: the spotlight stops at 24x the note, where a high Stretch has not pushed the overtones out of hearing
        const top0 = Math.pow(raw[Math.max(1, Math.min(Math.ceil(count), raw.length) - 1)][0], st), top = p.shapeWide ? Math.min(top0, 24) : top0, R = Math.pow(top, 0.93 * p.scan);
        const wd = Math.min(0.5, Math.max(0.09, 0.3 * Math.log2(Math.max(1.05, top))));   // crowded bodies get a narrower focus
        const sdp = p.scanDepth == null ? 1 : p.scanDepth;
        gk *= (1 - sdp) + sdp * (0.04 + Math.exp(-Math.pow(Math.log2(r / R) / wd, 2)) + (k === 0 ? 0.12 : 0));
      }
      gain[k] = gk * w;
      if (raw[k].length > 2) tmul[k] = raw[k][2];                    // air columns: Radius set level and decay above
      else if (p.material < 0){
        // wood, nylon, skin: as a wider Radius does, the strike darkens and the highs die faster
        const fc = 1 / (p.material * p.material), q = 1 + (r / fc) ** 2;
        gain[k] /= Math.sqrt(q); tmul[k] = 1 / q;
      } else {
        // glass, metal: the strike brightens and the highs outlast the fundamental (decay ∝ f at +100)
        gain[k] *= Math.pow(r, 0.9 * p.material); tmul[k] = Math.pow(r, p.material);
      }
      e += gain[k] * gain[k];
    }
    const norm = 1 / Math.sqrt(e + 1e-6);
    for (let k = 0; k < MAXM; k++) gain[k] *= norm;
    return { ratio, gain, tmul, used: Math.ceil(count) };
  }
  // Type as a knob, typePos 0..6 through TYPES. Two ways between neighbours:
  //  blend (default): both bodies ring and their outputs crossfade at equal power, so a ringing note
  //    and a new strike move smoothly from one body to the other. Each type keeps its own bank
  //    (even types bank 0, odd types bank 1), so a body that is fading in or out keeps ringing.
  //  glide: every mode slides from one body's frequency, level and ring time to the other's.
  // Returns two banks of MAXM slots: ratio, input gain, output weight w, ring-time factor.
  const NS = 2 * MAXM;
  // ---------------------------------------------------------------------------------------------------------
  // v2 (p.typeOrder 'v2'): one body that sweeps continuously, low to high, through four anchors. Every overtone
  // moves smoothly with the knob (in log frequency) and the ring and brightness rise with it, so there is no
  // blending of two banks and no stepping between bodies. Then:
  //   Spread (the Stretch knob): how far apart the overtones sit, x0.33 (crowded, gong-like) .. x1 .. x3 (wide)
  //   Warp (the Shape knob): how the gaps are shared out, the span kept: crowded high <-> even <-> crowded low
  //   In key (p.inKey): every overtone tuned to the nearest semitone (or chord tone) of the note, so nothing
  //   lands just off an interval (the sour spots) while the spacing stays as metallic as you set it.
  // Scan then works on the result as before.
  const V2 = {
    names:['gong', 'membrane', 'string', 'beam', 'marimba', 'tine'],
    // overtone ratios: a gong's dense cluster, round drum (Bessel), ideal string, free bar, tuned marimba bar, and
    // a tine clamped at one end (kalimba, music box). Every mode rises from each body to the next: low to high.
    ratio:[
      [1, 1.17, 1.33, 1.49, 1.64, 1.79, 1.93, 2.07, 2.20, 2.33, 2.46, 2.58],
      [1, 1.594, 2.136, 2.296, 2.653, 2.918, 3.156, 3.501, 3.600, 3.652, 4.060, 4.154],
      [1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12],
      [1, 2.756, 5.404, 8.933, 13.34, 18.64, 24.81, 31.87, 39.81, 48.60, 58.30, 68.90],
      [1, 3.990, 9.920, 18.00, 28.00, 40.00, 54.00, 70.00, 88.00, 108.0, 130.0, 154.0],
      [1, 6.267, 17.55, 34.39, 56.84, 84.91, 118.6, 157.9, 202.7, 253.1, 309.1, 370.6] ],
    // levels as struck (a plain strike, off-centre)
    gain:[
      [1, 0.85, 0.80, 0.75, 0.70, 0.65, 0.60, 0.55, 0.50, 0.46, 0.42, 0.38],
      [1, 0.80, 0.65, 0.60, 0.50, 0.45, 0.40, 0.35, 0.32, 0.30, 0.28, 0.26],
      [1, 0.60, 0.45, 0.36, 0.30, 0.26, 0.23, 0.20, 0.18, 0.16, 0.15, 0.14],
      [1, 0.75, 0.55, 0.42, 0.33, 0.27, 0.22, 0.18, 0.15, 0.13, 0.11, 0.10],
      [1, 0.55, 0.30, 0.18, 0.12, 0.09, 0.07, 0.06, 0.05, 0.04, 0.04, 0.03],
      [1, 0.60, 0.30, 0.14, 0.07, 0.04, 0.03, 0.02, 0.02, 0.01, 0.01, 0.01] ],
    // ring, as a share of the body's 12 s (fundamental, 1st overtone, the rest): the gong long and murky, the
    // drum short and dull, rising to the long, shining bars; the tine a long note with a brief ping on top
    ring:[ [0.60, 0.50, 0.45], [0.10, 0.07, 0.05], [0.45, 0.35, 0.25], [0.90, 0.60, 0.40], [0.75, 0.30, 0.15], [0.90, 0.20, 0.08] ]
  };
  // Spread and Warp on one knob (p.swMode; the Stretch knob drives it, Warp's own knob is set aside):
  //   bloom: a tight knot against the note (crowded, gaps growing upward) .. natural .. a bright cloud (wide, the
  //          top overtones bunched up high)
  //   pinch: a pinched cluster (narrow, bunched at its top: near-unisons that shimmer) .. natural .. flared (wide,
  //          the low overtones hugging the note and one flung far up)
  //   orbit: a loop round both: crowded low (00) > wide (25) > crowded high (50) > tight (75) > back (99)
  //   twist: Spread rises across the knob while Warp swings back and forth three times
  function spreadWarp(p){
    const u = p.stretch;
    switch (p.swMode){
      case 'bloom': return [u, 0.5 + 0.4 * (1 - 2 * u)];
      case 'pinch': return [u, 0.5 - 0.4 * (1 - 2 * u)];
      case 'orbit': return [0.5 + 0.45 * Math.sin(2 * Math.PI * u), 0.5 + 0.4 * Math.cos(2 * Math.PI * u)];
      case 'twist': return [u, 0.5 + 0.4 * Math.sin(6 * Math.PI * u)];
      default: return [p.stretch, p.shape];
    }
  }
  const KEY_SETS = { semi:[0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11], triad:[0, 4, 7], fifth:[0, 7] };
  function rawV2(p){
    const nb = V2.ratio.length, pos = Math.max(0, Math.min(nb - 1, p.typePos)), i = Math.min(nb - 2, Math.floor(pos)), f = pos - i;
    const [sv, wv] = spreadWarp(p);
    const sp = Math.pow(2, (sv - 0.5) * 2 * 1.585);               // Spread: x0.33 .. x1 .. x3
    const wp = (wv - 0.5) * 2 * 1.5;                                // Warp: -1.5 .. +1.5
    const N = Math.max(2, Math.min(12, Math.floor(p.modes)));
    const r = [], g = [], t = [];
    for (let k = 0; k < 12; k++){
      r.push(Math.exp((1 - f) * Math.log(V2.ratio[i][k]) + f * Math.log(V2.ratio[i + 1][k])));
      g.push((1 - f) * V2.gain[i][k] + f * V2.gain[i + 1][k]);
      const ring = j => V2.ring[j][Math.min(2, k)];
      t.push(Math.exp((1 - f) * Math.log(ring(i)) + f * Math.log(ring(i + 1))));
    }
    // Spread, then Warp: the gaps between neighbours re-weighted from the low end to the high end, the span kept
    for (let k = 1; k < 12; k++) r[k] = 1 + (r[k] - 1) * sp;
    if (Math.abs(wp) > 1e-4 && N > 2){
      const gap = [], top = r[N - 1];
      let sum = 0;
      for (let k = 1; k < 12; k++){ const u = Math.min(1, (k - 1) / (N - 2)); gap[k] = (r[k] - r[k - 1]) * Math.exp(wp * (2 * u - 1)); if (k < N) sum += gap[k]; }
      const sc = (top - 1) / sum;
      for (let k = 1; k < 12; k++) r[k] = r[k - 1] + gap[k] * sc;
    }
    // In key: each overtone onto the nearest allowed interval above the note, kept in order and never doubled
    const set = KEY_SETS[p.inKey];
    if (set){
      let last = 0;
      for (let k = 1; k < 12; k++){
        const c = 12 * Math.log2(r[k]);
        let best = null, bd = 1e9;
        for (let o = 0; o <= 96; o += 12) for (const s of set){ const v = o + s; if (v <= last) continue; const d = Math.abs(v - c); if (d < bd){ bd = d; best = v; } }
        last = best; r[k] = Math.pow(2, best / 12);
      }
    }
    const raw = [];
    for (let k = 0; k < MAXM; k++) raw.push(k < 12 ? [r[k], g[k], t[k]] : [r[11] * Math.pow(1.2, k - 11), 0, 0.1]);
    return raw;
  }

  // Tame sour overtones (p.snap, v2). An overtone sounds sour when it lands *near* a consonance above the note
  // (an octave, a fifth; firm adds the major third and the fourth) but not on it: it beats against what the ear
  // expects there. Far from any consonance it just sounds metallic, and that is kept. So each overtone's distance
  // from its nearest consonance passes through a dead zone: within it the overtone sits exactly on the
  // consonance; just beyond it a short ramp hands back to the overtone's own position, and further out it is
  // left exactly as it was. Continuous and in order: sweeping a knob, an overtone catches on a consonance, holds,
  // then catches up and moves on freely (no jumps).
  // The dead zone scales with how loud the overtone is: the ones you hear clearly are kept clean, faint ones stay
  // wild. The fundamental is the note, never moved.
  const SNAP = { gentle:{ dz:45, tg:[0, 702] }, firm:{ dz:85, tg:[0, 386, 498, 702] } };
  function snapCents(c, dz, tg){
    let lo = -1e9, hi = 1e9;                                 // the consonances either side of c
    for (let o = 0; o <= 9600; o += 1200) for (const t of tg){ const v = o + t; if (v <= c && v > lo) lo = v; if (v > c && v < hi) hi = v; }
    const t = (c - lo) <= (hi - c) ? lo : hi, d = c - t, x = Math.abs(d), h = (hi - lo) / 2;
    const z = Math.min(dz, h * 0.45), b = Math.min(0.8 * z, h - z);  // dead zone, then a ramp back to untouched
    if (x <= z) return t;
    if (x >= z + b) return c;                                // far from any consonance: left exactly where it is
    return t + Math.sign(d) * (x - z) * (z + b) / b;
  }
  function snapV2(set, mode){
    const S = SNAP[mode]; if (!S) return;
    const n = set.used; let gmax = 1e-9;
    for (let k = 1; k < n; k++) gmax = Math.max(gmax, Math.abs(set.gain[k]));
    let last = 0;
    for (let k = 1; k < n; k++){
      const loud = Math.sqrt(Math.abs(set.gain[k]) / gmax);
      let c = snapCents(1200 * Math.log2(set.ratio[k]), S.dz * (0.35 + 0.65 * loud), S.tg);
      if (c <= last + 5) c = last + 5;                         // two overtones never land on one spot
      last = c; set.ratio[k] = Math.pow(2, c / 1200);
    }
  }

  // Tune (v2): the Tune knob walks through a row of "stops", each a way of tuning the overtones, and the Tune
  // journey (p.tuneMode) picks the row. 00 is always free (as built). At each stop every overtone sits exactly on
  // that stop's notes; the knob holds there for a stretch (a detent) and then moves continuously to the next, each
  // overtone sliding part-way between its two positions. The fundamental is the note and never moves.
  // A stop is one of:
  //   free                  as built
  //   tame                  only the sour near-misses caught onto the octave or fifth they almost hit
  //   cents [...]           the nearest of these notes (cents above the note, repeating every octave)
  //   harm / odd            the nearest whole-number overtone of the note (all, or odd ones only)
  const EDO5 = [0, 240, 480, 720, 960];
  const TUNE_JOURNEYS = {
    // clean: each stop catches overtones that come within reach of an octave or a fifth of the note, and leaves the
    // rest exactly where they are (see catchStop). Reaches in cents of dead zone {o: octaves, f: fifths}.
    clean:     [ ['free', 'free'], [{ o:50, f:50 }, 'sour caught'], [{ o:50, f:250 }, 'fifths'],
                 [{ o:250, f:250 }, 'fifths & octaves'], [{ o:600, f:40, r:0.15 }, 'octaves'] ],
    // the earlier row, kept to compare
    chords:    [ ['free', 'free'], ['tame', 'sour caught'], [[0, 100, 200, 300, 400, 500, 600, 700, 800, 900, 1000, 1100], 'semitones'],
                 [[0, 400, 700], 'chord tones'], [[0, 700], 'fifths & octaves'] ],
    // materials: metal (as built), the gamelan's five even steps, a church bell's minor-third chord, a toy's
    // whole tones, a wood tube's odd overtones (hollow, clarinet-like), glass's whole harmonic series
    materials: [ ['free', 'metal'], [EDO5, 'gamelan'], [[0, 300, 700], 'bell'], [[0, 200, 400, 600, 800, 1000], 'plastic toy'],
                 ['odd', 'wood'], ['harm', 'glass'] ],
    scales:    [ ['free', 'free'], [[0, 200, 400, 600, 800, 1000], 'whole tone'], [[0, 200, 400, 700, 900], 'pentatonic'],
                 [[0, 300, 700], 'minor'], [[0, 400, 700], 'major'], [[0, 700], 'fifths'] ],
    // detents: tuned and free zones in turn, so the knob clicks between clean and wild
    detents:   [ ['free', 'free'], [[0, 400, 700], 'chord'], ['free', 'free'], [[0, 100, 200, 300, 400, 500, 600, 700, 800, 900, 1000, 1100], 'semitones'],
                 ['free', 'free'], [[0, 700], 'pure'] ] };
  function tuneStage(c, st){
    if (st === 'free') return c;
    if (st === 'tame') return snapCents(c, 50, [0, 702]);
    if (st === 'harm' || st === 'odd'){
      const r = Math.pow(2, c / 1200); let n = Math.max(1, Math.round(r));
      if (st === 'odd'){ n = Math.round((r - 1) / 2) * 2 + 1; if (n < 1) n = 1; }
      return 1200 * Math.log2(n);
    }
    let best = 0, bd = 1e9;
    for (let o = 0; o <= 9600; o += 1200) for (const t of st){ const d = Math.abs(o + t - c); if (d < bd){ bd = d; best = o + t; } }
    return best;
  }
  // Motion (v2: p.tuneMode 'motion', in the Tune knob's place, p.mo; the kind is p.motionMode). The overtones
  // move once struck, in clean, regular ways (no noise), the ring's length untouched. Five kinds:
  //   wobble  each overtone drifts in pitch at its own slow rate, a chorus inside the body; to a seasick wobble
  //   boing   the whole pitch springs back and forth after the strike and settles, a wobble board or saw blade
  //   whoop   the pitch bends onto the note: starts sharp and sags (a drumhead) .. none at 50 .. starts flat and
  //           rises (a gong's whoop)
  //   spin    the whole sound pulses, its overtones slightly out of step, a vibraphone's motor: slow to a flutter
  //   ripple  a wave of loudness runs up through the overtones, over and over, as a rubbed bowl's does
  // Pitch kinds re-aim each mode's pole every chunk; loudness kinds set each mode's output gain every chunk.
  const isMotion = p => p.typeOrder === 'v2' && p.tuneMode === 'motion' && (p.mo > 0.005 || p.motionMode === 'whoop');
  function motionPitch(kind, u, k, t, vel){                   // a pitch factor for mode k, t seconds after the strike
    switch (kind){
      case 'wobble': {
        const cents = (2 + 38 * u * u) * (k === 0 ? 0.3 : 1), rate = (0.4 + 2.2 * u) * (1 + 0.31 * k);
        return Math.pow(2, cents / 1200 * Math.sin(2 * Math.PI * rate * t + 1.9 * k));
      }
      case 'boing': {
        const st = (0.3 + 3.5 * u) * (0.4 + 0.6 * vel), rate = 3 + 9 * u, tau = 0.25 + 0.5 * u;
        return Math.pow(2, st / 12 * Math.exp(-t / tau) * Math.sin(2 * Math.PI * rate * t));
      }
      case 'whoop': {
        // not a smooth bend: the pitch steps through fifths and octaves of the note, each held a moment then
        // reached by a quick (30 ms) glide, landing on the note. Below 50 it starts sharp and steps down; above,
        // it starts flat and steps up. Further from 50: more steps (fifth; octave, fifth; octave+fifth, octave,
        // fifth; two octaves ...), each step a little quicker.
        const L = whoopLadder(u); if (!L) return 1;
        const { S, D, G, dir } = L, seg = t / D, i = Math.floor(seg);
        if (i >= S.length - 1) return 1;
        const local = (seg - i) * D, g0 = Math.min(1, Math.max(0, (local - (D - G)) / G)), g = g0 * g0 * (3 - 2 * g0);
        return Math.pow(2, dir * (S[i] + (S[i + 1] - S[i]) * g) / 12);
      }
    }
    return 1;
  }
  // Scan + Ripple on Knob 4 (p.k4dyn, the knob p.k4u; no envelope). Scan's spotlight, but free to move while
  // the note rings. The spotlight is the same shape Scan has always had (a bump in log frequency around the
  // focus, the fundamental kept a little); moving it re-weights the modes' output gains each chunk, with the
  // total level held.
  //   sweep: 00..50 plain Scan, the focus held (fundamental .. top); 51..99 the spotlight starts swinging down
  //          from the top and back, wider and faster toward 99 (0.6 .. 7 Hz), until it sweeps the whole body
  //   chase: 00..50 plain Scan; 51..99 the spotlight climbs through the overtones and wraps round to the bottom,
  //          over and over, faster and sharper toward 99 (0.5 .. 8 rounds a second): an arpeggio that only goes up
  //   stack: the focus held where the knob puts it, with a Ripple riding on top of it, both growing together:
  //          at 00 a still fundamental, at 99 the spotlight at the top with the overtones flashing round it
  function spotFocus(kind, u, t){                              // the focus (0 fundamental .. 1 top) at time t, and its width factor
    if (kind === 'stack') return [u, 1];
    if (u <= 0.5) return [u / 0.5, 1];
    const a = (u - 0.5) / 0.5;
    if (kind === 'sweep'){ const rate = 0.6 + 6.4 * a * a; return [1 - a * (0.5 - 0.5 * Math.cos(2 * Math.PI * rate * t)), 1 - 0.3 * a]; }
    if (kind === 'chase'){ const rate = 0.5 + 7.5 * a * a, ph = (rate * t) % 1; return [a * ph + (1 - a) * 1, 1 - 0.45 * a]; }
    return [u, 1];
  }
  // the ceiling: modes above it ring unheard. true (old saves) = 11 kHz; 14700 keeps the lean loop's x within 2x of y
  // (theta <= 2pi/3 at 44.1 kHz); 'off' / false = 0.47 sr, fine in the mockup but past the lean loop's headroom on the device
  function ceilHz(c, sr){ return c === true ? 11025 : typeof c === 'number' ? Math.min(c, 0.47 * sr) : (+c > 0 ? Math.min(+c, 0.47 * sr) : 0.47 * sr); }
  // Over the top (p.over): what happens to an overtone the key and the body (Bloom, Spread, a bright Type) put
  // above the ceiling. Fills fq (Hz) and fg (an extra gain) for each mode of a set, for the note f0.
  //   mute     as before: it rings unheard (faded out over the last 10% below the ceiling)
  //   fold     it drops by octaves until it is under the ceiling (B = 0.9 x ceiling), keeping its pitch class, so
  //            fifths stay fifths. Its level dips to nothing just at each fold (over 0.08 octave either side), so
  //            nothing jumps as Bloom or Type move a ringing note across one
  //   fold2    the same, one octave further down: with a 20 kHz ceiling they land at 4.5..9 kHz, clearly heard
  //   squeeze  above a knee an octave under the ceiling, the overtones' spacing is compressed (smoothly, in log
  //            frequency) so they bunch up under the ceiling instead of passing it: all heard, closer together
  //   fit      the whole body is narrowed for high keys: every ratio raised to a power (<= 1) so the top overtone
  //            just fits under the ceiling. The shape's proportions are kept; Tune's exact intervals are not
  // fold and squeeze can land an overtone a hair from another: within 40 cents it is drawn onto it (no beating).
  function overTop(s, f0, ceil, sr, mode, fq, fg){
    const B = 0.9 * ceil, K = ceil / 2, L = Math.log2(0.88 * ceil / K);
    let lam = 1;
    if (mode === 'fit'){
      let rmax = 1; for (let k = 0; k < NS; k++) if (k % MAXM < s.used[(k / MAXM) | 0]) rmax = Math.max(rmax, s.ratio[k]);
      if (rmax > 1.0001 && f0 * rmax > B) lam = Math.max(0.05, Math.min(1, Math.log2(Math.max(1.0001, B / f0)) / Math.log2(rmax)));
    }
    const moved = [];
    for (let k = 0; k < NS; k++){
      fg[k] = 1;
      if (k % MAXM >= s.used[(k / MAXM) | 0]){ fq[k] = 0; continue; }
      let f = f0 * s.ratio[k];
      if (mode === 'fold' || mode === 'fold2'){
        const y = Math.log2(f / B);
        if (y > -0.08){
          const d = y < 0 ? -y : Math.min(y - Math.floor(y), Math.ceil(y) - y);
          fg[k] = Math.min(1, d / 0.08);
          if (y > 0){ f = f / Math.pow(2, Math.ceil(y) + (mode === 'fold2' ? 1 : 0)); if (k % MAXM) moved.push(k); }
        }
      } else if (mode === 'squeeze'){
        if (f > K){ const x = Math.log2(f / K); f = K * Math.pow(2, L * (1 - Math.exp(-x / L))); if (k % MAXM) moved.push(k); }
      } else if (mode === 'fit' && lam < 1){
        f = f0 * Math.pow(s.ratio[k], lam);
      }
      fq[k] = Math.min(f, 0.49 * sr);
    }
    for (const k of moved){                                     // a moved overtone a hair from another: drawn onto it
      let best = 0, bd = 1e9;
      for (let j = 0; j < NS; j++){ if (j === k || !fq[j]) continue; const d = 1200 * Math.log2(fq[k] / fq[j]); if (Math.abs(d) < Math.abs(bd)){ bd = d; best = j; } }
      const a = Math.abs(bd);
      if (a < 40) fq[k] = fq[best] * Math.pow(2, Math.sign(bd) * Math.max(0, a * (a - 20) / 20) / 1200);
    }
  }
  function spotGain(r, R, wd, k){ return 0.04 + Math.exp(-Math.pow(Math.log2(r / R) / wd, 2)) + (k === 0 ? 0.12 : 0); }
  const WHOOP_STOPS = [24, 19, 12, 7, 0];
  function whoopLadder(u){
    const a = Math.abs(u - 0.5) * 2; if (a < 0.04) return null;
    const steps = 1 + Math.min(3, Math.floor((a - 0.04) / 0.96 * 4));       // 1..4 steps down the ladder
    return { S:WHOOP_STOPS.slice(4 - steps), D:0.11 - 0.05 * a, G:0.03, dir:u < 0.5 ? 1 : -1 };
  }
  let spinExp = false, ripExp = false;                         // set from p.spinCurve / p.ripCurve each chunk (motion())
  function motionLevel(kind, u, k, t, n){                      // a loudness factor for mode k
    switch (kind){
      case 'spin': {
        if (spinExp){
          // exponential (p.spinCurve 'exp'): front-loaded so the first few steps are already clearly heard: depth
          // 26 dB x u^0.45 from crest to trough (6 dB by 05, 13 dB by 20, 17 dB by 40, 26 dB at 99), the rate even
          // in octaves from 2 to 16 Hz, and the overtones out of step from the start (so it moves inside the
          // sound, not only in loudness), more so as it rises
          const d = 1 - Math.pow(10, -26 * Math.pow(u, 0.45) / 20), rate = 2 * Math.pow(8, u), ph = 1 + 1.6 * u;
          return (1 - d * (0.5 + 0.5 * Math.sin(2 * Math.PI * rate * t - ph * k))) / (1 - 0.5 * d);
        }
        // up to 75 as before; the top quarter goes much further: deeper (to 98%), faster (to ~16 Hz, a flutter
        // into a buzz) and the overtones further out of step, so the sound seems to whirl
        const top = Math.max(0, (u - 0.75) / 0.25);
        const d = Math.min(0.98, 0.3 + 0.6 * u + 0.25 * top), rate = 1.5 + 8 * u * u + 6.5 * top * top, ph = 0.6 + 1.6 * top;
        return (1 - d * (0.5 + 0.5 * Math.sin(2 * Math.PI * rate * t - ph * k))) / (1 - 0.5 * d);   // average level kept
      }
      case 'ripple': {
        // the overtones light up one after another, round and round, an arpeggio inside the note. Turning up:
        // faster (0.8 .. 7 per second), deeper, and each flash sharper, until only one overtone sounds at a time.
        // The fundamental takes part at half depth so the note never vanishes.
        // exponential (p.ripCurve 'exp'): front-loaded like Spin's, so it is busy from the first steps: the rate
        // even in octaves from 1.5 to 7 rounds a second, the depth 30 dB x u^0.45 (8 dB by 05, 15 by 20, 26 by 75; 45 at 99),
        // and the flashes sharpen early (sharpness 1 + 5 u^0.7)
        const rate = ripExp ? rippleRate(u) : 0.8 + 6.2 * u * u, sh = ripExp ? 1 + 5 * Math.pow(u, 0.7) : 1 + 5 * u * u;
        const d = (ripExp ? Math.max(1 - Math.pow(10, -30 * Math.pow(u, 0.45) / 20), 0.45 + 0.55 * u) : 0.45 + 0.55 * u) * (k === 0 ? 0.5 : 1);   // exp keeps the old top: 99 still empties each overtone between flashes
        const w = Math.pow(0.5 + 0.5 * Math.cos(2 * Math.PI * (rate * t - k / Math.max(2, n))), sh);
        const mean = rippleMean(sh);
        return ((1 - d) + d * w) / ((1 - d) + d * mean);
      }
    }
    return 1;
  }
  const PITCH_MOTION = { wobble:1, boing:1, whoop:1 };
  function rippleRate(u){ return ripExp ? 1.5 * Math.pow(7 / 1.5, u) : 0.8 + 6.2 * u * u; }
  // the average of ((1 + cos)/2)^s over a cycle, so Ripple keeps the level whatever its sharpness
  function rippleMean(s){ let m = 0; for (let i = 0; i < 64; i++) m += Math.pow(0.5 + 0.5 * Math.cos(2 * Math.PI * i / 64), s); return m / 64; }
  // where the knob is in the row: stop i, a = 0..1 toward stop i+1, with a detent at each stop
  function tunePlace(u, mode){
    const J = TUNE_JOURNEYS[mode] || TUNE_JOURNEYS.clean, n = J.length - 1;
    const x = Math.min(n, Math.max(0, u) * n * 1.0001), i = Math.min(n - 1, Math.floor(x));
    const a0 = Math.min(1, Math.max(0, (x - i - 0.18) / 0.64)), a = a0 * a0 * (3 - 2 * a0);
    return { J, i, a };
  }
  // A clean stop (catch reaches {o, f}). The targets are every octave and every pure fifth (3:2, 701.955 cents)
  // above the note, never the note itself. A target reaches out its dead zone (inside it an overtone sits exactly on
  // the target) plus 30% more (r; 15% on the octaves stop) as a short ramp back to untouched; two neighbouring targets share the gap between them
  // in proportion, so their zones never overlap. Beyond every reach an overtone is left exactly as built.
  // Overtones claim from the lowest up: a target already taken (by strength s) reaches only 40 cents for the next
  // one, blended by s, so a second overtone joins it only if it nearly sat there anyway (no near-unison beating),
  // and nothing jumps as Type or Spread move the body. Two overtones that still end up within 40 cents are drawn
  // smoothly onto one note.
  const FIFTH = 701.955, CATCH_T = [{ c:0, k:'n' }];
  for (let o = 0; o <= 9600; o += 1200){ CATCH_T.push({ c:o + FIFTH, k:'f' }); if (o) CATCH_T.push({ c:o, k:'o' }); }
  CATCH_T.sort((x, y) => x.c - y.c);
  function catchStop(cs, Z){
    const n = cs.length, res = cs.slice(), occ = new Map(), T = CATCH_T;
    for (let k = 1; k < n; k++){
      const c = cs[k]; let i = 0; while (i < T.length - 1 && T[i + 1].c <= c) i++;
      const lo = T[i], hi = T[Math.min(T.length - 1, i + 1)], gap = Math.max(1, hi.c - lo.c);
      const rb = 1 + (Z.r === undefined ? 0.3 : Z.r);
      const R = t => { if (t.k === 'n') return 0; const z = Z[t.k], so = occ.get(t.c) || 0; return rb * (z * (1 - so) + Math.min(z, 40) * so); };
      const Rl = R(lo), Rh = R(hi), tot = Rl + Rh || 1, rl = Math.min(Rl, 0.96 * gap * Rl / tot), rh = Math.min(Rh, 0.96 * gap * Rh / tot);
      let st = 0, tg = null, best = c;
      for (const [t, r, d] of [[lo, rl, c - lo.c], [hi, rh, hi.c - c]]){
        if (r <= 0 || d >= r) continue;
        const z = r / rb, b = r - z, sv = d <= z ? 1 : 1 - (d - z) / b;
        if (sv > st){ st = sv; tg = t; best = c + (t.c - c) * sv; }
      }
      if (tg) occ.set(tg.c, Math.max(occ.get(tg.c) || 0, st));
      res[k] = best;
    }
    for (let k = 2; k < n; k++){ if (res[k] < res[k - 1]) res[k] = res[k - 1]; const g = res[k] - res[k - 1]; if (g < 40) res[k] = res[k - 1] + Math.max(0, g * (g - 20) / 20); }
    return res;
  }
  function stopCents(cs, st){ return (st && typeof st === 'object' && !Array.isArray(st)) ? catchStop(cs, st) : cs.map((c, k) => k ? tuneStage(c, st) : 0); }
  function tuneV2(set, u, mode){
    if (!(u > 0.005) || mode === 'material') return;
    const { J, i, a } = tunePlace(u, mode);
    const cs = []; for (let k = 0; k < set.used; k++) cs.push(1200 * Math.log2(set.ratio[k]));
    const A = stopCents(cs, J[i][0]), B = stopCents(cs, J[i + 1][0]);
    let last = 0;
    for (let k = 1; k < set.used; k++){
      let c = (1 - a) * A[k] + a * B[k];
      if (c < last) c = last;                                    // in order; two may share a note exactly
      if (c - last < 3) c = last;                                // never a hair apart (that would beat)
      last = c; set.ratio[k] = Math.pow(2, c / 1200);
    }
  }

  function buildModes(p){
    if (p.typeOrder === 'v2'){
      const set = finishType(Object.assign({}, p, { stretch:0.5, wide:false, material:0 }), rawV2(p));
      snapV2(set, p.snap);
      if (p.tuneMode !== 'motion') tuneV2(set, p.tune, p.tuneMode);
      const ratio = new Float64Array(NS).fill(1), gain = new Float64Array(NS), w = new Float64Array(NS), tmul = new Float64Array(NS).fill(1);
      for (let k = 0; k < MAXM; k++){ ratio[k] = set.ratio[k]; tmul[k] = set.tmul[k]; gain[k] = set.gain[k]; w[k] = 1; }
      return { ratio, gain, w, tmul, used:[set.used, 0], banks:['v2', null] };
    }
    const TYPES = orderOf(p);
    const pos = Math.max(0, Math.min(TYPES.length - 1, p.typePos));
    const i = Math.min(TYPES.length - 2, Math.floor(pos)), f = pos - i;
    const ratio = new Float64Array(NS).fill(1), gain = new Float64Array(NS), w = new Float64Array(NS), tmul = new Float64Array(NS).fill(1);
    const used = [0, 0], banks = [null, null];
    const put = (bank, set, weight) => {
      const o = bank * MAXM;
      for (let k = 0; k < MAXM; k++){ ratio[o + k] = set.ratio[k]; tmul[o + k] = set.tmul[k]; gain[o + k] = set.gain[k]; w[o + k] = weight; }
      used[bank] = set.used;
    };
    if (p.morph === 'glide'){
      let set;
      if (p.typeSmooth) p = Object.assign({}, p, { modes: Math.max(1, Math.floor(p.modes / 2)) });
      if (f < 1e-4) set = buildType(p, TYPES[i]);
      else if (f > 1 - 1e-4) set = buildType(p, TYPES[i + 1]);
      else {
        const A = buildType(p, TYPES[i]), B = buildType(p, TYPES[i + 1]);
        set = { ratio:new Float64Array(MAXM), gain:new Float64Array(MAXM), tmul:new Float64Array(MAXM), used:Math.max(A.used, B.used) };
        let e = 0;
        for (let k = 0; k < MAXM; k++){
          set.ratio[k] = Math.exp((1 - f) * Math.log(A.ratio[k]) + f * Math.log(B.ratio[k]));
          set.tmul[k] = Math.exp((1 - f) * Math.log(A.tmul[k]) + f * Math.log(B.tmul[k]));
          set.gain[k] = (1 - f) * A.gain[k] + f * B.gain[k]; e += set.gain[k] ** 2;
        }
        const norm = 1 / Math.sqrt(e + 1e-9); for (let k = 0; k < MAXM; k++) set.gain[k] *= norm;
      }
      put(0, set, 1); banks[0] = 'glide';
    } else {
      // the mode budget is shared: as one body fades out it gives its top modes to the one fading in,
      // so a voice costs the same anywhere on the knob
      // Smooth Type (p.typeSmooth): every body always gets half the budget, so moving between two types never
      // takes modes away from either (no thinning mid-way); otherwise a body sitting alone gets the whole budget.
      const wa = Math.cos(f * Math.PI / 2), wb = Math.sin(f * Math.PI / 2);
      const M = Math.max(2, p.modes), half = Math.max(1, Math.floor(M / 2));
      const nb = p.typeSmooth ? half : f > 1 - 1e-4 ? M : Math.max(1, M * f);
      const na = p.typeSmooth ? half : f < 1e-4 ? M : Math.max(1, M - nb);
      if (wa > 1e-3){ put(i % 2, buildType(Object.assign({}, p, { modes: na }), TYPES[i]), wa); banks[i % 2] = TYPES[i]; }
      if (wb > 1e-3){ put((i + 1) % 2, buildType(Object.assign({}, p, { modes: nb }), TYPES[i + 1]), wb); banks[(i + 1) % 2] = TYPES[i + 1]; }
    }
    return { ratio, gain, w, tmul, used, banks };
  }

  const t60 = d => 12 * Math.pow(0.05 / 12, d);       // body ring: 12 s at Damping 00 .. 50 ms at 99          // fixed 4 s ring; Damping shortens it to 50 ms (wider, knockier modes)
  const envT = { atk: a => 0.0005 * Math.pow(4000, a), dec: d => 0.02 * Math.pow(500, d), rel: r => 0.02 * Math.pow(500, r) };

  // knobs that move mode frequencies glide to their target (≈40 ms) so a ringing note bends smoothly
  // Material from 50 down to 00 also shortens a solid body's whole ring, 4 s down to about 0.25 s at Damping 0
  // (the OP-XY's own envelope can't be driven by a machine, so the body itself rings shorter). Pipe, Tube: no change.
  const GLIDE = ['typePos'];
  // Stretch and Shape on a ringing note, two ways (p.xfade):
  //  next strike (default): a note keeps the values it was struck with; up to 12 modes.
  //  crossfade: when they move, the note crossfades (equal power, XF_TIME) to the new body, brought in as if it had
  //    been struck with the note; LFOs and sweeps then work inside a note. Two bodies can sound, so 6 modes each.
  // A voice has two slots (old body, new body), each a full mode set of two banks (two types while Type is
  // between them): four banks of MAXM.
  const NSV = 4 * MAXM, XF_TIME = 0.15, FIN = 8;   // FIN: chunks (~11 ms) a body brought into a ringing note fades in over
  class Engine {
    constructor(sr){
      this.sr = sr; this.p = Object.assign({}, DEFAULTS);
      this.cur = {}; for (const k of GLIDE) this.cur[k] = this.p[k];
      this.set = buildModes(this.p);
      this.age = 0; this.seed = 1234567; this.peak = 0; this.sid = 0;
      this.glideC = 1 - Math.exp(-64 / (0.04 * sr));
      this.xb = new Float64Array(64); this.vb = new Float64Array(64);
      this.v = [];
      const F = () => new Float64Array(NSV);
      for (let i = 0; i < NV; i++) this.v.push({ on:false, note:60, vel:0,
        zr:F(), zi:F(), pr:F(), pi:F(), tr:F(), ti:F(), b:F(), og:F(), tog:F(), ftg:F(), rr:F(), mth:F(), ogu:F(), g:F(), f:F(), n:0, fin:[0, 0, 0, 0],
        env:0, stage:0, gate:false, age:0, pN:0, pI:0, pA:0, nA:0, nD:0, nLp:0, nC:0,
        fade:0, pending:null, damped:false, bt:[null, null, null, null], t:0, inject:0, snap:0, tc:0.001, amp:0,
        sl:[{ K:0.5, S:0.5, T:0.5, id:0, set:null }, { K:0.5, S:0.5, T:0.5, id:0, set:null }], act:0, xing:false, xf:0 });
    }
    // Shape envelope (p.shapeEnv): knob 00..50 is Shape's whole range, held; 51..99 sweeps each note from the top
    // of the range (as at 50) back down to the bottom (as at 00), over ~2 s just above 50 shrinking to ~15 ms at 99.
    // sweepEnd 'natural': it settles on the body's natural shape (0.5) instead of the bottom of the range.
    // sweepCurve: 'exp' fast then slow, 'lin' straight, 'slow' slow then fast; all three take the same time.
    shapeAt(K, t){
      if (!this.p.shapeEnv) return K;
      const u = Math.min(99, K * 100);
      if (u <= 50) return u / 50;
      const tau = 2 * Math.pow(0.0075, (u - 50) / 49), x = Math.min(1, t / (4.6 * tau));
      const e = this.p.sweepCurve === 'lin' ? 1 - x : this.p.sweepCurve === 'slow' ? 1 - Math.pow(x, 2.5) : Math.exp(-t / tau);
      const end = this.p.sweepEnd === 'natural' ? 0.5 : 0;
      return end + (1 - end) * e;
    }
    // Scan envelope (p.scanEnv, Knob 4's Scan design): 00..50 the focus held, fundamental .. top overtones;
    // 51..99 each note starts on the top overtones and the focus sweeps down to the fundamental, timed and
    // curved as Shape's sweep.
    scanAt(Q, t){
      if (!this.p.scanEnv || Q == null) return this.p.scan;
      const u = Math.min(99, Q * 100);
      if (u <= 50) return u / 50;
      const tau = 2 * Math.pow(0.0075, (u - 50) / 49), x = Math.min(1, t / (4.6 * tau));
      const c = this.p.scanCurve || this.p.sweepCurve, end = this.p.scanEnd === 'low' ? 0.25 : 0;
      return end + (1 - end) * (c === 'lin' ? 1 - x : c === 'slow' ? 1 - Math.pow(x, 2.5) : Math.exp(-t / tau));
    }
    envTau(K){ const u = Math.min(99, K * 100); return u > 50 ? 2 * Math.pow(0.0075, (u - 50) / 49) : Infinity; }
    modesEff(){ return this.p.xfade ? Math.min(this.p.modes, 6) : this.p.modes; }
    rebuild(){
      this.set = buildModes(Object.assign({}, this.p, this.cur));
      const memo = new Map();
      for (const v of this.v) if (v.on){
        for (const sd of v.sl) if (sd.set) sd.set = this.setFor(sd, memo);
        this.tune(v);
      }
    }
    // a slot's mode set: the knobs as they are now, but its own Stretch and Shape
    setFor(sd, memo){
      const sc = this.p.scanEnv && sd.Sc != null ? sd.Sc : this.p.scan, v2 = this.p.typeOrder === 'v2';
      const key = sd.S + '|' + sd.T + '|' + sc + '|' + (sd.H || 0) + (v2 ? '|' + sd.Y : '');
      if (memo && memo.has(key)) return memo.get(key);
      const set = buildModes(Object.assign({}, this.p, this.cur, Object.assign({ shape:sd.S, stretch:sd.T, scan:sc, hitJ:sd.H || 0, modes:this.modesEff() }, v2 ? { typePos:sd.Y } : {})));
      if (memo) memo.set(key, set);
      return set;
    }
    setParams(p){
      this.p = Object.assign({}, this.p, p);
      // a type change with no note sounding moves at once
      const quiet = !this.v.some(v => v.on);
      // (a ringing note always glides, however far: jumping would cut bodies off mid-ring, a click)
      for (const k of GLIDE) if (quiet) this.cur[k] = this.p[k];
      this.rebuild();
    }
    glide(n){
      let moved = false;
      for (const k of GLIDE){
        const d = this.p[k] - this.cur[k];
        if (d === 0) continue;
        const old = this.cur[k];
        let nv = Math.abs(d) < 1e-4 ? this.p[k] : old + d * this.glideC;
        // Type: stop on each body for one chunk on the way past it. The body leaving fades to silence there (over
        // the chunk) before its bank is handed to the next body; jumping past would cut it off mid-ring: a click.
        if (k === 'typePos' && Math.floor(nv) !== Math.floor(old) && !Number.isInteger(old)){ nv = d > 0 ? Math.floor(nv) : Math.floor(old); this.hold = true; }
        this.cur[k] = nv; moved = true;
      }
      // while gliding, rebuild every 4th chunk (5.8 ms); the poles ramp per sample in between. Always on arrival
      // and on a body passed.
      const arrived = GLIDE.every(k => this.cur[k] === this.p[k]);
      if (moved && (arrived || this.hold || (this.gk = (this.gk || 0) + 1) % 4 === 0)){ this.hold = false; this.rebuild(); }
      // crossfade mode: start a crossfade where Stretch or Shape moved; advance the ones running
      for (const v of this.v){
        if (!v.on || v.fade) continue;
        if (v.xing){
          v.xf += n / ((v.xfT || XF_TIME) * this.sr);
          if (v.xf >= 1){ v.sl[v.act].set = null; v.act = 1 - v.act; v.xing = false; v.xf = 0; }
          this.tune(v);
        } else if (this.p.liveGlide){
          // glide (8 modes): knob moves reach ringing notes directly and the overtones slide, as on a plain modal
          // synth: no crossfade, so every mode can sound at once. Checked every 4th chunk; poles ramp in between.
          const a = v.sl[v.act];
          if ((this.lgk = (this.lgk || 0) + 1) % 4 === 0 && (Math.abs(this.p.shape - a.K) > 0.002 || Math.abs(this.p.stretch - a.T) > 0.002
              || (this.p.typeOrder === 'v2' && Math.abs(this.p.typePos - a.Y) > 0.002) || (this.p.scanEnv && Math.abs(this.p.scanK - a.Q) > 0.002))){
            a.K = this.p.shape; a.S = this.shapeAt(a.K, v.t / this.sr); a.T = this.p.stretch; a.Y = this.p.typePos;
            a.Q = this.p.scanK; a.Sc = this.scanAt(a.Q, v.t / this.sr); a.set = this.setFor(a); this.tune(v);
          }
        } else if (this.p.xfade){
          const a = v.sl[v.act];
          if (Math.abs(this.p.shape - a.K) > 0.004 || Math.abs(this.p.stretch - a.T) > 0.004 || (this.p.scanEnv && Math.abs(this.p.scanK - a.Q) > 0.004) || (this.p.typeOrder === 'v2' && Math.abs(this.p.typePos - a.Y) > 0.004)){
            const o = v.sl[1 - v.act];
            o.K = this.p.shape; o.S = this.shapeAt(o.K, v.t / this.sr); o.T = this.p.stretch; o.Q = this.p.scanK; o.Sc = this.scanAt(o.Q, v.t / this.sr); o.H = a.H; o.Y = this.p.typePos; o.id = ++this.sid; o.set = this.setFor(o);
            v.xing = true; v.xf = 0.002; v.xfT = XF_TIME; this.tune(v);
            // bring the new body in at the energy the old one has now, so the crossfade holds the level
            const en = slot => { let e = 0; for (let k = slot * NS; k < (slot + 1) * NS; k++) e += (v.zr[k] ** 2 + v.zi[k] ** 2) * v.ogu[k] ** 2; return e; };
            const eo = en(v.act), ei = en(1 - v.act);
            if (ei > 1e-20){ const g = Math.sqrt(eo / ei); for (let k = (1 - v.act) * NS; k < (2 - v.act) * NS; k++){ v.zr[k] *= g; v.zi[k] *= g; } }
          }
        }
        // the Shape envelope. Crossfade mode: whenever the shape has moved on by 0.03, crossfade to a body at the
        // new shape (no overtone slides in pitch), the crossfade quicker for faster sweeps (20 .. 150 ms).
        const envOn = this.p.shapeEnv || this.p.scanEnv;
        if (envOn && this.p.xfade){
          const a = v.sl[v.act];
          const tau = Math.min(this.p.shapeEnv ? this.envTau(a.K) : Infinity, this.p.scanEnv ? this.envTau(a.Q) : Infinity);
          if (!v.xing && tau < Infinity){
            const t = v.t / this.sr, S = this.shapeAt(a.K, t), Sc = this.scanAt(a.Q, t);
            if (Math.abs(S - a.S) > 0.03 || (this.p.scanEnv && Math.abs(Sc - a.Sc) > 0.03)){
              const o = v.sl[1 - v.act];
              o.K = a.K; o.S = S; o.T = a.T; o.Q = a.Q; o.Sc = Sc; o.H = a.H; o.Y = a.Y; o.id = ++this.sid; o.set = this.setFor(o);
              v.xing = true; v.xf = 0.002; v.xfT = Math.min(XF_TIME, Math.max(0.02, tau * 0.25)); this.tune(v);
              const en = slot => { let e = 0; for (let k = slot * NS; k < (slot + 1) * NS; k++) e += (v.zr[k] ** 2 + v.zi[k] ** 2) * v.ogu[k] ** 2; return e; };
              const eo = en(v.act), ei = en(1 - v.act);
              if (ei > 1e-20){ const g = Math.sqrt(eo / ei); for (let k = (1 - v.act) * NS; k < (2 - v.act) * NS; k++){ v.zr[k] *= g; v.zi[k] *= g; } }
            }
          }
        }
        // next-strike mode has no room for a second body: the shape glides, every 4th chunk, poles ramping between
        else if (envOn && ((this.ek = (this.ek || 0) + 1) % 4 === 0)){
          let moved = false;
          for (const sd of v.sl) if (sd.set){
            const S = this.shapeAt(sd.K, v.t / this.sr), Sc = this.scanAt(sd.Q, v.t / this.sr);
            if (Math.abs(S - sd.S) > 0.002 || (this.p.scanEnv && Math.abs(Sc - sd.Sc) > 0.002)){ sd.S = S; sd.Sc = Sc; sd.set = this.setFor(sd); moved = true; }
          }
          if (moved) this.tune(v);
        }
      }
    }
    // each mode is a decaying phasor z <- p z + b x, heard as Im(z): its level does not jump when its
    // frequency moves (a direct-form two-pole's does). Modes above the ceiling keep ringing, unheard (og = 0).
    tune(v){
      const p = this.p, sr = this.sr;
      const f0 = 440 * Math.pow(2, (v.note - 69) / 12);
      const ceil = ceilHz(p.ceiling, sr);
      let T = t60(p.damping);
      if (v.damped) T = Math.min(T, envT.rel(p.rel) * 0.4);
      for (let slot = 0; slot < 2; slot++){
        const sd = v.sl[slot], s = sd.set, base = slot * NS;
        const w = !s ? 0 : !v.xing ? (slot === v.act ? 1 : 0)
          : slot === v.act ? Math.cos(v.xf * Math.PI / 2) : Math.sin(v.xf * Math.PI / 2);
        if (!s || w === 0){                             // an idle slot: silent and at rest
          for (let k = base; k < base + NS; k++){ v.b[k] = 0; v.tog[k] = 0; v.og[k] = 0; v.g[k] = 0; v.zr[k] = 0; v.zi[k] = 0; v.rr[k] = 0; }
          v.bt[slot * 2] = v.bt[slot * 2 + 1] = null;
          continue;
        }
        for (let bank = 0; bank < 2; bank++){
          const gb = slot * 2 + bank, o = gb * MAXM, id = s.banks[bank] ? s.banks[bank] + '#' + sd.id : null;
          if (v.bt[gb] !== id){                         // this bank now holds another body
            // emptied (the body left at a Type boundary): leave it ringing as its gains fade out over the chunk
            v.bt[gb] = id;
            if (id){
              for (let k = o; k < o + MAXM; k++){ v.zr[k] = 0; v.zi[k] = 0; }
              v.snap |= 1 << gb;
              if (v.t > 0 && v.pI >= v.pN){ v.inject |= 1 << gb; v.fin[gb] = FIN; }   // a ringing note: bring it in as if struck with the rest
              else v.fin[gb] = 0;
            } else { v.fin[gb] = 0; for (let k = o; k < o + MAXM; k++) v.ftg[k] = 0; }
          }
          for (let k = o + s.used[bank]; k < o + MAXM; k++){ v.b[k] = 0; v.tog[k] = 0; v.g[k] = 0; }
        }
        const FQ = this.fq || (this.fq = new Float64Array(NS)), FG = this.fg || (this.fg = new Float64Array(NS));
        overTop(s, f0, ceil, sr, p.over, FQ, FG);
        for (let k = 0; k < NS; k++){
          if (k % MAXM >= s.used[(k / MAXM) | 0]) continue;
          const q = base + k, gb = (q / MAXM) | 0;
          const f = FQ[k];
          v.f[q] = f;
          const og = w * s.w[k] * FG[k] * (f >= ceil ? 0 : Math.min(1, (ceil - f) / (0.1 * ceil)));
          const Tb = T;
          const ring = Math.min(40, Math.max(0.005, Tb * s.tmul[k]));
          const th = 2 * Math.PI * f / sr, r = Math.exp(-6.9078 / (ring * sr));
          v.tr[q] = r * Math.cos(th); v.ti[q] = r * Math.sin(th);      // targets: chunk() ramps to them per sample
          v.rr[q] = r;                                                // the pole's radius, kept for Motion
          if (k === 0 && slot === v.act) v.lT = Math.min(40, Math.max(0.005, Tb * s.tmul[k]));
          v.ogu[q] = w > 0 ? og / w : 0;                               // the slot's own output gain, before the crossfade
          v.ftg[q] = og;
          const ogf = v.fin[gb] > 0 ? og * (1 - v.fin[gb] / FIN) : og;   // fading in, not switched on: no click
          v.b[q] = s.w[k] > 1e-3 ? s.gain[k] : 0; v.tog[q] = ogf; v.g[q] = s.gain[k] * og;
          if (v.snap & (1 << gb)){ v.pr[q] = v.tr[q]; v.pi[q] = v.ti[q]; }   // a new body starts on its own poles
          if (v.inject & (1 << gb)){
            // the mallet's strike, filtered by its contact time, then decayed for the time since the note began
            const u = 2 * f * v.tc, m = Math.abs(u - 1) < 1e-6 ? Math.PI / 4 : Math.cos(Math.PI * f * v.tc) / (1 - u * u);
            const T60 = ring;
            v.zr[q] = v.b[q] * v.amp * m * Math.exp(-6.9078 * v.t / (T60 * sr)); v.zi[q] = 0; v.og[q] = 0;
          }
        }
      }
      v.inject = 0; v.snap = 0;
      v.n = NSV;
    }
    start(v, note, vel){
      const p = this.p, sr = this.sr;
      v.on = true; v.note = note; v.vel = vel; v.gate = true; v.damped = false; v.age = ++this.age;
      v.zr.fill(0); v.zi.fill(0); v.n = 0; v.bt = [null, null, null, null]; v.fin = [0, 0, 0, 0]; v.t = 0; v.inject = 0;
      v.act = 0; v.xing = false; v.xf = 0;
      v.sl[0].K = p.shape; v.sl[0].S = this.shapeAt(p.shape, 0); v.sl[0].T = p.stretch; v.sl[0].Q = p.scanK; v.sl[0].Sc = this.scanAt(p.scanK, 0);
      v.sl[0].Y = p.typePos;                        // v2: Type is the slot's own, like Shape and Stretch
      v.sl[0].H = p.hitScatter ? (Math.random() * 2 - 1) * p.hitScatter : 0;   // scatter: a mallet never lands twice in the same place
      v.sl[0].id = ++this.sid; v.sl[0].set = this.setFor(v.sl[0]);
      v.sl[1].set = null;
      v.env = 0; v.stage = 1; v.fade = 0; v.pending = null;
      this.tune(v);
      v.pr.set(v.tr); v.pi.set(v.ti); v.og.set(v.tog);        // a new note starts on its targets
      // velocity → stiffness (p.velStiff, in knob units): at velocity 80 the Stiffness knob as set; softer down to
      // knob − amount at 0, harder up to knob + amount at 99
      const sOff = p.velStiff ? p.velStiff * (vel < 0.8 ? (vel - 0.8) / 0.8 : (vel - 0.8) / 0.2) : 0;
      const sEff = Math.min(1, Math.max(0, p.stiff + sOff));
      // wider range (p.stiffWide): 12 ms (soft felt, a thump) .. 0.06 ms, instead of 3 ms .. 0.06 ms
      const tc = (p.stiffWide ? 0.012 * Math.pow(0.005, sEff) : 0.003 * Math.pow(0.02, sEff)) * (1.25 - 0.5 * vel);   // 3 ms (felt) .. 0.06 ms (steel)
      // level per note: what the ceiling and the mallet's own roll-off leave, made up
      let e = 0, em = 0;
      for (let k = 0; k < v.n; k++){
        const u = 2 * v.f[k] * tc, m = Math.abs(u - 1) < 1e-6 ? Math.PI / 4 : Math.cos(Math.PI * v.f[k] * tc) / (1 - u * u);
        e += v.g[k] ** 2; em += (v.g[k] * m) ** 2;
      }
      const boost = Math.min(1000, 1 / Math.sqrt(e + 1e-9)) * Math.min(p.scan >= 0 ? 14 : 4, Math.sqrt((e + 1e-9) / (em + 1e-12)));   // Scan's top focus sits where the mallet barely reaches
      v.pN = Math.max(1, Math.round(tc * sr)); v.pI = 0; v.pA = boost * vel * Math.PI / (2 * v.pN);
      v.tc = tc; v.amp = boost * vel; v.vel0 = vel; v.t0id = (this.noteId = (this.noteId || 0) + 1); v.lA = 0;
      // Knob 4 play modes. bounce: 00..50 a dropped mallet (1..8 strikes, each 28% sooner and 40% softer);
      // 51..99 a roll while the key is held, 6..28 strikes a second, a little uneven. bow: see the bow below.
      v.rA = v.pA; v.rN = 0; v.rT = 0; v.rI = 0; v.rRoll = false; v.bowA = 0; v.bowE = 0; v.bowG = 0; v.bowLp = 0; v.bowPh = 0;
      const u = p.k4;
      if (p.play === 'bounce' && u > 0.02){
        if (u <= 0.5){ v.rN = Math.round(1 + (u / 0.5) * 7) - 1; v.rI = 0.13 * sr; v.rT = v.rI; v.rG = 0.6; }
        else { v.rRoll = true; v.rI = sr / (6 * Math.pow(28 / 6, (u - 0.5) / 0.49)); v.rT = v.rI; v.rG = 0.38; }
      }
      if (p.play === 'bow' && u > 0.02){
        const b = Math.min(1, u / 0.5), pr = Math.max(0, (u - 0.5) / 0.49);        // bow amount, then pressure
        v.pA *= 1 - 0.85 * b;                                                        // the strike gives way to the bow
        v.bowA = Math.sqrt(b) * boost * vel * 0.016 * (1 - 0.7 * pr);       // pressure's brighter friction carries more energy
        v.bowUp = 1 / (0.09 * sr); v.bowE = 0;
        v.bowC = 1 - Math.exp(-2 * Math.PI * (700 * Math.pow(16, pr)) / sr);       // pressure brightens the friction
        v.bowGrit = 0.9 * pr * pr;                                                   // and at the top it grinds
        v.bowInc = (440 * Math.pow(2, (v.note - 69) / 12)) / sr;
      }
      v.nA = boost * p.noise * vel * 0.25; v.nD = Math.exp(-1 / (sr * (0.003 + tc * 3)));
      v.nC = 1 - Math.exp(-2 * Math.PI * (400 * Math.pow(45, p.color)) / sr); v.nLp = 0;
    }
    noteOn(note, vel){
      let v = this.v.find(x => !x.on);
      if (!v){ v = this.v.reduce((a, b) => (a.pending ? b : b.pending ? a : (a.age < b.age ? a : b))); }
      if (v.on){ v.fade = FADE; v.pending = { note, vel, off:false }; }
      else this.start(v, note, vel);
    }
    noteOff(note){
      for (const v of this.v){
        if (v.pending && v.pending.note === note) v.pending.off = true;
        else if (v.on && v.gate && v.note === note && !v.fade){
          v.gate = false; v.stage = 4;
          if (this.p.damp){ v.damped = true; this.tune(v); }
        }
      }
    }
    // auto arp: Cmaj7 up and down over three octaves (C3..C6), 16ths, half-step gate
    setArp(a){
      if (!this.arp){
        const up = []; for (let o = 0; o < 3; o++) for (const n of [0, 4, 7, 11]) up.push(48 + 12 * o + n);
        up.push(84);
        this.arp = { on:false, bpm:120, seq: up.concat(up.slice(1, -1).reverse()), i:0, t:0, g:0, cur:-1 };
      }
      const A = this.arp, was = A.on;
      Object.assign(A, a);
      if (A.on && !was){ A.i = 0; A.t = 0; }
      if (!A.on && was && A.cur >= 0){ this.noteOff(A.cur); A.cur = -1; }
    }
    arpStep(n){
      const A = this.arp; if (!A || !A.on) return;
      const step = this.sr * 60 / A.bpm / 4;
      A.g -= n; if (A.g <= 0 && A.cur >= 0){ this.noteOff(A.cur); A.cur = -1; }
      A.t -= n;
      if (A.t <= 0){
        const note = A.seq[A.i++ % A.seq.length];
        this.noteOn(note, this.p.vel); A.cur = note; A.g = step / 2; A.t += step;
        this.lastArp = note;
      }
    }
    rand(){ this.seed = (this.seed * 1664525 + 1013904223) >>> 0; return this.seed / 2147483648 - 1; }
    // Output: plain gain, then a limiter one 64-sample chunk behind (as Metal's), linear below -1 dBFS.
    // Each chunk ramps from the last gain to the lowest of: what holds it under the threshold, what holds the
    // next chunk under it, and the last gain recovering by about 1 dB per 100 ms. Below the threshold it does nothing.
    // Motion: each chunk, re-aim the poles (pitch kinds) or set the output gains (loudness kinds) of every mode
    // Shimmer layer (p.paf): one PAF formant generator per voice (Puckette's phase-aligned formant), a harmonic
    // series of the note with one moving peak of energy, at a fixed cost however many harmonics it lights.
    // It is steered by the same controls as the modes: Knob 4's focus (plain Scan, or Sweep / Chase / Stack moving
    // it), Ripple swinging it up and down, Spin pulsing its level, Whoop bending its pitch with the fundamental.
    // It rings with the body's fundamental. Formant centre c (in harmonics) = top^(0.93 F), as Scan's spotlight;
    // bandwidth index k = 0.55 c (a constant Q); level held with sqrt(k) (measured).
    pafLayer(v, len){
      const p = this.p, sr = this.sr, vb = this.vb, t = v.t / sr;
      const f0 = 440 * Math.pow(2, (v.note - 69) / 12) * (whoopLadder(p.whoop) && p.typeOrder === 'v2' ? motionPitch('whoop', p.whoop, 0, t, v.vel0 || 0.8) : 1);
      let top = 1, n = 0;
      for (let k = 0; k < NS; k++){ const q = v.act * NS + k; if (v.rr[q] && v.g[q]){ top = Math.max(top, v.f[q] / (440 * Math.pow(2, (v.note - 69) / 12))); n++; } }
      let F = p.k4dyn ? spotFocus(p.k4dyn, p.k4u, t)[0] : p.scan >= 0 ? p.scan : 0.5;
      if (p.ripple > 0.005){ ripExp = p.ripCurve === 'exp'; const u = p.ripple; F += 0.4 * (ripExp ? Math.pow(u, 0.45) : u) * Math.sin(2 * Math.PI * rippleRate(u) * t); }
      // styles (p.pafStyle): bold reaches past the body's top overtone (up to an octave above it) with a narrower,
      // whistlier peak, and up to 11 dB louder at 99; halo's spotlight climbs as the note rings (up to +0.35 of the
      // range over about a second), and the layer swells in and outlasts the body (below)
      const st = p.pafStyle || 'strike', u = p.paf;
      if (st === 'halo') F += 0.35 * u * (1 - Math.exp(-t / 0.6));
      if (st === 'strike') F += (1 - Math.min(1, F)) * 0.7 * u;      // strike: the spotlight leans up toward the top overtone too
      F = Math.min(1, Math.max(0, F));
      const reach = st === 'bold' ? 1 + u : 1;
      const cMax = Math.max(1, 0.45 * sr / f0), c = Math.min(cMax, Math.max(1, reach * Math.pow(Math.max(top, 2), 0.93 * F)));
      const kk = 0.55 * c * (st === 'bold' ? 1 + 1.5 * u : 1), ni = Math.floor(c), fr = c - ni, gk = Math.sqrt(kk) / 0.52;
      const spin = p.typeOrder === 'v2' && p.spin > 0.005 ? motionLevel('spin', p.spin, 0, t, n) : 1;
      // level: the knob, the strike's velocity, the body's own fundamental ring
      if (v.lE === undefined || v.lT0 !== v.t0id){ v.lE = 1; v.lT0 = v.t0id; v.pph = 0; }
      const T = Math.max(0.05, v.lT || 2) * (st === 'halo' ? 1.5 + 2 * u : 1), dec = Math.exp(-6.9078 * len / (T * sr));
      const boost = st === 'bold' ? 1 + 2.5 * u : st === 'halo' ? (1 + 1.2 * u) * (1 - Math.exp(-t / (0.05 + 0.3 * u))) : 1;   // halo: a 50..350 ms swell
      const a0 = (v.lA || 0), a1 = p.paf * 0.5 * (v.vel0 || 0.8) * v.lE * spin * gk * boost, da = (a1 - a0) / len;
      let ph = v.pph, A = a0; const inc = f0 / sr;
      for (let i = 0; i < len; i++){
        const sp = Math.sin(Math.PI * ph), m = 1 / (1 + kk * kk * sp * sp);
        const car = (1 - fr) * Math.cos(2 * Math.PI * ni * ph) + fr * Math.cos(2 * Math.PI * (ni + 1) * ph);
        vb[i] += A * m * car; A += da;
        ph += inc; if (ph >= 1) ph -= 1;
      }
      v.pph = ph; v.lA = a1; v.lE *= dec;
    }
    // Motion (v2): Whoop, Spin and Ripple, each its own knob and all usable at once. Each chunk: Whoop re-aims
    // every mode's pole; Spin and Ripple set every mode's output gain (their effects multiply).
    motion(){
      const p = this.p;
      spinExp = p.spinCurve === 'exp'; ripExp = p.ripCurve === 'exp';
      const v2 = p.typeOrder === 'v2', dyn = p.k4dyn;
      const wh = v2 && !!whoopLadder(p.whoop), sp = v2 && p.spin > 0.005, rp = v2 && p.ripple > 0.005;
      if (!wh && !sp && !rp && !dyn) return;
      const sr = this.sr, fac = this.mfac || (this.mfac = new Float64Array(NS));
      for (const v of this.v){
        if (!v.on) continue;
        const t = v.t / sr, f0 = 440 * Math.pow(2, (v.note - 69) / 12);
        for (let slot = 0; slot < 2; slot++){
          const sd = v.sl[slot]; if (!sd.set) continue;
          const n = sd.set.used[0] + sd.set.used[1];
          // the moving spotlight's weights for this slot, the slot's level held
          let spot = null;
          if (dyn){
            let top = 1;
            for (let k = 0; k < NS; k++){ const q = slot * NS + k; if (v.rr[q] && v.g[q]) top = Math.max(top, v.f[q] / f0); }
            const [F, wf] = spotFocus(dyn, p.k4u, t), R = Math.pow(top, 0.93 * F);
            const wd = wf * Math.min(0.5, Math.max(0.09, 0.3 * Math.log2(Math.max(1.05, top))));
            let e0 = 0, e1 = 0;
            for (let k = 0; k < NS; k++){
              const q = slot * NS + k; if (!v.rr[q]) { fac[k] = 1; continue; }
              let w = spotGain(v.f[q] / f0, R, wd, k % MAXM);
              if (dyn === 'stack' && p.k4u > 0.02){                // the ripple riding on the focus
                const u = p.k4u, d = (0.45 + 0.55 * u) * u * (k % MAXM === 0 ? 0.5 : 1), sh = 1 + 5 * u * u;
                const ph = Math.pow(0.5 + 0.5 * Math.cos(2 * Math.PI * ((0.8 + 6.2 * u * u) * t - (k % MAXM) / Math.max(2, n))), sh);
                w *= ((1 - d) + d * ph) / ((1 - d) + d * rippleMean(sh));
              }
              fac[k] = w; e0 += v.g[q] * v.g[q]; e1 += (v.g[q] * w) ** 2;
            }
            const sc = e1 > 1e-20 ? Math.sqrt(e0 / e1) : 1;
            for (let k = 0; k < NS; k++) fac[k] *= sc;
            spot = fac;
          }
          for (let k = 0; k < NS; k++){
            const q = slot * NS + k; if (!v.rr[q]) continue;
            const km = k % MAXM;
            if (wh){
              const th = 2 * Math.PI * Math.min(0.45 * sr, v.f[q] * motionPitch('whoop', p.whoop, km, t, v.vel0 || 0.8)) / sr;   // held below 0.45 sr (19.8 kHz at 44.1): within the lean loop's 8x headroom for x
              v.tr[q] = v.rr[q] * Math.cos(th); v.ti[q] = v.rr[q] * Math.sin(th);
              if (v.t === 0){ v.pr[q] = v.tr[q]; v.pi[q] = v.ti[q]; }   // the strike lands on Whoop's starting pitch (no slide from the plain note during it)
            }
            if ((sp || rp || spot) && v.fin[(q / MAXM) | 0] === 0)
              v.tog[q] = v.ftg[q] * (sp ? motionLevel('spin', p.spin, km, t, n) : 1) * (rp ? motionLevel('ripple', p.ripple, km, t, n) : 1) * (spot ? spot[k] : 1);
          }
        }
      }
    }
    process(out, len){
      let pk = 0, active = 0;
      if (!this.dl){ this.dl = new Float64Array(64); this.nx = new Float64Array(64); this.lg = 1; }
      const thr = 0.891, rec = Math.pow(10, 1 / 20 * 64 / (0.1 * this.sr));
      for (let o = 0; o < len; o += 64){
        const n = Math.min(64, len - o);
        this.glide(n);
        this.motion();
        this.arpStep(n);
        active = this.chunk(out, o, n);
        const vol = 0.5 * this.p.vol;
        let pn = 0, pd = 0;
        for (let i = 0; i < n; i++){ const x = out[o + i] * vol; this.nx[i] = x; const a = Math.abs(x); if (a > pn) pn = a; }
        for (let i = 0; i < n; i++){ const a = Math.abs(this.dl[i]); if (a > pd) pd = a; }
        const g1 = Math.min(1, thr / Math.max(pd, 1e-9), thr / Math.max(pn, 1e-9), this.lg * rec), g0 = this.lg;
        for (let i = 0; i < n; i++){
          const y = this.dl[i] * (g0 + (g1 - g0) * (i + 1) / n);
          out[o + i] = y; const a = Math.abs(y); if (a > pk) pk = a;
          this.dl[i] = this.nx[i];
        }
        this.lg = g1; this.gr = g1;
      }
      this.peak = Math.max(pk, this.peak * 0.9);
      this.active = active;
    }
    chunk(out, o, len){
      const p = this.p, sr = this.sr, xb = this.xb, vb = this.vb;
      out.fill(0, o, o + len);
      const atkInc = 1 / (envT.atk(p.atk) * sr);
      const decC = Math.exp(-6.9078 / (envT.dec(p.dec) * sr));
      const relC = Math.exp(-6.9078 / (envT.rel(p.rel) * sr));
      let active = 0;
      for (const v of this.v){
        if (!v.on) continue;
        active++; v.t += len;
        for (let gb = 0; gb < 4; gb++) if (v.fin[gb] > 0){          // advance a fade-in
          v.fin[gb]--; const a = 1 - v.fin[gb] / FIN;
          for (let q = gb * MAXM; q < (gb + 1) * MAXM; q++) v.tog[q] = v.ftg[q] * a;
        }
        let any = false;
        for (let i = 0; i < len; i++){
          let x = 0;
          if (v.pI < v.pN){ x = v.pA * Math.sin(Math.PI * (v.pI + 0.5) / v.pN); v.pI++; }
          if (v.rI && (v.rN > 0 || (v.rRoll && v.gate))){         // the next bounce or roll stroke
            if (--v.rT <= 0){
              if (v.rRoll){ v.pA = v.rA * v.rG * (0.85 + 0.3 * Math.random()); v.rT = v.rI * (0.9 + 0.2 * Math.random()); }
              else { v.rA *= v.rG; v.pA = v.rA; v.rI *= 0.72; v.rT = v.rI; v.rN--; }
              v.pI = 0;
            }
          }
          if (v.bowA){                                            // the bow: friction noise, swelling in, held while the key is
            if (v.gate){ v.bowE += v.bowUp; if (v.bowE > 1) v.bowE = 1; } else { v.bowE *= 0.9995; if (v.bowE < 1e-4) v.bowA = 0; }
            v.bowLp += v.bowC * (this.rand() - v.bowLp);
            let f = v.bowLp;
            if (v.bowGrit){ v.bowPh += v.bowInc * (0.97 + 0.06 * Math.random()); if (v.bowPh >= 1){ v.bowPh -= 1; v.bowG = this.rand(); }
              f += v.bowGrit * v.bowG * (v.bowPh < 0.15 ? 1 : 0); }            // stick-slip grabs at the note's rate
            x += v.bowA * v.bowE * f;
          }
          if (v.nA > 1e-6){ v.nLp += v.nC * (this.rand() - v.nLp); x += v.nLp * v.nA; v.nA *= v.nD; }
          xb[i] = x; vb[i] = 0; if (x !== 0) any = true;
        }
        for (let k = 0; k < v.n; k++){
          let pr = v.pr[k], pi = v.pi[k], og = v.og[k];
          const b = any ? v.b[k] : 0, dr = (v.tr[k] - pr) / len, di = (v.ti[k] - pi) / len, dg = (v.tog[k] - og) / len;
          v.pr[k] = v.tr[k]; v.pi[k] = v.ti[k]; v.og[k] = v.tog[k];
          let zr = v.zr[k], zi = v.zi[k];
          if (b === 0 && zr * zr + zi * zi < 1e-14) continue;
          if (p.lean){
            // the OP-XY lean loop (p.lean): a "magic circle" oscillator (2 multiplies a sample, not 4), its tuning
            // and decay set once a block (no per-sample pole ramps; the decay applied to the state at the block's
            // end), and the mallet's input only while the strike is actually happening. x stands in for zr, y
            // (the heard one) for zi. On the device e and r^64 come from the same place the poles do; here they are
            // read back off the target pole.
            const th = Math.atan2(v.ti[k], v.tr[k]), rN = Math.pow(Math.hypot(v.tr[k], v.ti[k]), len), e = 2 * Math.sin(th / 2);
            let x = zr, y = zi;
            // a retune: the magic circle's x leads y by half a sample's angle, so re-express x for the new angle
            // (y is kept), which holds the level and phase through any pitch move (Whoop's steps, Type, Spread)
            const t0 = v.mth[k];
            if (t0 !== th && t0 > 0){ const c = (x - y * Math.sin(t0 / 2)) / Math.cos(t0 / 2); x = c * Math.cos(th / 2) + y * Math.sin(th / 2); }
            v.mth[k] = th;
            // the block's decay rides on the gain ramp (free: it only changes dg), so the level falls smoothly through
            // the block instead of stepping at its end; the state takes r^64 at the end and the next block starts at tog
            const dgl = (v.tog[k] * rN - og) / len;
            // the strike's input scaled by cos(th/2): a kick into x rings y at 1/cos(th/2) of the phasor's level (+0.3 dB
            // at 4 kHz, +5 dB for a mode Whoop has thrown up two octaves), so this keeps every mode as loud as before
            const bl = b * Math.cos(th / 2);
            if (b !== 0) for (let i = 0; i < len; i++){ x = x - e * y + bl * xb[i]; y += e * x; vb[i] += og * y; og += dgl; }
            else for (let i = 0; i < len; i++){ x -= e * y; y += e * x; vb[i] += og * y; og += dgl; }
            v.zr[k] = x * rN; v.zi[k] = y * rN;
            continue;
          }
          for (let i = 0; i < len; i++){
            pr += dr; pi += di; og += dg;
            const nr = pr * zr - pi * zi + b * xb[i];
            zi = pr * zi + pi * zr; zr = nr;
            vb[i] += og * zi;
          }
          v.zr[k] = zr; v.zi[k] = zi;
        }
        if (p.paf > 0.005) this.pafLayer(v, len);
        for (let i = 0; i < len; i++){
          if (v.stage === 1){ v.env += atkInc; if (v.env >= 1){ v.env = 1; v.stage = 2; } }
          else if (v.stage === 2){ v.env = p.sus + (v.env - p.sus) * decC; }
          else if (v.stage === 4){ v.env *= relC; }
          let g = v.env * (p.trim || 1);
          if (v.fade > 0){ g *= v.fade / FADE; v.fade--; if (v.fade === 0){ const pd = v.pending; this.start(v, pd.note, pd.vel); if (pd.off) this.noteOff(pd.note); } }
          out[o + i] += vb[i] * g;
        }
        if (!v.fade && ((v.stage === 4 && v.env < 1e-4) || (v.stage === 2 && p.sus < 1e-4 && v.env < 1e-4))) v.on = false;
      }
      return active;
    }
  }
  return { overTop, ceilHz, Engine, spreadWarp, tunePlace, whoopLadder, spotFocus, buildModes, DEFAULTS, MAXM, NS, NV, t60, TYPES, ORDERS, orderOf, stepInfo, shapeVal, stretchExp };
}
if (typeof module !== "undefined") module.exports = DSP;
