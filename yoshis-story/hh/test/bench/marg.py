import sys,glob,re
for d in sys.argv[1:]:
    L=[l.split() for l in open(glob.glob(d+'/*_save/console.log')[0],errors='replace') if l.startswith('MARGIN')]
    L=L[-900:]; m=sorted(float(x[1]) for x in L); n=len(m)
    print(f"{d[2:]:10} {n}: time to spare ms: least {m[0]} | 5% {m[n//20]} | half {m[n//2]} | most {m[-1]} | late {sum(x<0 for x in m)} | hold {set(x[5] for x in L)} pend {sorted(set(x[7] for x in L))} every {sorted(set(x[9] for x in L))}")
