import os
def W(name, sr, secs, ev):
    with open(f'sc/{name}.txt','w') as f:
        f.write(f'sr {sr} len {int(sr*secs)}\n')
        for t,cmd,*a in ev: f.write(f'{int(t*sr)} {cmd} '+' '.join(str(x) for x in a)+'\n')
S=48000
W('default_c4',S,2.5,[(0,'on',60,0.8),(1.5,'off',60)])
for tv in [0,0.2,0.45,0.7,0.85,1.0]: W(f'type_{int(tv*100)}',S,2,[(0,'set','type',tv),(0,'on',57,0.8),(1.2,'off',57)])
for bv in [0,0.25,0.75,1.0]: W(f'bloom_{int(bv*100)}',S,2,[(0,'set','bloom',bv),(0,'on',64,0.8),(1.2,'off',64)])
for tu in [0,0.25,0.75,1.0]: W(f'tune_{int(tu*100)}',S,2,[(0,'set','tune',tu),(0,'set','type',0.8),(0,'on',55,0.8),(1.2,'off',55)])
for sh in [0,1.0]: W(f'shimmer_{int(sh*100)}',S,2,[(0,'set','shimmer',sh),(0,'on',60,0.9),(1.2,'off',60)])
for x in ['ripple','spin']:
    for u in [0.2,0.6,1.0]: W(f'{x}_{int(u*100)}',S,2,[(0,'set',x,u),(0,'on',60,0.8),(1.5,'off',60)])
for u in [0.0,0.2,0.9,1.0]: W(f'whoop_{int(u*100)}',S,1.5,[(0,'set','whoop',u),(0,'on',60,0.8),(1.0,'off',60)])
for u in [0.3,0.5,0.7,0.95]: W(f'scan_{int(u*100)}',S,2,[(0,'set','scan',u),(0,'on',60,0.8),(1.5,'off',60)])
W('bright_high',S,2,[(0,'set','type',1.0),(0,'set','bloom',1.0),(0,'on',84,1.0),(1.2,'off',84)])
W('modes_6',S,2,[(0,'set','modes',6),(0,'set','type',0.6),(0,'on',48,0.8),(1.5,'off',48)])
W('modes_6_motion',S,2,[(0,'set','modes',6),(0,'set','ripple',0.5),(0,'set','spin',0.3),(0,'set','whoop',0.3),(0,'on',52,0.8),(1.5,'off',52)])
# live knob moves: crossfades on a ringing note
ev=[(0,'on',60,0.8)]
for i in range(40): ev.append((0.3+i*0.02,'set','type',0.5+0.4*i/39))
ev+= [(1.3,'set','bloom',0.9),(1.8,'set','tune',0.9),(2.3,'set','scan',0.4),(2.8,'off',60)]
W('live_moves',S,3.5,ev)
W('live_modes',S,2.5,[(0,'set','ripple',0.4),(0,'on',60,0.8),(0.6,'set','modes',8),(1.2,'set','modes',3),(1.8,'off',60)])
# chords and voice stealing
ev=[]; 
for i,n in enumerate([48,52,55,59,62,65,69,72,76,79,83]): ev.append((i*0.05,'on',n,0.7))
ev+= [(1.5,'off',n) for n in [48,52,55,59,62,65,69,72,76,79,83]]
W('chord_steal',S,3,ev)
W('sr441_default',44100,2,[(0,'on',60,0.8),(1.2,'off',60)])
W('adsr',S,3,[(0,'set','attack',0.4),(0,'set','decay',0.3),(0,'set','sustain',0.4),(0,'set','release',0.5),(0,'on',60,0.8),(1.5,'off',60)])
print(len(os.listdir('sc')))
