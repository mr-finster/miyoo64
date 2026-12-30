from pathlib import Path
import subprocess,concurrent.futures as cf,sys,re
sys.path.insert(0,'hh/tools')
import texbe
base=Path('extracted/n64-us')
def convert(p):
 rel=p.relative_to(base)
 out=Path('build/hh-texbe')/rel
 if p.suffix=='.png':
  fmt=p.stem.split('.')[-1]
  cmd=['btex','-tt',fmt]
  out=out.with_suffix('.inc.c')
 else:
  cmd=['bblb' if p.suffix=='.bin' else 'bren']
  out=Path(str(out)+'.inc.c')
 if out.exists() and out.stat().st_mtime>p.stat().st_mtime:return
 out.parent.mkdir(exist_ok=True,parents=True)
 subprocess.run(['tools/ZAPD/ZAPD.out',*cmd,'-eh','-i',p,'-o',out],check=True)
 out.write_text(texbe.LIT.sub(texbe.swap,out.read_text()))
with cf.ThreadPoolExecutor(4) as t:
 list(t.map(convert,[p for p in base.rglob('*') if p.suffix in ('.png','.bin','.jpg')]))
