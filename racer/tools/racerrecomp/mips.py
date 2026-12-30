"""mips.py: a VR4300 (MIPS III) instruction decoder for the static recompiler.

decode(word, pc) -> Insn with .op (mnemonic), .rs .rt .rd .sa .imm (sign-extended) .uimm .target, .fs .ft .fd .fmt,
.cond for c.cond.fmt. Mnemonics are the assembler's, lower case ("addiu", "c.lt.s", "bc1tl"...). Unknown -> "?".
"""

REGNAMES = ["zero", "at", "v0", "v1", "a0", "a1", "a2", "a3", "t0", "t1", "t2", "t3", "t4", "t5", "t6", "t7",
            "s0", "s1", "s2", "s3", "s4", "s5", "s6", "s7", "t8", "t9", "k0", "k1", "gp", "sp", "fp", "ra"]


class Insn:
    __slots__ = ("word", "pc", "op", "rs", "rt", "rd", "sa", "imm", "uimm", "target", "fs", "ft", "fd", "fmt", "cond",
                 "code")

    def __init__(self, word, pc):
        self.word = word
        self.pc = pc
        self.op = "?"
        self.rs = (word >> 21) & 31
        self.rt = (word >> 16) & 31
        self.rd = (word >> 11) & 31
        self.sa = (word >> 6) & 31
        self.uimm = word & 0xFFFF
        self.imm = self.uimm - 0x10000 if self.uimm & 0x8000 else self.uimm
        self.target = ((pc + 4) & 0xF0000000) | ((word & 0x03FFFFFF) << 2)
        self.fmt = self.rs
        self.ft = self.rt
        self.fs = self.rd
        self.fd = self.sa
        self.cond = word & 15
        self.code = 0

    def branch_target(self):
        return (self.pc + 4 + (self.imm << 2)) & 0xFFFFFFFF

    def __repr__(self):
        return "%08X: %08X %s" % (self.pc, self.word, self.op)


_SPECIAL = {0: "sll", 2: "srl", 3: "sra", 4: "sllv", 6: "srlv", 7: "srav", 8: "jr", 9: "jalr", 12: "syscall",
            13: "break", 15: "sync", 16: "mfhi", 17: "mthi", 18: "mflo", 19: "mtlo", 20: "dsllv", 22: "dsrlv",
            23: "dsrav", 24: "mult", 25: "multu", 26: "div", 27: "divu", 28: "dmult", 29: "dmultu", 30: "ddiv",
            31: "ddivu", 32: "add", 33: "addu", 34: "sub", 35: "subu", 36: "and", 37: "or", 38: "xor", 39: "nor",
            42: "slt", 43: "sltu", 44: "dadd", 45: "daddu", 46: "dsub", 47: "dsubu", 48: "tge", 49: "tgeu",
            50: "tlt", 51: "tltu", 52: "teq", 54: "tne", 56: "dsll", 58: "dsrl", 59: "dsra", 60: "dsll32",
            62: "dsrl32", 63: "dsra32"}
_REGIMM = {0: "bltz", 1: "bgez", 2: "bltzl", 3: "bgezl", 8: "tgei", 9: "tgeiu", 10: "tlti", 11: "tltiu", 12: "teqi",
           14: "tnei", 16: "bltzal", 17: "bgezal", 18: "bltzall", 19: "bgezall"}
_OPS = {2: "j", 3: "jal", 4: "beq", 5: "bne", 6: "blez", 7: "bgtz", 8: "addi", 9: "addiu", 10: "slti", 11: "sltiu",
        12: "andi", 13: "ori", 14: "xori", 15: "lui", 20: "beql", 21: "bnel", 22: "blezl", 23: "bgtzl", 24: "daddi",
        25: "daddiu", 26: "ldl", 27: "ldr", 32: "lb", 33: "lh", 34: "lwl", 35: "lw", 36: "lbu", 37: "lhu", 38: "lwr",
        39: "lwu", 40: "sb", 41: "sh", 42: "swl", 43: "sw", 44: "sdl", 45: "sdr", 46: "swr", 47: "cache", 48: "ll",
        49: "lwc1", 52: "lld", 53: "ldc1", 55: "ld", 56: "sc", 57: "swc1", 60: "scd", 61: "sdc1", 63: "sd"}
_FCONDS = ["f", "un", "eq", "ueq", "olt", "ult", "ole", "ule", "sf", "ngle", "seq", "ngl", "lt", "nge", "le", "ngt"]
_COP1_S = {0: "add", 1: "sub", 2: "mul", 3: "div", 4: "sqrt", 5: "abs", 6: "mov", 7: "neg", 8: "round.l",
           9: "trunc.l", 10: "ceil.l", 11: "floor.l", 12: "round.w", 13: "trunc.w", 14: "ceil.w", 15: "floor.w",
           32: "cvt.s", 33: "cvt.d", 36: "cvt.w", 37: "cvt.l"}


def decode(word, pc):
    i = Insn(word, pc)
    op = word >> 26
    if word == 0:
        i.op = "nop"
    elif op == 0:
        f = word & 63
        i.op = _SPECIAL.get(f, "?")
        if i.op in ("break", "syscall"):
            i.code = (word >> 6) & 0xFFFFF
    elif op == 1:
        i.op = _REGIMM.get(i.rt, "?")
    elif op == 16:  # COP0
        if i.rs == 0:
            i.op = "mfc0"
        elif i.rs == 1:
            i.op = "dmfc0"
        elif i.rs == 4:
            i.op = "mtc0"
        elif i.rs == 5:
            i.op = "dmtc0"
        elif i.rs == 16:
            i.op = {1: "tlbr", 2: "tlbwi", 6: "tlbwr", 8: "tlbp", 24: "eret"}.get(word & 63, "?")
        elif i.rs == 8:
            i.op = "bc0"
    elif op == 17:  # COP1
        rs = i.rs
        if rs == 0:
            i.op = "mfc1"
        elif rs == 1:
            i.op = "dmfc1"
        elif rs == 2:
            i.op = "cfc1"
        elif rs == 4:
            i.op = "mtc1"
        elif rs == 5:
            i.op = "dmtc1"
        elif rs == 6:
            i.op = "ctc1"
        elif rs == 8:
            i.op = {0: "bc1f", 1: "bc1t", 2: "bc1fl", 3: "bc1tl"}.get(i.rt & 3)
        elif rs in (16, 17, 20, 21):
            fmt = {16: "s", 17: "d", 20: "w", 21: "l"}[rs]
            f = word & 63
            if f >= 48:
                i.op = "c.%s.%s" % (_FCONDS[f & 15], fmt)
            elif f in _COP1_S:
                i.op = "%s.%s" % (_COP1_S[f], fmt)
    elif op in (18, 50, 54, 58, 62):
        i.op = "?"
    else:
        i.op = _OPS.get(op, "?")
    return i


BRANCHES = {"beq", "bne", "blez", "bgtz", "bltz", "bgez", "bltzal", "bgezal", "beql", "bnel", "blezl", "bgtzl",
            "bltzl", "bgezl", "bltzall", "bgezall", "bc1f", "bc1t", "bc1fl", "bc1tl"}
LIKELY = {"beql", "bnel", "blezl", "bgtzl", "bltzl", "bgezl", "bltzall", "bgezall", "bc1fl", "bc1tl"}
