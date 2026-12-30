"""PAL absolute symbols and asset pass for mm_pack. Run from patched decomp root."""
import struct,re,xml.etree.ElementTree as ET
from pathlib import Path
from collections import Counter
stage=Path('../stage')
raw=Path('../raw')
ref=Path('../reference/xml/MM_PAL_11')
def dma():
 return {n:(int(a,0),int(b,0)) for i,n,a,b in (s.split() for s in (stage/'dma.tsv').read_text().splitlines())}
files=dma()
assert ref.is_dir(), 'PAL XML reference missing'
sym={}
def put(n,v):
 if n in sym and sym[n]!=v:raise ValueError(('conflict',n,hex(v),hex(sym[n])))
 sym[n]=v
bases={}
xml={}
# US decomp names remain valid only for the matching extracted files.
for p in sorted(Path('assets/xml').rglob('*.xml')):
 rel=p.relative_to('assets/xml')
 alt=ref/rel
 if alt.exists() and (p.stem in ('Z2_LOST_WOODS', 'object_gk', 'object_mag', 'object_boss01', 'object_boss02', 'object_boss03', 'object_boss07', 'object_boss_hakugin', 'object_delf', 'object_ikn_demo', 'object_po_composer', 'object_zos') or rel.parts[0] in ('code','overlays','interface','misc')):p=alt
 if (Path("../xml")/rel).exists():p=Path("../xml")/rel
 for f in ET.parse(p).iter('File'):
  name=f.get('Name').split('.')[0]
  if name not in files:continue
  if f.get('Segment'):bases[name]=int(f.get('Segment'))<<24
  xml[name]=f
for n,(a,b) in files.items():
 ov=n.startswith('ovl_')
 for tag,v in [('RomStart',a),('RomEnd',b),('Start',bases.get(n)),('End',bases.get(n,0)+b-a if n in bases else None)]:
  if ov or v!=None:put('_'+n+'Segment'+tag,0 if ov else v)
for n in ('icon_item_static','icon_item_24_static','schedule_dma_static'):
 bases[n]=bases[n+'_yar']
 for tag,v in [('Start',bases[n]),('End',bases[n]+files[n+'_syms'][1]-files[n+'_syms'][0])]:
  put('_'+n+'_symsSegment'+tag,v)
def offsets(n):
 return {el.get('Name'):int(el.get('Offset'),0) for el in xml[n] if el.get('Name') and el.get('Offset')}
for k,v in offsets('link_animetion').items():put(k,0x7000000+v)
# Exact offsets in the PAL option descriptor, independent of XML approximations.
opts=[[int(x,0) for x in l.split()] for l in (stage/'options.tsv').read_text().splitlines()]
correct={}
for i,label in enumerate('Options Sound Targeting Language CheckBrightness DolbySurroundLogo Stereo Mono Headset Surround Switch Hold'.split()):
 for j,lang in enumerate(('ENG','GER','FRA','ESP')):
  correct['gFileSel'+label+lang+'Tex']=opts[i][j]&0xffffff
  correct['gFileSelLanguageSmall'+lang+'Tex']=opts[12+j][0]&0xffffff
for k,v in re.findall(r'^(D_[0-9A-F]{8}) = (0x[0-9A-Fa-f]+);',Path('linker_scripts/final/undefined_syms.ld').read_text(),re.M):
 put(k,int(v,0))
# Statically linked by the US-derived spec even where no PAL DMA file exists.
for name in re.findall(r'name "(ovl_\w+)"',Path('spec/spec').read_text()):
 for t in ('Start','End','RomStart','RomEnd'):put('_'+name+'Segment'+t,0)
for n in ('title_static','parameter_static','daytelop_static','ger_daytelop_static','fra_daytelop_static','esp_daytelop_static'):
 for k,v in offsets(n).items():put(k,bases[n]+correct.get(k,v))
