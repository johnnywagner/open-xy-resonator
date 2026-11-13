typedef int int32_t; typedef unsigned int uint32_t; typedef long long int64_t;
typedef int32_t i32; typedef uint32_t u32; typedef int64_t i64;
static inline i32 mf(i32 a, i32 b){ i32 r; __asm__("%0 = %1 * %2 (T);" : "=d"(r) : "d"(a), "d"(b) : "ASTAT", "CC"); return r; }   // Q31 fractional multiply
#define N 64
// state for one mode
typedef struct { i32 zr, zi, pr, pi, tr, ti, og, tog; } Mode;
typedef struct { i32 x, y, e, rN, og, tog; } MC;
// 1. today's phasor: pole ramped per sample, complex multiply, mallet input every sample, gain ramp
void phasor_full(Mode* m, const i32* xb, i32 b, i32* vb){
  i32 pr=m->pr, pi=m->pi, zr=m->zr, zi=m->zi, og=m->og;
  const i32 dr=(m->tr-pr)>>6, di=(m->ti-pi)>>6, dg=(m->tog-og)>>6;
  for(int i=0;i<N;i++){ pr+=dr; pi+=di; og+=dg;
    i32 nr = mf(pr,zr) - mf(pi,zi) + mf(b,xb[i]); zi = mf(pr,zi) + mf(pi,zr); zr = nr; vb[i] += mf(og,zi); }
  m->zr=zr; m->zi=zi; m->pr=pr; m->pi=pi; m->og=og;
}
// 2. phasor, pole set once a block, no input (after the strike)
void phasor_block(Mode* m, i32* vb){
  const i32 pr=m->tr, pi=m->ti; i32 zr=m->zr, zi=m->zi, og=m->og; const i32 dg=(m->tog-og)>>6;
  for(int i=0;i<N;i++){ og+=dg; i32 nr = mf(pr,zr) - mf(pi,zi); zi = mf(pr,zi) + mf(pi,zr); zr = nr; vb[i] += mf(og,zi); }
  m->zr=zr; m->zi=zi; m->og=og;
}
// 3. magic circle with input  4. without input (decay folded into gain ramp, state scaled at block end)
void magic_in(MC* m, const i32* xb, i32 b, i32* vb){
  i32 x=m->x, y=m->y, og=m->og; const i32 e=m->e, dg=(m->tog-og)>>6;
  for(int i=0;i<N;i++){ x = x - mf(e,y) + mf(b,xb[i]); y += mf(e,x); vb[i] += mf(og,y); og+=dg; }
  m->x=mf(x,m->rN); m->y=mf(y,m->rN); m->og=og;
}
void magic(MC* m, i32* vb){
  i32 x=m->x, y=m->y, og=m->og; const i32 e=m->e, dg=(m->tog-og)>>6;
  for(int i=0;i<N;i++){ x -= mf(e,y); y += mf(e,x); vb[i] += mf(og,y); og+=dg; }
  m->x=mf(x,m->rN); m->y=mf(y,m->rN); m->og=og;
}
// 5. PAF shimmer: one phase, a sine table, the bell 1/(1+k^2 s^2) from a table, two cosine harmonics crossfaded
extern i32 SIN[1024], BELL[1024];
typedef struct { u32 ph, inc; u32 ni; i32 fr, A, dA; } PAF;
void paf(PAF* p, i32* vb){
  u32 ph=p->ph; const u32 inc=p->inc, n0=p->ni, n1=p->ni+1; const i32 fr=p->fr; i32 A=p->A; const i32 dA=p->dA;
  for(int i=0;i<N;i++){ ph+=inc;
    const i32 s = SIN[(ph>>23)&511];                         // sin(pi*ph) over a half period
    const i32 m = BELL[((u32)mf(s,s))>>21];                  // 1/(1+k^2 s^2), k set per block
    const i32 c0 = SIN[((ph*n0)>>22)+256 & 1023], c1 = SIN[((ph*n1)>>22)+256 & 1023];
    const i32 car = c0 + mf(fr, c1 - c0);
    vb[i] += mf(mf(A,m),car); A+=dA; }
  p->ph=ph; p->A=A;
}
// 6. half-band x2 interpolator: 32 half-rate samples in, 64 out, 12 taps on the odd phase (symmetric: 6 multiplies)
extern i32 HB[6];
void halfband(i32* hist /*32+12*/, i32* vb){
  for(int i=0;i<32;i++){ const i32* h=hist+i;
    vb[2*i] += h[6];
    i32 acc = mf(HB[0],h[0]+h[11]) + mf(HB[1],h[1]+h[10]) + mf(HB[2],h[2]+h[9]) + mf(HB[3],h[3]+h[8]) + mf(HB[4],h[4]+h[7]) + mf(HB[5],h[5]+h[6]);
    vb[2*i+1] += acc; }
}
// 7. magic circle at half rate: 32 samples a block
void magic_half(MC* m, i32* vh){
  i32 x=m->x, y=m->y, og=m->og; const i32 e=m->e, dg=(m->tog-og)>>5;
  for(int i=0;i<32;i++){ x -= mf(e,y); y += mf(e,x); vh[i] += mf(og,y); og+=dg; }
  m->x=mf(x,m->rN); m->y=mf(y,m->rN); m->og=og;
}
// the SDK's reference loop (590 Blackfin instructions a block)
extern i32 TAB[256];
void reference(u32* phase, i32* low, i32* out){ u32 p=*phase; i32 l=*low;
  for(int i=0;i<64;i++){ p+=42852281u; l += (TAB[p>>24]-l)>>4; out[i]=l; } *phase=p; *low=l; }
