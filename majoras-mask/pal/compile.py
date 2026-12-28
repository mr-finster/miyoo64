from pathlib import Path
import concurrent.futures,subprocess,sys
sys.path.insert(0,'hh/tools')
from mm_pack import TC, CFLAGS, INCS
out=Path('build/assets-pal')
out.mkdir(exist_ok=True,parents=True)
base=Path('extracted/n64-us/assets')
def compile(p):
 obj=out/(p.stem+'.o')
 if obj.exists() and obj.stat().st_size and obj.stat().st_mtime>p.stat().st_mtime:return
 with obj.with_suffix('.log').open('wb') as f:
  x=subprocess.run([TC+'gcc','-c',*CFLAGS,*INCS,'-I../stage','-Iinclude/audio','-o',obj.with_suffix(".tmp"),p],stdout=f,stderr=f)
 if x.returncode:raise RuntimeError(str(p))
 obj.with_suffix(".tmp").replace(obj)
files=[p for p in base.rglob('*.c') if p.relative_to(base).parts[0] in ('objects','scenes','misc','interface','archives') and p.stem not in ('link_animetion','map_grand_static','map_i_static','daytelop_static','title_static','parameter_static')]
with concurrent.futures.ThreadPoolExecutor(2) as t:list(t.map(compile,sorted(files)))
