import sys,re,glob
for d in sys.argv[1:]:
    f=(glob.glob(d+'/*_save/console.log')+glob.glob(d+'/console.log'))[0]; at=0; r=[]; g=[]
    for l in open(f,errors='replace'):
        if l.startswith('RATE'):
            m=re.search(r'now (\d+) \| shown ([\d.]+)/s.*late (\d+) .*a picture ([\d.]+) ms.*<=20 ms (\d+) <=36 (\d+) <=53 (\d+) longer (\d+)',l); r.append(m.groups())
        if l.startswith('GAP'): g.append(float(l.split()[2]))
    n=int(sys.argv[0]=='x') ; P=1000/59.763
    # real time only: the last 32 seconds' windows
    tot=0; k=len(g)
    while k>0 and tot<32000: k-=1; tot+=g[k]
    s=[round(x/P) for x in g[k:]]
    ch=sum(a!=b for a,b in zip(s,s[1:]))
    print(f"{d.split('/')[-1]:10} last 32 s: {len(s)/tot*1000:.1f} pictures/s, refreshes each "+' '.join(f'{i}:{s.count(i)}' for i in (1,2,3,4))+f", length changes {ch} | windows at 60: {sum(x[0]=='60' for x in r[-22:])} at 30/20: {sum(x[0]!='60' for x in r[-22:])}, 'a picture' {', '.join(x[3] for x in r[-8:])}")