// 8. two magic-circle modes in one loop: one load/store of the output per sample for both
void magic2(MC* a, MC* c, i32* vb){
  i32 x0=a->x, y0=a->y, g0=a->og, x1=c->x, y1=c->y, g1=c->og; const i32 e0=a->e, e1=c->e, d0=(a->tog-g0)>>6, d1=(c->tog-g1)>>6;
  for(int i=0;i<N;i++){ x0 -= mf(e0,y0); y0 += mf(e0,x0); x1 -= mf(e1,y1); y1 += mf(e1,x1);
    vb[i] += mf(g0,y0) + mf(g1,y1); g0+=d0; g1+=d1; }
  a->x=mf(x0,a->rN); a->y=mf(y0,a->rN); a->og=g0; c->x=mf(x1,c->rN); c->y=mf(y1,c->rN); c->og=g1;
}
// 9. magic circle, gain held for the block (no ramp): when nothing is moving
void magic_flat(MC* m, i32* vb){
  i32 x=m->x, y=m->y; const i32 e=m->e, og=m->og;
  for(int i=0;i<N;i++){ x -= mf(e,y); y += mf(e,x); vb[i] += mf(og,y); }
  m->x=mf(x,m->rN); m->y=mf(y,m->rN);
}
// 10. PAF, leaner: the carriers on their own phase counters (n*inc, so they stay locked to the bell's phase exactly)
extern i32 HSIN[512], COS[1024];
typedef struct { u32 ph, inc, p0, i0, p1, i1; i32 k2, fr, A, dA; } PAF2;
void paf2(PAF2* p, i32* vb){
  u32 ph=p->ph, p0=p->p0, p1=p->p1; const u32 inc=p->inc, i0=p->i0, i1=p->i1; const i32 k2=p->k2, fr=p->fr, dA=p->dA; i32 A=p->A;
  for(int i=0;i<N;i++){ ph+=inc; p0+=i0; p1+=i1;
    const i32 s = HSIN[ph>>23];
    const i32 m = BELL[(u32)mf(k2, mf(s,s))>>21];
    const i32 c0 = COS[p0>>22], c1 = COS[p1>>22];
    vb[i] += mf(mf(A,m), c0 + mf(fr, c1-c0)); A+=dA; }
  p->ph=ph; p->p0=p0; p->p1=p1; p->A=A;
}
// 11. PAF, one carrier (the spotlight's nearest harmonic; crossfading only while it moves between harmonics)
void paf1(PAF2* p, i32* vb){
  u32 ph=p->ph, p0=p->p0; const u32 inc=p->inc, i0=p->i0; const i32 k2=p->k2, dA=p->dA; i32 A=p->A;
  for(int i=0;i<N;i++){ ph+=inc; p0+=i0;
    const i32 s = HSIN[ph>>23];
    const i32 m = BELL[(u32)mf(k2, mf(s,s))>>21];
    vb[i] += mf(mf(A,m), COS[p0>>22]); A+=dA; }
  p->ph=ph; p->p0=p0; p->A=A;
}
// 12. half-band x2 interpolator, 4 taps (2 multiplies a pair)
void halfband4(i32* h, i32* vb){
  for(int i=0;i<32;i++){ vb[2*i] += h[i+2]; vb[2*i+1] += mf(1207959552, h[i+1]+h[i+2]) - mf(134217728, h[i]+h[i+3]); }
}
