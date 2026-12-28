/* Test only (PC): runs the game's own sound program (the task's, as the game loaded it) in a small RSP interpreter on the
 * same command list and the same RAM as the port's C version, and compares the RAM both leave. K64_AUCHECK=1. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static uint8_t D[4096], I[4096], *R; static int32_t r[32]; static int16_t v[32][8]; static int64_t acc[8];
static uint16_t vco_c, vco_z; static uint32_t c0_mem, c0_dram;
static uint8_t rb(uint32_t a) { return R[(a & 0x7FFFFF) ^ 3]; }
static void wb(uint32_t a, uint8_t x) { R[(a & 0x7FFFFF) ^ 3] = x; }
static uint8_t vb(int t, int e) { return e & 1 ? (uint8_t)v[t][e >> 1] : (uint8_t)((uint16_t)v[t][e >> 1] >> 8); }
static void svb(int t, int e, uint8_t x) { uint16_t *p = (uint16_t *)&v[t][e >> 1]; *p = e & 1 ? (*p & 0xFF00) | x : (*p & 0xFF) | x << 8; }
static int16_t cl(int64_t x) { return x > 32767 ? 32767 : x < -32768 ? -32768 : x; }
static int16_t clu(int64_t a) { return a > 0x7FFFFFFFLL ? -1 : a < -0x80000000LL ? 0 : (int16_t)a; }
static int sel(int e, int i) { return e < 2 ? i : e < 4 ? (i & 6) | (e & 1) : e < 8 ? (i & 4) | (e & 3) : e & 7; }
int rspcheck_run(uint8_t *ram, const uint8_t *text, const uint8_t *data, uint32_t list, uint32_t bytes)
{
    uint32_t pc = 0x80, npc = 0x84; long n; R = ram;
    memset(D, 0, 4096); for (n = 0; n < 0xF80; n++) I[0x80 + n] = rb((uint32_t)(uintptr_t)text + n); for (n = 0; n < 0x800; n++) D[n] = rb((uint32_t)(uintptr_t)data + n); memset(r, 0, sizeof(r));
    r[1] = 0xFC0; D[0xFF0] = list >> 24; D[0xFF1] = list >> 16; D[0xFF2] = list >> 8; D[0xFF3] = list;
    D[0xFF4] = bytes >> 24; D[0xFF5] = bytes >> 16; D[0xFF6] = bytes >> 8; D[0xFF7] = bytes;
    for (n = 0; n < 50000000; n++) {
        const uint8_t *p = I + (pc & 0xFFC); const uint32_t w = p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3];
        const int op = w >> 26, rs = w >> 21 & 31, rt = w >> 16 & 31, rd = w >> 11 & 31, sa = w >> 6 & 31, fn = w & 63;
        const int32_t si = (int16_t)w; uint32_t nn = npc + 4, a = r[rs] + si; const uint32_t bt = pc + 4 + si * 4; int i;
#define B(x) D[(x) & 0xFFF]
        switch (op) {
        case 0: switch (fn) {
            case 0: r[rd] = (uint32_t)r[rt] << sa; break; case 2: r[rd] = (uint32_t)r[rt] >> sa; break; case 3: r[rd] = r[rt] >> sa; break;
            case 4: r[rd] = (uint32_t)r[rt] << (r[rs] & 31); break; case 6: r[rd] = (uint32_t)r[rt] >> (r[rs] & 31); break; case 7: r[rd] = r[rt] >> (r[rs] & 31); break;
            case 8: nn = r[rs]; break; case 13: return 0;
            case 32: case 33: r[rd] = r[rs] + r[rt]; break; case 34: case 35: r[rd] = r[rs] - r[rt]; break;
            case 36: r[rd] = r[rs] & r[rt]; break; case 37: r[rd] = r[rs] | r[rt]; break; case 38: r[rd] = r[rs] ^ r[rt]; break;
            default: goto bad; } break;
        case 1: if (rt == 0 ? r[rs] < 0 : r[rs] >= 0) nn = bt; break;
        case 3: r[31] = pc + 8; /* fall through */ case 2: nn = (w & 0x3FF) * 4; break;
        case 4: if (r[rs] == r[rt]) nn = bt; break; case 5: if (r[rs] != r[rt]) nn = bt; break;
        case 6: if (r[rs] <= 0) nn = bt; break; case 7: if (r[rs] > 0) nn = bt; break;
        case 8: case 9: r[rt] = a; break; case 10: r[rt] = r[rs] < si; break;
        case 12: r[rt] = r[rs] & (w & 0xFFFF); break; case 13: r[rt] = r[rs] | (w & 0xFFFF); break; case 14: r[rt] = r[rs] ^ (w & 0xFFFF); break;
        case 15: r[rt] = w << 16; break;
        case 32: r[rt] = (int8_t)B(a); break; case 33: r[rt] = (int16_t)(B(a) << 8 | B(a + 1)); break;
        case 35: r[rt] = B(a) << 24 | B(a + 1) << 16 | B(a + 2) << 8 | B(a + 3); break;
        case 36: r[rt] = B(a); break; case 37: r[rt] = B(a) << 8 | B(a + 1); break;
        case 40: B(a) = r[rt]; break; case 41: B(a) = r[rt] >> 8; B(a + 1) = r[rt]; break;
        case 43: for (i = 0; i < 4; i++) B(a + i) = r[rt] >> (24 - 8 * i); break;
        case 16: if (rs == 0) r[rt] = 0; else {
            if (rd == 0) c0_mem = r[rt] & 0xFF8; else if (rd == 1) c0_dram = r[rt] & 0xFFFFF8;
            else if (rd == 2) { int l = ((r[rt] & 0xFFF) | 7) + 1; for (i = 0; i < l; i++) B(c0_mem + i) = rb(c0_dram + i); }
            else if (rd == 3) { int l = ((r[rt] & 0xFFF) | 7) + 1; for (i = 0; i < l; i++) wb(c0_dram + i, B(c0_mem + i)); } } break;
        case 18:
            if (!(w >> 25 & 1)) { const int e = w >> 7 & 15; if (rs == 0) { r[rt] = (int16_t)(vb(rd, e) << 8 | vb(rd, (e + 1) & 15)); break; } if (rs != 4) goto bad; svb(rd, e, r[rt] >> 8); if (e < 15) svb(rd, e + 1, r[rt]); }
            else { const int e = rs & 15; int16_t s[8], t[8], o[8]; const int id = sa;
                for (i = 0; i < 8; i++) { s[i] = v[rd][i]; t[i] = v[rt][sel(e, i)]; }
                for (i = 0; i < 8; i++) { const int64_t S_ = s[i], T = t[i], SU = (uint16_t)s[i], TU = (uint16_t)t[i]; int64_t A = acc[i];
                    switch (fn) {
                    case 0: A = S_ * T * 2 + 0x8000; o[i] = cl(A >> 16); break; case 8: A += S_ * T * 2; o[i] = cl(A >> 16); break;
                    case 4: A = SU * TU >> 16; o[i] = clu(A); break; case 5: A = S_ * TU; o[i] = cl(A >> 16); break;
                    case 6: A = SU * T; o[i] = clu(A); break; case 7: A = S_ * T * 65536; o[i] = cl(A >> 16); break;
                    case 12: A += SU * TU >> 16; o[i] = clu(A); break; case 13: A += S_ * TU; o[i] = cl(A >> 16); break;
                    case 14: A += SU * T; o[i] = clu(A); break; case 15: A += S_ * T * 65536; o[i] = cl(A >> 16); break;
                    case 16: { int x = s[i] + t[i] + (vco_c >> i & 1); o[i] = cl(x); A = (A & ~0xFFFFLL) | (uint16_t)x; break; }
                    case 17: { int x = s[i] - t[i] - (vco_c >> i & 1); o[i] = cl(x); A = (A & ~0xFFFFLL) | (uint16_t)x; break; }
                    case 20: { uint32_t x = SU + TU; o[i] = x; A = (A & ~0xFFFFLL) | (x & 0xFFFF); vco_z = (vco_z & ~(1 << i)) | (x >> 16) << i; break; }
                    case 29: o[i] = e == 8 ? A >> 32 : e == 9 ? A >> 16 : A; break;
                    case 32: o[i] = s[i] < t[i] ? s[i] : t[i]; goto lg; case 35: o[i] = s[i] >= t[i] ? s[i] : t[i]; goto lg; /* vlt, vge (no vsubc here) */
                    case 40: o[i] = s[i] & t[i]; goto lg; case 42: o[i] = s[i] | t[i]; goto lg; case 44: o[i] = s[i] ^ t[i];
                    lg: A = (A & ~0xFFFFLL) | (uint16_t)o[i]; break;
                    default: goto bad; }
                    acc[i] = A << 16 >> 16; }
                if (fn == 16 || fn == 17 || fn == 32 || fn == 35) vco_c = 0; if (fn == 20) vco_c = vco_z;
                memcpy(v[id], o, 16); }
            break;
        case 50: case 58: { const int e = w >> 7 & 15; int off = (int)(w << 25) >> 25, ty = rd; uint32_t b;
            if (ty <= 3) { b = r[rs] + (off << ty); for (i = 0; i < 1 << ty; i++) if (op == 50) { if (e + i < 16) svb(rt, e + i, B(b + i)); } else B(b + i) = vb(rt, (e + i) & 15); }
            else if (ty == 4) { b = r[rs] + (off << 4); for (i = 0; (b + i) % 16 >= (b % 16) && i < 16 - (int)(b & 15); i++) if (op == 50) { if (e + i < 16) svb(rt, e + i, B(b + i)); } else B(b + i) = vb(rt, (e + i) & 15); }
            else if (ty == 5 && op == 50) { b = r[rs] + (off << 4); const int k = b & 15; for (i = 0; i < k; i++) svb(rt, 16 - k + i, B((b & ~15) + i)); }
            else if (ty == 6 && op == 50) { b = r[rs] + (off << 3); for (i = 0; i < 8; i++) v[rt][i] = B(b + i) << 8; }
            else goto bad; break; }
        default: goto bad;
        }
        r[0] = 0; pc = npc; npc = nn & 0xFFF; continue;
    bad: printf("rspcheck: opcode %08x at %03x\n", w, pc); return -1;
    }
    return -2;
}
/* 1: checked (and the list run) */
int rspcheck(const uint32_t *cmd, int count, uint32_t text, uint32_t data, void (*run)(const uint32_t *, int))
{
    static uint8_t *a; static uint32_t tot, lists, bad, worst; uint32_t i, first = 0, diff = 0; static uint32_t ops[32];
    uint8_t *ram = (uint8_t *)0x80000000u; static int on = -1;
    static struct { uint32_t at, n; uint8_t port[80], rsp[80]; } st[512]; static uint32_t nst;
    if (on < 0) on = getenv("K64_AUCHECK") != NULL;
    if (!on || cmd == NULL || count <= 0) return 0;
    if (a == NULL) a = malloc(8 << 20);
    memcpy(a, ram, 8 << 20);
    /* the decoder's, resampler's and mixer's saved states: each side has its own layout, so the RSP reads back its own */
    for (i = 0; i < nst; i++) if (!memcmp(ram + st[i].at, st[i].port, st[i].n)) memcpy(a + st[i].at, st[i].rsp, st[i].n); else st[i--] = st[--nst];
    i = rspcheck_run(a, (const uint8_t *)(uintptr_t)text, (const uint8_t *)(uintptr_t)data, (uint32_t)(uintptr_t)cmd, count * 8);
    if (i) { printf("rspcheck rc %d (text %08X data %08X)\n", (int)i, text, data); on = 0; return 0; }
    for (i = 0; (int)i < count; i++) ops[cmd[2 * i] >> 24 & 31]++;
    run(cmd, count);
    for (i = 0; (int)i < count; i++) {
        const uint32_t op = cmd[2 * i] >> 24, at = (op == 3 ? cmd[2 * i + 1] : cmd[2 * i]) & 0x7FFFFF, n = op == 3 ? 80 : 32; uint32_t k;
        if (op != 1 && op != 3 && op != 5) continue;
        for (k = 0; k < nst && st[k].at != at; k++) ;
        if (k == nst) { if (nst == 512) continue; nst++; st[k].at = at; }
        st[k].n = n; memcpy(st[k].port, ram + at, n); memcpy(st[k].rsp, a + at, n);
    }
    for (i = 0; i < nst; i++) memcpy(a + st[i].at, ram + st[i].at, st[i].n); /* not compared */
    for (i = 0; i < 4 << 20; i += 2) if (*(uint16_t *)(a + i) != *(uint16_t *)(ram + i)) { int d = abs(*(int16_t *)(a + i) - *(int16_t *)(ram + i)); if (!diff++) first = i; if ((uint32_t)d > worst) worst = d; }
    lists++; if (diff) { bad++; tot += diff; if (bad < 20) printf("rspcheck list %u: %u halfwords differ, first %08X\n", lists, diff, 0x80000000u + (first ^ 2)); }
    if (lists % 500 == 0) { printf("rspcheck: %u lists, %u differ, %u halfwords, largest %u; ops", lists, bad, tot, worst); for (i = 0; i < 32; i++) if (ops[i]) printf(" %02X:%u", i, ops[i]); printf("\n"); }
    return 1;
}
