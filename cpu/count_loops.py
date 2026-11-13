import re,sys
L=open(sys.argv[1]).read().split('\n')
def ins(x): x=x.strip(); return x and not x.startswith('.') and not x.startswith('//') and not x.endswith(':')
fns=[(i,re.match(r'^(__Z\w+):',l).group(1)) for i,l in enumerate(L) if re.match(r'^(__Z\w+):',l)]
fns.append((len(L),None))
for (a,f),(b,_) in zip(fns,fns[1:]):
    body=L[a:b]; tot=sum(1 for x in body if ins(x)); loop=None
    for j,l in enumerate(body):
        m=re.search(r'LSETUP \((\.L\d+), (\.L\d+)\)',l)
        if m:
            ia=body.index(m.group(1)+':'); ib=body.index(m.group(2)+':')
            loop=[x.strip() for x in body[ia+1:ib+2] if ins(x)]
        m=re.search(r'jump (\.L\d+) \(bp\)',l)
        if m and loop is None and (m.group(1)+':') in body[:j]:
            ia=body.index(m.group(1)+':'); loop=[x.strip() for x in body[ia+1:j+1] if ins(x)]
    print(f"{f:34s} total {tot:4d}  loop/sample {len(loop) if loop else '-'}  muls {sum('(T)' in x for x in (loop or []))}")
    if loop and '-v' in sys.argv: print('   '+'\n   '.join(loop))
