import sys,subprocess,concurrent.futures as cf,resource
from pathlib import Path
resource.setrlimit(resource.RLIMIT_CORE,(0,0))
ref=Path('../reference/xml/MM_PAL_11')
def zap(p):
 r=p.relative_to('assets/xml')
 if r.parts[0]=='audio' or p.stem=='kanji':return
 src=ref/r if (ref/r).exists() and (p.stem in ('Z2_LOST_WOODS', 'object_gk', 'object_mag', 'object_boss01', 'object_boss02', 'object_boss03', 'object_boss07', 'object_boss_hakugin', 'object_delf', 'object_ikn_demo', 'object_po_composer', 'object_zos') or r.parts[0] in ('code','overlays','interface','misc')) else p
 if (Path("../xml")/r).exists():src=Path("../xml")/r
 out=Path('extracted/n64-us/assets')/(r.parent if r.parts[0]=='scenes' else r.with_suffix(''))
 out.mkdir(exist_ok=True,parents=True)
 log=Path('../logs')/(p.stem+'.log')
 with log.open('wb') as f:
  x=subprocess.run(['tools/ZAPD/ZAPD.out','e','-eh','-i',src,'-b','../raw','-o',out,'-osf',out,'-gsf','1','-rconf','tools/ZAPDConfigs/MM/Config.xml','--cs-float','both'],stdout=f,stderr=f)
 if x.returncode:raise RuntimeError(str(p))
Path('../logs').mkdir(exist_ok=True)
with cf.ThreadPoolExecutor(4) as pool:list(pool.map(zap,sorted(Path('assets/xml').rglob('*.xml')) if not sys.argv[1:] else map(Path,sys.argv[1:])))
