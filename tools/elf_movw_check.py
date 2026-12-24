"""Procura relocacoes R_ARM_THM_MOVW/MOVT (e ABS32) cujo valor final cai fora da secao do simbolo.
O vita-elf-create crasha (0xc0000374) com algumas delas. Uso: python tools/elf_movw_check.py build/pukey_vita"""
import struct
import sys


def main(path):
    d = open(path, 'rb').read()
    (e_shoff,) = struct.unpack_from('<I', d, 0x20)
    e_shentsize, e_shnum, e_shstrndx = struct.unpack_from('<HHH', d, 0x2E)
    secs = []
    for i in range(e_shnum):
        secs.append(struct.unpack_from('<IIIIIIIIII', d, e_shoff + i * e_shentsize))
    shstr = secs[e_shstrndx]

    def nm(off, tab):
        o = tab[4] + off
        return d[o:d.index(b'\0', o)].decode('latin1')

    names = [nm(s[0], shstr) for s in secs]
    symtab = next(i for i, s in enumerate(secs) if s[1] == 2)
    st = secs[symtab]
    strtab = secs[st[6]]
    syms = []
    for k in range(st[5] // 16):
        n, v, sz, info, oth, shndx = struct.unpack_from('<IIIBBH', d, st[4] + k * 16)
        syms.append((nm(n, strtab), v, sz, shndx))
    alloc = [(s[3], s[3] + s[5], names[i]) for i, s in enumerate(secs) if s[2] & 2 and s[3]]

    def sec_of(a):
        for lo, hi, n in alloc:
            if lo <= a < hi:
                return n
        return None

    def thumb_imm16(o):
        h1, h2 = struct.unpack_from('<HH', d, o)
        imm4 = h1 & 0xF
        i = (h1 >> 10) & 1
        imm3 = (h2 >> 12) & 7
        imm8 = h2 & 0xFF
        return (imm4 << 12) | (i << 11) | (imm3 << 8) | imm8

    bad = 0
    for ri, s in enumerate(secs):
        if s[1] != 9:  # SHT_REL
            continue
        tgt = secs[s[7]]
        for k in range(s[5] // 8):
            off, info = struct.unpack_from('<II', d, s[4] + k * 8)
            typ, si = info & 0xFF, info >> 8
            sym = syms[si]
            if sym[3] == 0 or sym[3] >= 0xFF00:
                continue
            fo = tgt[4] + (off - tgt[3])
            if typ == 47:   # MOVW_ABS_NC: confere o par MOVT logo depois
                lo = thumb_imm16(fo)
                # procura o MOVT do mesmo simbolo nas proximas 16 relocacoes
                hi = None
                for j in range(k + 1, min(k + 17, s[5] // 8)):
                    off2, info2 = struct.unpack_from('<II', d, s[4] + j * 8)
                    if info2 >> 8 == si and info2 & 0xFF == 48:
                        hi = thumb_imm16(tgt[4] + (off2 - tgt[3]))
                        break
                if hi is None:
                    continue
                val = (hi << 16) | lo
            elif typ == 2:   # ABS32
                (val,) = struct.unpack_from('<I', d, fo)
            else:
                continue
            want = names[sym[3]]
            got = sec_of(val & ~1)
            if got != want and not (got is None and val == secs[sym[3]][3] + secs[sym[3]][5]):
                bad += 1
                if bad <= 40:
                    print('%08x %s: %s (%s) = %08x -> %s (addend %d)' % (off, 'MOVW' if typ == 47 else 'ABS32', sym[0],
                                                                       want, val, got, val - sym[1]))
    print('suspeitas:', bad)


if __name__ == '__main__':
    main(sys.argv[1])
