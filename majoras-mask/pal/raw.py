import sys,hashlib,struct,crunch64
from pathlib import Path
v=sys.stdin.buffer.read()
assert hashlib.sha256(v).hexdigest()=='6e05b8f7f882b5887c7cca7cd8282b2259ca96d4680c9b8c20353fdbbe1b9244'
out=Path('../raw');out.mkdir(exist_ok=True)
for line in open('../stage/dma.tsv'):
 i,n,a,b=line.split()
 d=v[int(a,0):int(b,0)]
 (out/n).write_bytes(d)
 if int(i) in [*range(17,29),30]:
  h=struct.unpack_from('>I',d)[0]; ends=struct.unpack_from('>'+str(h//4-1)+'I',d,4)
  (out/(n+'.unarchive')).write_bytes(b''.join(crunch64.yaz0.decompress(d[h+a:h+b]) for a,b in zip([0,*ends],ends)))
