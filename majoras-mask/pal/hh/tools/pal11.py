"""Partial pack: convert native structures and display lists, preserving BE texture data."""
from pathlib import Path
import hashlib, struct, xml.etree.ElementTree as ET
from mm_recipes import decompressed_image, yaz0


def convert_display_lists(image, pack, start, end, layout):
    assets = sorted(
        (int(asset.get('Offset'), 0), asset.tag, asset.get('Name'))
        for asset in layout
        if asset.get('Offset')
    )
    converted = 0
    for (offset, tag, name), (limit, _, _) in zip(assets, assets[1:] + [(end - start, '', '')]):
        if tag != 'DList':
            continue
        if offset % 8 or not offset < limit <= end - start:
            raise ValueError(f'Invalid display list bounds for {name}: {offset:#x}..{limit:#x}')
        for addr in range(start + offset, start + limit - 7, 8):
            w0, w1 = struct.unpack_from('>II', image, addr)
            struct.pack_into('<II', pack, addr, w0, w1)
            if w0 >> 24 == 0xDF:  # F3DEX2 G_ENDDL
                converted += 1
                break
        else:
            raise ValueError(f'Display list {name} has no G_ENDDL within its asset bounds')
    return converted


def build(source, reference, output):
    ref, out = Path(reference), Path(output)
    rom = Path(source).read_bytes()
    if hashlib.sha1(rom).hexdigest() != 'bb4e4757d10727c7584c59c1f2e5f44196e9c293':
        raise ValueError('requires NZSP Rev 1 z64')
    image,n,last = decompressed_image(rom,0x1a8d0,0x304f040)
    assert hashlib.sha256(image).hexdigest()=='6e05b8f7f882b5887c7cca7cd8282b2259ca96d4680c9b8c20353fdbbe1b9244'
    names=(ref/'extractor/filelists/mm_pal.txt').read_text().splitlines()
    assert n==len(names)==len(set(names))==1573
    files={name:struct.unpack_from('>4I',rom,0x1a8d0+i*16) for i,name in enumerate(names)}
    pack=bytearray(image)
    code=image[files['code'][0]:files['code'][1]]
    overlays={}
    for name,(a,b,ps,pe) in files.items():
        if not name.startswith('ovl_') or ps==0xffffffff: continue
        key=struct.pack('>II',a,b)
        idx=code.find(key)
        if idx<0 or idx%4 or code.count(key)!=1: continue
        # TransitionOverlay puts VRAM before RomFile, unlike ActorOverlay.
        pos=idx-8 if name.startswith('ovl_fbdemo_') else idx+8
        lo,hi=struct.unpack_from('>II',code,pos)
        if not 0x80800000<=lo<hi<0x81000000: continue
        overlays[name]=(idx,lo,hi)
    assert overlays['ovl_file_choose'][1]==0x80804030
    print('unique overlay descriptors',len(overlays))
    assert len(overlays)==sum(k.startswith('ovl_') for k in files)
    vertices=0
    # The PAL overlay contains authoritative segment 1 addresses. Several XML
    # entries point into the preceding texture, so read the runtime rows.
    base=files['ovl_file_choose'][0]+0x11e08
    title=files['title_static']
    title_layout = ET.parse(ref / 'xml/MM_PAL_11/misc/title_static.xml').find('File')
    # This mixed segment does not go through pal_link's native object linker.
    # Convert the F3DEX2 command words while leaving the texture bytes in N64 order.
    display_lists = convert_display_lists(image, pack, title[0], title[1], title_layout)
    if display_lists != 3:
        raise ValueError(f'Expected three PAL title_static display lists, got {display_lists}')
    print(f'title_static: {display_lists} display lists converted to native words')
    options=[]
    for i in range(16):
        addr=base+min(i,12)*20+max(i-12,0)*8
        fmt='4IHH' if i<12 else 'IHH'
        row=struct.unpack_from('>'+fmt,image,addr)
        w,h=row[-2:]
        assert w in (48,64,128) and h==(17 if i==5 else 16)
        for ptr in row[:-2]:
            assert ptr>>24==1 and (ptr&0xffffff)+w*h//(1 if i==5 else 2)<=title[1]-title[0]
        struct.pack_into('<'+fmt,pack,addr,*row)
        options.append(row)
    rows=[]
    for i,lang in enumerate(('eng','ger','fra','esp')):
        bank='message_data_static'+('_'+lang if i else '')
        table='code_'+lang
        assert names[40+i]==bank and names[45+i]==table
        a,b,*_=files[bank]
        c,d,*_=files[table]
        entries=list(struct.iter_unpack('>HBBI',image[c:d]))
        assert entries[-1][0]==65535 and entries[-2][0]==65533
        for j,(key,typ,pad,ptr) in enumerate(entries):
            assert 0x7000000<=ptr<=0x7000000+b-a
            struct.pack_into('<HBBI',pack,c+j*8,key,typ,pad,ptr)
        rows.append('{%#x,%#x,%d,%#x},'%(a,c,len(entries),b-a))
    # Keep offsets local to their source file. Do not equate archive offsets with VROM.
    symbols=[]; rejected=[]; mapped=set()
    archives={}
    for name in names[17:29]+[names[30]]:
        a,b,*_=files[name]
        data=image[a:b]
        head=struct.unpack_from('>I',data)[0]
        ends=struct.unpack_from('>'+str(head//4-1)+'I',data,4)
        offsets=[0,*ends]
        assert offsets==sorted(offsets) and head+ends[-1]<=len(data)
        archives[name]=sum(len(yaz0(data[head+i:head+j])) for i,j in zip(offsets,ends))
    print("YAR sizes",archives)
    for path in sorted((ref/'xml/MM_PAL_11').rglob('*.xml')):
        for f in ET.parse(path).iter('File'):
            name=f.get('Name')
            if name not in files: continue
            mapped.add(name)
            a,b,ps,pe=files[name]
            if ps==0xffffffff: continue
            for el in f:
                if not el.get('Offset') or not el.get('Name'): continue
                off=int(el.get('Offset'),0)
                size=1
                if name=='ovl_file_choose' and el.tag=='Array' and el.find('Vtx') is not None:
                    size=16*int(el.get('Count'))
                    assert off+size<=b-a
                    for addr in range(a+off,a+off+size,16):
                        v=struct.unpack_from('>hhhHhh4B',image,addr)
                        assert v[2]==0 and v[3]==0 and abs(v[0])<320 and abs(v[1])<240
                        struct.pack_into('<hhhHhh4B',pack,addr,*v)
                        vertices+=1
                if el.tag=='Texture' and all(el.get(x) for x in ('Width','Height','Format')):
                    import re
                    bits=re.search(r'(32|16|8|4)$',el.get('Format'))
                    if bits: size=(int(el.get('Width'),0)*int(el.get('Height'),0)*int(bits[0])+7)//8
                row=f"{name}\t{el.get('Name')}\t{el.tag}\t{f.get('Segment','-')}\t{off:#x}\t{hex(a+off) if name not in archives else '-'}"
                (symbols if off+size<=archives.get(name,b-a) else rejected).append(row)
    for name in names[33:37]+[names[39]]:
        assert name in mapped and not any(s.startswith(name+'\t') for s in rejected)
    print('XML files matched',len(mapped),'offsets in range',len(symbols),'excluded',len(rejected))
    assert vertices==88 and not rejected
    out.mkdir(exist_ok=True)
    (out/'raw').mkdir(exist_ok=True)
    for name in ('nintendo_rogo_static','object_mag','link_animetion','code','title_static','parameter_static','gameplay_keep','ovl_file_choose'):
        a,b,*_=files[name]
        (out/'raw'/name).write_bytes(image[a:b])
    (out/'overlays.tsv').write_text(''.join(f'{name}\t{idx:#x}\t{lo:#x}\t{hi:#x}\n' for name,(idx,lo,hi) in overlays.items()))
    # Matching IDs for decomp declarations and absolute segment aliases.
    # These headers describe tables only, never compile as message payloads.
    text=out/'text'
    text.mkdir(exist_ok=True)
    links=[]
    for suffix,base,limit in [('',files['code_eng'][0],4590),('_staff',files['code'][0]+0x122078,46)]:
        defs=[]
        for j in range(limit):
            key,typ,pad,ptr=struct.unpack_from('>HBBI',image,base+j*8)
            if key==0xffff: break
            assert ptr>>24==7
            label=f'0x{key:04X}'
            links.append(f'PROVIDE(_message_{label}{suffix} = {ptr:#x});')
            if suffix or key<0xfffc:
                defs.append(f'DEFINE_MESSAGE({label}, {typ>>4}, {typ&15}, PAL_TABLE_ONLY)')
        assert key==0xffff
        header=text/('message_data'+suffix+'.h')
        body='\n'.join(defs)+'\n'
        if not header.exists() or header.read_text()!=body: header.write_text(body)
    (out/'messages.ld').write_text('\n'.join(links)+'\n')
    (out/'options.tsv').write_text(''.join('\t'.join(map(hex,r))+'\n' for r in options))
    (out/'dma.tsv').write_text(''.join(f'{i}\t{k}\t{a:#x}\t{b:#x}\n' for i,(k,(a,b,_,_)) in enumerate(files.items())))
    (out/'symbols.tsv').write_text('\n'.join(symbols))
    (out/'excluded.tsv').write_text('\n'.join(rejected))
    (out/'banks.inc').write_text('\n'.join(rows)+'\n')
    (out/'text-stage.bin').write_bytes(pack)
