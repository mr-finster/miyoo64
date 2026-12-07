import argparse, os, json, shutil, subprocess, tempfile, hashlib
from pathlib import Path
parser=argparse.ArgumentParser(description='Test candidate converters with private ROMs in a temporary resource root')
parser.add_argument('--data-repo',type=Path,required=True);parser.add_argument('--extractor',type=Path,required=True);args=parser.parse_args()
repo=Path(__file__).resolve().parents[2]; data=args.data_repo.resolve();src=repo/'kit-guide/tools'
env=os.environ.copy()
with tempfile.TemporaryDirectory(prefix='ug-e2e-',dir='/tmp') as td:
 p=Path(td);base=p/'UniversalGuide';(base/'tools').mkdir(parents=True);(base/'guides/PaperMarioPAL').mkdir(parents=True);(base/'guides/OcarinaOfTimePAL').mkdir();(base/'settings').mkdir();(base/'progress').mkdir();(base/'settings/paper.ini').write_text('settings');(base/'progress/oot.txt').write_text('progress')
 scripts=p/'scripts';scripts.mkdir()
 for n in ('guide_online.sh','guide_converter_install.sh','guide_port_roots.tsv'):shutil.copy(src/n,scripts/n)
 shutil.copy(args.extractor,scripts/'guide_zip_extract')
 shutil.copytree(data/'packs/paper-mario-pal/standard',base/'guides/PaperMarioPAL/standard')
 c=json.loads((data/'catalog.json').read_text())
 for tool in c['tools']:
  a=data/'dist'/tool['url'].split('/')[-1]; dest=p/a.name;shutil.copy(a,dest);tool['url']=dest.as_uri()
 cat=p/'catalog.json';cat.write_text(json.dumps(c));env['GUIDE_ONLINE_DEMO_CATALOG']=str(cat);env['GUIDE_RESOURCE_ROOT']=str(base)
 for port,sub in [('paper-mario-pal','PaperMarioPAL'),('ocarina-of-time-pal','OcarinaOfTimePAL')]:
  root=base/'guides'/sub;cmd=['sh',str(scripts/'guide_converter_install.sh'),str(root),'ignored','install',port]
  def call(ok=True):
   r=subprocess.run(cmd,env=env,capture_output=True,text=True);assert (r.returncode==0)==ok,(port,r.stdout,r.stderr);return r
  e=next(x for x in c['tools'] if x['port']==port); e['port']='wrong-port';cat.write_text(json.dumps(c));call(False);e['port']=port;url=e['url'];e['url']=(p/'missing.zip').as_uri();cat.write_text(json.dumps(c));call(False);e['url']=url; old=e['sha256'];e['sha256']='0'*64;cat.write_text(json.dumps(c));call(False);e['sha256']=old;cat.write_text(json.dumps(c));call();tool=base/'tools'/sub/('guide-pal-rom-converter' if sub=='PaperMarioPAL' else 'oot-pal-image-converter');assert tool.is_file();original=hashlib.sha256(tool.read_bytes()).hexdigest();cat.unlink();call();assert original==hashlib.sha256(tool.read_bytes()).hexdigest();cat.write_text(json.dumps(c))
  if sub=='PaperMarioPAL': args=[str(tool),'--central',env['MIYOO64_ROM_PAPER_MARIO_PAL']];out=root/'standard/images'
  else: out=p/'oot-images';out.mkdir();args=[str(tool),env['MIYOO64_ROM_OOT_PAL'],str(out)]
  r=subprocess.run(args,env=env,capture_output=True,text=True);assert r.returncode==0,(port,r.returncode,r.stdout,r.stderr)
  images={x.name:hashlib.sha256(x.read_bytes()).hexdigest() for x in out.rglob('*.bmp')};assert images
  r=subprocess.run(args,env=env,capture_output=True,text=True);assert r.returncode in (0,10,11),(port,r.returncode,r.stderr)
  assert images=={x.name:hashlib.sha256(x.read_bytes()).hexdigest() for x in out.rglob('*.bmp')}
  print(port,'download, hash rejection, install, reuse, image generation and reuse OK',len(images),flush=True)
 assert (base/'settings/paper.ini').read_text()=='settings' and (base/'progress/oot.txt').read_text()=='progress'
