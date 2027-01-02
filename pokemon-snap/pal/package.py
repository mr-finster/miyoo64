#!/usr/bin/env python3
"""Gate and package two independent, identical private PAL builds."""
from concurrent.futures import ThreadPoolExecutor
from hashlib import sha1, sha256
import os
from pathlib import Path
import re
import subprocess as sp
import sys
import tempfile
import zipfile

from elftools.elf.elffile import ELFFile

here = Path(__file__).resolve().parent
os.chdir(here.parent)
regions = 'DFIS'
# These are the only inputs outside pokemon-snap. Check them both at packaging
# time and against each build's commit, independently of other games' releases.
shared = ('../kit-i18n', '../mario-party-3/hh/include/ultra',
          '../mario-party-3/hh/recomp', '../mario-party-3/tools/mp3recomp')
expected = {'NPF'+d for d in regions} | {'selector', 'launch.sh', 'config.json', 'icon.png'}
pin = '49e0b808541b180c659584f459e57dbd3d4cb647'
tool = 'ffb39cdad1da5de07eaaa48bd1db4a89a7986771'


def require(ok, message):
    if not ok:
        raise SystemExit('FAIL ' + message)


def git(where, *args):
    return sp.check_output(['git', '-C', where, *args])


def symbol(e, name, size):
    syms = e.get_section_by_name('.symtab').get_symbol_by_name(name)
    require(syms and len(syms) == 1, name)
    s = syms[0]
    section = e.get_section(s['st_shndx'])
    offset = s['st_value'] - section['sh_addr']
    return section.data()[offset:offset+size]


def provenance():
    decomp = Path(os.environ['SNAP_TREE']).resolve()
    recomp = Path(os.environ['N64RECOMP']).resolve()
    require(git(decomp, 'rev-parse', 'HEAD').decode().strip() == pin, 'decomp revision')
    require(git(decomp, 'diff', pin) == Path('decomp.patch').read_bytes(), 'decomp.patch')
    require(git(recomp, 'rev-parse', 'HEAD').decode().strip() == tool and
            not git(recomp, 'diff', tool), 'N64Recomp revision')
    require(not git('.', 'diff', 'HEAD', '--', '.', *shared), 'uncommitted source')
    print('P  verified decomp, patch and recompiler')


def read_build(tree):
    ver = (tree/'version').read_text().strip()
    require(re.fullmatch('[a-f0-9]{7,40}', ver), 'invalid build version')
    require(not git('.', 'diff', ver, '--', 'hh', 'miyoo', 'pal', 'tools',
                    *shared, ':(exclude)pal/*.md'), 'source differs from build ' + ver)
    stage = tree/'stage'
    require({p.name for p in stage.iterdir()} == expected, 'stage allowlist')
    require(all(p.is_file() and not p.is_symlink() for p in stage.iterdir()), 'unexpected file type')
    files = {f: (stage/f).read_bytes() for f in sorted(expected)}
    for f in ('launch.sh', 'config.json', 'icon.png'):
        require(files[f] == ((Path('miyoo') if f == 'icon.png' else here/'app')/f).read_bytes(), f)
    hashes = dict(re.findall(r'\{"(NPF[DFIS])", "[^"]+", "([0-9a-f]{40})"', (here/'profiles.h').read_text()))
    stamps = set()
    for d in regions:
        key = 'NPF'+d
        data = (tree/d/'image.z64').read_bytes()
        require(sha1(data).hexdigest() == hashes[key], key+' ROM')
        with (tree/'build'/d/'snap').open('rb') as f:
            e = ELFFile(f)
            require(symbol(e, 'snap_cartridge', 5) == key.encode()+b'\0', key+' target')
            stamp = symbol(e, 'port_build_stamp', 4)
            require(stamp not in stamps and stamp in files[key], key+' stamp')
            stamps.add(stamp)
        lines = sp.check_output(['strings', '-n', '7', stage/key]).splitlines()
        require(ver.encode() in lines and b'Pokemon Snap PAL 0.1-dev' in lines, key+' version')
        print('V ', key, ver, stamp[::-1].hex())
    with tempfile.TemporaryDirectory() as tmp:
        sp.run(['docker', 'run', '--network', 'none', '--rm', '-u', f'{os.getuid()}:{os.getgid()}',
                '-v', f'{tree}:/tree:ro', '-v', f'{tmp}:/out', '-w', '/tree',
                os.environ.get('IMAGE', 'conker-m53-arm'), 'bash', '-ec',
                's=/opt/miyoomini-toolchain/usr/bin/arm-linux-gnueabihf-strip\n'
                'for d in D F I S; do "$s" -o /out/NPF$d build/$d/snap; done\n'
                '"$s" -o /out/selector selector'], check=True)
        for f in Path(tmp).iterdir():
            require(f.read_bytes() == files[f.name], 'stripped output ' + f.name)
    return files


def scan(tree, files):
    for name, data in files.items():
        require(not re.search(rb'xmpmeta|Photoshop|/Users/|/home/|/root/|/dev/shm/|claude|scratchpad|/tree/|/src/',
                              data, re.I), 'metadata ' + name)
    print('M  no authoring metadata or host paths')
    # One continuous byte stream preserves every window at every offset, including
    # every file boundary. Zero allowance even for executables.
    with tempfile.TemporaryDirectory() as tmp:
        joined = Path(tmp)/'all-shipped-bytes'
        joined.write_bytes(b''.join(files.values()))

        def check(d):
            out = sp.check_output([sys.executable, '-B', 'tools/leak_scan.py',
                                   tree/d/'image.z64', '0', joined], text=True)
            require('3 VPK0 streams:' in out, 'missing decompressed input ' + d)
            print('2  NPF'+d, out.strip(), flush=True)

        with ThreadPoolExecutor(max_workers=2) as pool:
            list(pool.map(check, regions))


def package(a, b, outdir):
    require(a != b, 'two separate builds required')
    provenance()
    files = read_build(a)
    require(files == read_build(b), 'build reproducibility')
    print('3  identical builds and exact stage allowlist', flush=True)
    scan(a, files)
    outdir.mkdir(parents=True, exist_ok=False)
    path = outdir/'PokemonSnapPAL.zip'
    prefix = 'App/PokemonSnapPAL/'
    with tempfile.TemporaryDirectory(dir=outdir) as tmp:
        draft = Path(tmp)/'candidate'
        with zipfile.ZipFile(draft, 'x') as z:
            for name, data in files.items():
                entry = zipfile.ZipInfo(prefix+name, (2000, 1, 1, 0, 0, 0))
                entry.external_attr = (0o100755 if name.startswith('NPF') or name in ('selector','launch.sh')
                                       else 0o100644) << 16
                z.writestr(entry, data, compress_type=zipfile.ZIP_DEFLATED, compresslevel=9)
        with zipfile.ZipFile(draft) as z:
            require(z.namelist() == [prefix+f for f in files], 'archive allowlist')
            require(all(z.read(prefix+f) == files[f] for f in files), 'archive verification')
        draft.rename(path)
    sums = ''.join(f'{sha256(data).hexdigest()}  {prefix}{name}\n' for name, data in files.items())
    sums += f'{sha256(path.read_bytes()).hexdigest()}  {path.name}\n'
    (outdir/'SHA256SUMS').write_text(sums)
    print(sums)


if __name__ == '__main__':
    if len(sys.argv) != 4:
        sys.exit('usage: package.py BUILD1 BUILD2 NEW_OUTPUT_DIR')
    package(*(Path(p).resolve() for p in sys.argv[1:]))
