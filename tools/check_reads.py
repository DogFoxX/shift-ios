# every read of a copied picture whose format, size or place differs from the copy's (same frame or the one before)
import re,sys
bpp={2:1,4:2,6:4,7:4,10:2,22:4,23:4,24:2,25:4,26:8,31:4,32:8,36:4,54:4,14:4}
ops=[]
for l in open(sys.argv[1],errors='ignore'):
    m=re.search(r'copy control (\w+) dest (\w+) pitch (\w+) info (\w+)',l)
    if m:
        c,d,p,i=[int(x,16) for x in m.groups()]; f=(i>>7)&63
        ops.append(('w',d&0x1ffff000,p&0x3fff,(p>>16)&0x3fff,f,i,(c&7)==4))
    if '[draw] #' in l and ' draw ' in l:
        ps=re.search(r'ps (\w+)',l).group(1)
        for m in re.finditer(r'(t\d+)=(\w+)/(\d+)x(\d+)/f(\d+)/d(\d)/(s\d+)/(\w+)/e(\d)',l): ops.append(('r',int(m[2],16)&0x1fffffff,int(m[3]),int(m[4]),int(m[5]),m[6],m[7],m[8],int(m[9]),ps))
w={}
seen=set()
for turn in (0,1):
    for o in ops:
        if o[0]=='w':
            if not any(b<o[1]<b+x[2]*x[3]*bpp.get(x[4],4) and x[4]==o[4] and x[2]==o[2] for b,x in w.items()): w[o[1]]=o
        elif turn:
            for b,x in w.items():
                if b<=o[1]<b+x[2]*x[3]*bpp.get(x[4],4):
                    same=b==o[1] and (x[4]==o[4] or {x[4],o[4]}=={7,54}) and x[5]&7==o[8]
                    k=(b,)+o[1:]
                    if k in seen: continue
                    seen.add(k)
                    print('same  ' if same and (x[2],x[3])==(o[2],o[3]) else 'DIFFER','%08X %dx%d f%d%s e%d'%(b,x[2],x[3],x[4],' depth' if x[6] else '',x[5]&7),'read at +%X'%(o[1]-b),'%dx%d f%d d%s %s swz %s e%d ps %s'%o[2:])
