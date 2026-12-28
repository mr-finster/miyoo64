from pathlib import Path
import re,xml.etree.ElementTree as ET
root=Path('private/mm/src/overlays/gamestates/ovl_file_choose')
xml=ET.parse('private/xml/misc/title_static.xml')
tex={t.get('Name'):t for t in xml.iter('Texture')}
names=set()
for file in ('z_file_choose_NES.c','z_file_nameset_NES.c'):
 p=root/file
 s=Path("private/file-select-base",file).read_text()
 names.update(re.findall(r'gFileSel\w+ENGTex',s))
 s=s.replace('TexturePtr sFileSelDayENGTextures[]', '#include "pal_file.h"\nTexturePtr sFileSelDayENGTextures[]').replace('TexturePtr sBackspaceEndTextures[]','#include "pal_file.h"\nTexturePtr sBackspaceEndTextures[]')
 def local(m):
  call,ptr=m.groups()
  if ptr.startswith(('sTitleLabels','sWarningLabels')):call=call.replace('Block(','Block_4b(')
  return call+'pal_file('+ptr+')'
 s=re.sub(r'(gDPLoadTextureBlock(?:_4b)?\(POLY_OPA_DISP\+\+, )((?:sTitleLabels|sWarningLabels|sFileButtonTextures|sActionButtonTextures|D_808147B4|sFileSelDayENGTextures|sBackspaceEndTextures)\[.*?\]|gFileSel(?:Name|OptionsButton|MASKS)ENGTex)',local,s)
 s=re.sub(r'(pal_file\(s(?:TitleLabels|WarningLabels).*?G_IM_FMT_IA, )G_IM_SIZ_8b, ',r'\1',s)
 s=s.replace("sp20C])]", "sp20C]])")
 p.write_text(s)
with open('private/mm/hh/src/pal_file.h','w') as f:
 print('extern int port_pal_language(void);\nstatic TexturePtr pal_file(TexturePtr original) {\n    static const u32 files[][4] = {',file=f)
 for n in sorted(names):
  if n in ['gFileSel'+l+'ENGTex' for l in 'Options Sound Targeting Language CheckBrightness DolbySurroundLogo Stereo Mono Headset Surround Switch Hold'.split()]:continue
  row=[tex.get(n.replace('ENGTex',l+'Tex')) for l in ['ENG','GER','FRA','ESP']]
  if any(t is None for t in row):print('single',n);continue
  if len({(t.get('Width'),t.get('Height'),t.get('Format')) for t in row})!=1:print('dimensions',n)
  print('        {'+', '.join(hex(0x1000000+int(t.get('Offset'),0)) for t in row)+'}, /* '+n+' */',file=f)
 print('    };\n    for (unsigned i=0;i<sizeof(files)/sizeof(files[0]);i++)\n        if ((u32)original==files[i][0]) return (TexturePtr)files[i][port_pal_language()];\n    return original;\n}',file=f)
