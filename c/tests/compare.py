import numpy as np, sys, os, subprocess
def load(p): return np.fromfile(p, dtype=np.float32).astype(np.float64)
def bands(x, sr):
    N=4096; w=np.hanning(N); E=np.zeros(30)
    for s in range(0, len(x)-N, 2048):
        X=np.abs(np.fft.rfft(x[s:s+N]*w))**2; f=np.fft.rfftfreq(N,1/sr)
        b=np.floor(3*np.log2(np.maximum(f,1)/50)).astype(int)
        for i in range(30): E[i]+=X[b==i].sum()
    return 10*np.log10(E+1e-20)
def env(x, sr):
    n=int(0.05*sr); m=len(x)//n; return 10*np.log10((x[:m*n].reshape(m,n)**2).mean(1)+1e-20)
rows=[]
for f in sorted(os.listdir('sc')):
    nm=f[:-4]; sr=int(open('sc/'+f).readline().split()[1])
    subprocess.run(['./render_scenario','sc/'+f,'/tmp/c.raw'],check=True)
    subprocess.run(['node','render_mockup.js','sc/'+f,'/tmp/j.raw'],check=True,env=dict(os.environ,LEAN=os.environ.get('LEAN','0')))
    c=load('/tmp/c.raw'); j=load('/tmp/j.raw')
    lc=10*np.log10((c**2).mean()+1e-20); lj=10*np.log10((j**2).mean()+1e-20)
    bc=bands(c,sr); bj=bands(j,sr); ok=bj>bj.max()-50; bd=np.abs(bc-bj)[ok]
    ec=env(c,sr); ej=env(j,sr); ok2=ej>ej.max()-40; ed=np.abs(ec-ej)[ok2]
    corr=np.corrcoef(c,j)[0,1]
    rows.append((nm, lc-lj, bd.mean(), bd.max(), ed.max(), corr, np.abs(c).max(), np.isfinite(c).all()))
print(f"{'scenario':18s} {'level':>6s} {'band':>5s} {'bandmax':>7s} {'envmax':>6s} {'corr':>6s} {'peak':>6s}")
for r in rows: print(f"{r[0]:18s} {r[1]:+6.2f} {r[2]:5.2f} {r[3]:7.2f} {r[4]:6.2f} {r[5]:6.3f} {r[6]:6.3f} {'' if r[7] else 'NaN!'}")