# Layout used by mm_pack.build_one's .seg linker section. ARM GCC emits
# one section per asset. Only absolute 32-bit relocations are expected.
def rows(fmt,d,off,count):
 return struct.iter_unpack(fmt,d[off:off+count*struct.calcsize(fmt)])
def obj(p,base):
 d=p.read_bytes()
 assert d[:6]==b'\x7fELF\1\1' and struct.unpack_from('<H',d,18)[0]==40
 sh=list(rows('<10I',d,struct.unpack_from('<I',d,32)[0],struct.unpack_from('<H',d,48)[0]))
 def section(s):return d[s[4]:s[4]+s[5]]
 pos={};buf=bytearray();relocs=[]
 for i,s in enumerate(sh):
  if s[1]==2:table=s
  if s[2]&2 and s[1] in (1,8):
   buf.extend(bytes(-len(buf)%max(1,s[8])));pos[i]=len(buf)
   buf.extend(section(s) if s[1]==1 else bytes(s[5]))
 strings=section(sh[table[6]])
 vals=[];exports={}
 for idx,val,size,info,other,sec in rows('<IIIBBH',d,table[4],table[5]//16):
  name=strings[idx:strings.index(0,idx)].decode()
  if sec in pos:
   value=base+pos[sec]+val
   if info>>4==1 and name:exports[name]=value
  elif sec==0xfff1:value=val
  else:value=name
  vals.append(value)
 for s in sh:
  if s[1]==9 and s[7] in pos:
   for off,info in rows('<II',d,s[4],s[5]//8):
    assert info&255==2
    relocs.append((pos[s[7]]+off,vals[info>>8]))
 return buf,exports,relocs
def build(initial,target):
 pack=bytearray(Path(initial).read_bytes())
 def replace(n,data):
  a,b=files[n];assert len(data)==b-a
  pack[a:b]=data
 replace('Audiobank',(stage/'bank.native').read_bytes())
 anim=(raw/'link_animetion').read_bytes()
 native=bytearray(anim);native[::2]=anim[1::2];native[1::2]=anim[::2];replace('link_animetion',native)
 jobs={};bad=[];diff=Counter()
 for p in sorted(Path('build/assets-pal').glob('*.o')):
  n=p.stem
  if n in ('title_static','parameter_static','daytelop_static') or n not in bases:continue
  base=bases[n]
  buf,exports,relocs=obj(p,base)
  for k,v in exports.items():put(k,v)
  if n not in files or n.endswith(('_yar','daytelop_static')):continue
  a,b=files[n]
  if len(buf)>b-a:bad.append((n,len(buf),b-a));continue
  for k,v in offsets(n).items():
   if k in exports and exports[k]!=base+v:diff[n]+=1
  jobs[n]=(buf,relocs)
 print('layouts',len(jobs),'size errors',bad[:24],len(bad),'symbol drift',len(diff),diff.most_common(12))
 missing=Counter()
 for n,(buf,relocs) in jobs.items():
  for off,v in relocs:
   if isinstance(v,str):
    if v=='gActorSetupOpaDL':v=0
    elif v not in sym:missing[v]+=1;continue
    else:v=sym[v]
   struct.pack_into('<I',buf,off,(struct.unpack_from('<I',buf,off)[0]+v)&0xffffffff)
  a,b=files[n];pack[a:a+len(buf)]=buf
 print('unresolved',len(missing),missing.most_common(15))
 (stage/'layouts.txt').write_text(str(bad)+'\n'+str(diff)+'\n'+str(missing))
 if bad or missing or diff or len(jobs)!=887:raise ValueError('incomplete PAL layouts')
 (stage/'pal.ld').write_text((stage/'messages.ld').read_text()+(stage/'audio.ld').read_text()+''.join(f'PROVIDE({k} = {v:#x});\n' for k,v in sorted(sym.items()) if re.fullmatch(r'[A-Za-z_]\w*',k)))
 (stage/'converted.txt').write_text('\n'.join(sorted(jobs)))
 Path(target).write_bytes(pack)
