from pathlib import Path
import struct
raw=Path('../raw')
code=(raw/'code').read_bytes()
out=Path('build/n64-us/assets/audio')
out.mkdir(parents=True,exist_ok=True)
def write_header(p, data):
 if p.name=='soundfont_sizes.h': data+='#define NUM_SOUNDFONTS 41\n'
 if not p.exists() or p.read_text()!=data:p.write_text(data)
symbols={}
def table(start,name,n):
 assert struct.unpack_from('>H',code,start)[0]==n
 rows=list(struct.iter_unpack('>IIBBHHH',code[start+16:start+16+16*n]))
 for i,(a,size,*_) in enumerate(rows):
  symbols[f'{name}_{i}_Start']=a
  symbols[f'{name}_{i}_Size']=size
 write_header(out/(name.lower()+'_sizes.h'),''.join(f'#define {name}_{i}_SIZE {s}\n' for i,(_,s,*_) in enumerate(rows)))
 return rows
fonts=table(0x132a30,'Soundfont',41)
seq=table(0x132ee0,'Sequence',128)
banks=table(0x1336f0,'SampleBank',3)
for rows,n in [(fonts,'Audiobank'),(banks,'Audiotable'),(seq,'Audioseq')]:
 assert max(a+s for a,s,*_ in rows)==(raw/n).stat().st_size
write_header((out/'samplebank_table.h'),''.join(f'DEFINE_SAMPLE_BANK(SampleBank_{i},{m},{c})\n' if s else f'DEFINE_SAMPLE_BANK_PTR({a},{m},{c})\n' for i,(a,s,m,c,*_) in enumerate(banks)))
write_header((out/'soundfont_table.h'),''.join(f'DEFINE_SOUNDFONT(Soundfont_{i},{m},{c},{b>>8},{b&255},{k>>8},{k&255},{f})\n' for i,(a,s,m,c,b,k,f) in enumerate(fonts)))
t=code[0x132cd0:0x132ee0]
indices=struct.unpack_from('>128H',t)
for i in indices:
 assert 256<=i<len(t) and i+t[i]<len(t) and all(j<len(fonts) for j in t[i+1:i+1+t[i]])
write_header((out/'sequence_font_table.s'),'.section .rodata\n.balign 16\n.global gSequenceFontTable\ngSequenceFontTable:\n.half '+','.join(map(str,indices))+'\n.byte '+','.join(map(str,t[256:]))+'\n')
Path('../stage/audio.ld').write_text(''.join(f'PROVIDE({k} = {v:#x});\n' for k,v in symbols.items()))
data=(raw/'Audiobank').read_bytes()
native=bytearray(data)
samples=0
for index,(start,size,_,_,bank,k,sfx) in enumerate(fonts):
 f=data[start:start+size]
 def word(at):
  return struct.unpack_from('>I',f,at)[0]
 def convert(at,fmt):
  assert 0<=at<=size-struct.calcsize('>'+fmt),(index,at,fmt,size)
  struct.pack_into('<'+fmt,native,start+at,*struct.unpack_from('>'+fmt,f,at))
 def envelope(at):
  if not at:return
  while True:
   convert(at,'hh')
   if struct.unpack_from('>h',f,at)[0]<=0:break
   at+=4
 seen=set()
 def tuned(at):
  global samples
  convert(at,'II')
  pos=word(at)
  if not pos or pos in seen:return
  seen.add(pos);samples+=1
  w=word(pos)
  value=(w>>31)|((w>>28&7)<<1)|((w>>26&3)<<4)|((w>>25&1)<<6)|((w>>24&1)<<7)|((w&0xffffff)<<8)
  struct.pack_into('<I',native,start+pos,value)
  convert(pos+4,'III')
  loop=word(pos+8);book=word(pos+12)
  if loop:
   convert(loop,'4I')
   if word(loop+8):convert(loop+16,'16h')
  if book:
   convert(book,'II')
   convert(book+8,str(word(book)*word(book+4)*8)+'h')
 drums=word(0);fx=word(4)
 convert(0,str(2+(k>>8))+'I')
 for i in range(k>>8):
  inst=word(8+i*4)
  if not inst:continue
  convert(inst+4,'I');envelope(word(inst+4))
  for j in (8,16,24):tuned(inst+j)
 for i in range(k&255):
  convert(drums+4*i,'I');drum=word(drums+4*i)
  if drum:
   tuned(drum+4);convert(drum+12,'I');envelope(word(drum+12))
 for i in range(sfx):tuned(fx+8*i)
print('fonts',len(fonts),'samples',samples,'sequences',len(seq))
Path('../stage/bank.native').write_bytes(native)
