import re,glob,sys
# spcheck.py <gen dir>: functions of the recompiled code that can return, or run into another, with the stack pointer
# moved: a function cut in two at a wrong place. Exit code 1 if there is one that is not known.
KNOWN={'func_80057CEC'} # libultra's, goes on in a stub
HEAD=re.compile(r'frag_\w+_8..000[02]0$') # a fragment's first words: jumps to its functions
bad=0
for f in sorted(glob.glob(sys.argv[1]+'/funcs/*.c')):
    fn=None; body=[]
    def chk(fn,body):
        global bad
        # the end of a function whose endless loop never gets there (IDO keeps it): it starts with the registers' reload
        if body and re.match(r'(lw|ld|lwc1|ldc1)\s+\$\w+, 0x[0-9A-F]+\(\$sp\)',body[0][1]): return
        ins={}; order=[]
        for a,t in body:
            if a not in ins: order.append(a)
            ins[a]=t
        if not order: return
        idx={a:i for i,a in enumerate(order)}
        seen={}; st=[(order[0],0)]; out=set()
        def eff(t):
            m=re.match(r'addiu\s+\$sp, \$sp, (-?0x[0-9A-Fa-f]+)',t); return int(m.group(1),16) if m else 0
        while st:
            a,d=st.pop()
            while True:
                if a not in idx: out.add((a,d,'leaves')); break
                if (a,d) in seen: break
                seen[(a,d)]=1; t=ins[a]; i=idx[a]; nx=order[i+1] if i+1<len(order) else None
                op=t.split()[0]
                if op=='jr' and '$ra' in t:
                    out.add((a,d+(eff(ins[nx]) if nx else 0),'ret')); break
                if op=='jr': 
                    for x in body: pass
                    out.add((a,0,'jumptable')); 
                    # every label may be a target: not followed
                    break
                m=re.search(r'L_([0-9A-F]{8})',t)
                if op in('b','j') and m:
                    d+=eff(ins[nx]) if nx else 0; a=int(m.group(1),16); continue
                if op.startswith('b') and op!='break' and m:
                    lk=op.endswith('l') and op not in('bal','bgezal','bltzal')
                    e=eff(ins[nx]) if nx else 0
                    st.append((int(m.group(1),16),d+e))
                    if lk:
                        a=order[i+2] if i+2<len(order) else -1; continue
                    d+=e; a=order[i+2] if i+2<len(order) else -1; continue
                d+=eff(t); 
                if nx is None: out.add((a,d,'end')); break
                a=nx
        b=[(hex(a),d,k) for a,d,k in out if d!=0 or (k=='leaves' and not HEAD.match(fn))]
        if b and fn not in KNOWN: bad=1; print('spcheck:',f.split('/')[-1],fn,sorted(b)[:4])
    for l in open(f):
        m=re.match(r'RECOMP_FUNC void (\w+)',l)
        if m:
            if fn: chk(fn,body)
            fn=m.group(1); body=[]
        m=re.match(r'\s*// 0x([0-9A-F]{8}): (.*)',l)
        if m: body.append((int(m.group(1),16),m.group(2).strip()))
    if fn: chk(fn,body)
sys.exit(bad)
