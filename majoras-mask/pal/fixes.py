from pathlib import Path
import xml.etree.ElementTree as ET
ref=Path('private/reference/xml/MM_PAL_11')
opts=[[int(x,0) for x in l.split()] for l in Path('private/stage/options.tsv').read_text().splitlines()]
correct={}
for i,label in enumerate('Options Sound Targeting Language CheckBrightness DolbySurroundLogo Stereo Mono Headset Surround Switch Hold'.split()):
 for j,lang in enumerate(('ENG','GER','FRA','ESP')):
  correct['gFileSel'+label+lang+'Tex']=(opts[i][j]&0xffffff,144 if i==2 and j in (1,3) else opts[i][4])
  correct['gFileSelLanguageSmall'+lang+'Tex']=(opts[12+j][0]&0xffffff,48)
for r in ('misc/title_static.xml','interface/parameter_static.xml'):
 tree=ET.parse(ref/r)
 for t in tree.iter('Texture'):
  n=t.get('Name')
  if n in correct:
   offset,w=correct[n]
   t.set('Offset',hex(offset));t.set('Width',str(w))
  if n=='gMagicMeterFillTex':t.set('Height','8')
 p=Path('private/xml')/r;p.parent.mkdir(exist_ok=True,parents=True);tree.write(p)
# PAL boot has a shifted TLUT, followed by its rainbow palette and the font blob.
for r,delta in [('boot/gfxprint.xml',0x1a0),('code/z_map_disp.xml',0x630)]:
 tree=ET.parse(Path('private/mm/assets/xml')/r)
 data=Path('private/raw',tree.find('File').get('Name')).read_bytes()
 for t in tree.iter():
  for k in ('RangeStart','RangeEnd','Offset'):
   if t.get(k):t.set(k,hex(int(t.get(k),0)+delta))
 start=int(tree.find('File').get('RangeStart'),0)
 if r.startswith('boot'):
  assert data[start:start+128]==b''.join((b'\xff\xff' if i&(1<<bit) else bytes(2)) for bit in range(4) for i in range(16))
 else:assert data[start:start+128]==bytes([255])*128
 p=Path('private/xml')/r;p.parent.mkdir(exist_ok=True,parents=True);tree.write(p)
