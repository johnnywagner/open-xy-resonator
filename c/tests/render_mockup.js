// the mockup's engine (phasor loop, as the user has been hearing it), driven like the C one
const fs=require('fs'); const lib=require('../../resonator_dsp_reference.js')();
const [,, file, outp]=process.argv; const L=fs.readFileSync(file,'utf8').trim().split('\n');
const [, sr, , len]=L[0].split(/\s+/).map((x,i)=>i%2?+x:x);
const TYPE_AT=[0,0.32,0.54,0.76,0.90,0.99];
const K={type:0.5,bloom:0.5,tune:0.5,shimmer:0.5,ripple:0,spin:0,whoop:0.5,scan:0.5,attack:0,decay:0.75,sustain:1,release:0.72,modes:4};
function eff(){
  const s=K.type; let i=0; while(i<4 && s>TYPE_AT[i+1]) i++; const typePos=Math.min(5,i+(s-TYPE_AT[i])/(TYPE_AT[i+1]-TYPE_AT[i]));
  const u=K.shimmer, k4=K.scan;
  return Object.assign({},lib.DEFAULTS,{ typeOrder:'v2', swMode:'bloom', tuneMode:'clean', typePos, stretch:K.bloom, tune:K.tune, paf:u, pafStyle:'strike',
    ripple:K.ripple, spin:K.spin, whoop:K.whoop, spinCurve:'exp', ripCurve:'exp', k4:k4, k4mode:'scan', k4dyn:null, k4u:0,
    scan:k4<=0.5?k4/0.5:1, scanK:k4, scanEnv:true, scanCurve:'exp', scanEnd:'low', shapeEnv:false, shape:0.5, shapeWide:true,
    wide:true, play:'strike', trim:1, material:0, damping:0, velStiff:0, stiffWide:false, damp:false,
    stiff:u>0.005?0.6+0.4*u:0.6, color:u>0.005?0.6+0.4*u:0.6, noise:u>0.005?0.08+0.22*u:0.08,
    atk:K.attack, dec:K.decay, sus:K.sustain, rel:K.release, modes:Math.round(K.modes), modeN:Math.round(K.modes), xfade:true, liveGlide:false,
    lean:process.env.LEAN==='1', ceiling:20000, over:'fold', vol:0.35, hitScatter:0, snap:'off', inKey:'off' }); }
const e=new lib.Engine(+sr); e.setParams(eff());
const ev=L.slice(1).map(l=>l.trim().split(/\s+/)).filter(x=>x.length>=3);
const out=new Float32Array(+len), bs=128, b=new Float32Array(bs); let ei=0;
for(let o=0;o<+len;o+=bs){
  let dirty=false;
  while(ei<ev.length && +ev[ei][0]<=o){ const x=ev[ei++];
    if(x[1]==='on'){ if(dirty){ e.setParams(eff()); dirty=false; } e.noteOn(+x[2],+x[3]); }
    else if(x[1]==='off') e.noteOff(+x[2]);
    else { K[x[2]]=+x[3]; dirty=true; } }
  if(dirty) e.setParams(eff());
  const n=Math.min(bs,+len-o); const bb=n===bs?b:new Float32Array(n); e.process(bb,n); out.set(bb,o);
}
fs.writeFileSync(outp, Buffer.from(out.buffer));
