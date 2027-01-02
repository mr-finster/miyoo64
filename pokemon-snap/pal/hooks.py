"""Install PAL device hooks in private N64Recomp output, failing on any layout drift."""
from pathlib import Path
import re
import sys

out = Path(sys.argv[1])
dot = 0x80357b4c if out.name == 'D' else 0x80357b6c
# The audio manager reads AI_LEN_REG directly. The detector updates a buffer
# that SDL has already presented. Mirror its decision on the next present.
changes = {
    0x800216cc: ('lw', 'ctx->r25 = MEM_W(ctx->r24, 0X4);', 'ctx->r25 = osAiGetLength();'),
    0x80021f68: ('lw', 'ctx->r14 = MEM_W(ctx->r24, 0X4);', 'ctx->r14 = osAiGetLength();'),
    dot-0x44: ('beq', 'if (ctx->r7 == 0) {', 'snap_focus_dot(0);\n    if (ctx->r7 == 0) {'),
    dot: ('ori', None, 'snap_focus_dot(1);'),
}
seen = []
for p in (out/'funcs').glob('*.c'):
    s = original = p.read_text()
    for pc, (op, old, new) in changes.items():
        anchor = f'    // 0x{pc:08X}: {op} '
        if anchor not in s:
            continue
        pattern = re.escape(anchor) + r'[^\n]*\n    ' + re.escape(old or '')
        s, n = re.subn(pattern, lambda m: m[0].split('\n')[0] + '\n    ' + new +
                       ('' if old else '\n    '), s)
        if n != 1:
            sys.exit(f'{p}: unexpected instruction at {pc:08X}')
        seen.append(pc)
    if s != original:
        p.write_text('extern unsigned osAiGetLength(void);\nextern void snap_focus_dot(int);\n' + s)
if sorted(seen) != sorted(changes):
    sys.exit(f'Incomplete hooks {seen}')
