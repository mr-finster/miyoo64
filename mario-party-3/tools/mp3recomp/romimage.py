"""romimage.py: the code image the recompiler reads, made from a Mario Party 3 (USA or Europe) ROM (our own analysis).

One stretch of the main segment is stored scrambled and unscrambled by the game itself before its first call (the
reset routine's body: it stops the RCP and restarts the CPU). The routine in front of it: a3 = the stretch's address
(lui/addiu); a key byte = the sum of that address's four bytes; every word of the stretch has its byte 2 lowered and its
byte 3 raised by the key, over two runs (a1 counting to an sltiu bound, then a second address in a2 and a bound in a0).
The image is the ROM with that stretch as the game unscrambles it, so the analysis and N64Recomp see the code the game
runs. It is made from the ROM: it stays in the build tree."""
import struct

from mips import decode

MAIN_VRAM, MAIN_ROM = 0x80000400, 0x1000


def _scan_unscrambler(rom):
    """[(start, length)] of the runs the unscrambling routine fixes, and its key's address; None if not found"""
    end = 0xB0000
    for o in range(MAIN_ROM, end, 4):
        if rom[o:o + 4] != bytes.fromhex("3c01ff00"):
            continue
        if bytes.fromhex("3c0100ff") not in rom[o:o + 32]:
            continue
        pc0 = MAIN_VRAM + o - MAIN_ROM
        ins = [decode(struct.unpack_from(">I", rom, o - 8 + 4 * k)[0], pc0 - 8 + 4 * k) for k in range(64)]
        hi, regs, runs, bound = {}, {}, [], None
        for i in ins:
            if i.op == "lui":
                hi[i.rt] = i.uimm << 16
            elif i.op == "addiu" and i.rs in hi:
                regs[i.rt] = (hi[i.rs] + i.imm) & 0xFFFFFFFF
            elif i.op == "addiu" and i.rs == 0:
                regs[i.rt] = i.imm & 0xFFFFFFFF
            elif i.op == "sltiu" and i.rs == 5:
                bound = i.imm
            elif i.op == "jal" and bound is not None and not runs:
                runs.append((regs[7], bound))
        key_at = regs.get(7)
        # the second run: a2's address, a0's bound (bne a1,a0 loop)
        if 6 in regs and 4 in regs and regs[6] != key_at:
            runs.append((regs[6], regs[4]))
        if key_at and runs:
            return key_at, runs
    return None


def code_image(rom):
    """the ROM (z64) with the scrambled code as the game unscrambles it, and a line saying what was done"""
    found = _scan_unscrambler(rom)
    if not found:
        return bytes(rom), "no scrambled code found"
    key_at, runs = found
    key = sum((key_at >> s) & 0xFF for s in (24, 16, 8, 0)) & 0xFF
    d = bytearray(rom)
    for a, n in runs:
        for x in range(a, a + n, 4):
            o = x - MAIN_VRAM + MAIN_ROM
            d[o + 2] = (d[o + 2] - key) & 0xFF
            d[o + 3] = (d[o + 3] + key) & 0xFF
    return bytes(d), "unscrambled %s (key %02X)" % (", ".join("%08X+%X" % r for r in runs), key)


if __name__ == "__main__":
    import sys
    img, what = code_image(open(sys.argv[1], "rb").read())
    print(what)
    if len(sys.argv) > 2:
        open(sys.argv[2], "wb").write(img)
