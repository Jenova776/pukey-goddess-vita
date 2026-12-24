"""PE minimo (x64) para as ferramentas de reflexao: secoes, VA<->offset, leitura de ponteiros e strings."""
import mmap
import struct


class PE:
    def __init__(self, path):
        self.f = open(path, "rb")
        self.b = mmap.mmap(self.f.fileno(), 0, access=mmap.ACCESS_READ)
        b = self.b
        pe = struct.unpack_from("<I", b, 0x3C)[0]
        assert b[pe:pe + 4] == b"PE\0\0"
        nsec = struct.unpack_from("<H", b, pe + 6)[0]
        opt_size = struct.unpack_from("<H", b, pe + 20)[0]
        opt = pe + 24
        assert struct.unpack_from("<H", b, opt)[0] == 0x20B, "so PE32+"
        self.image_base = struct.unpack_from("<Q", b, opt + 24)[0]
        self.sections = []
        so = opt + opt_size
        for i in range(nsec):
            name = b[so:so + 8].rstrip(b"\0").decode()
            vsize, va, rsize, roff = struct.unpack_from("<IIII", b, so + 8)
            self.sections.append((name, self.image_base + va, vsize, roff, rsize))
            so += 40

    def section(self, name):
        for s in self.sections:
            if s[0] == name:
                return s
        return None

    def off(self, va):
        for name, sva, vsize, roff, rsize in self.sections:
            if sva <= va < sva + min(vsize, rsize):
                return roff + (va - sva)
        return None

    def va(self, off):
        for name, sva, vsize, roff, rsize in self.sections:
            if roff <= off < roff + rsize:
                return sva + (off - roff)
        return None

    def u64(self, va):
        o = self.off(va)
        return None if o is None else struct.unpack_from("<Q", self.b, o)[0]

    def cstr(self, va, maxlen=256):
        o = self.off(va)
        if o is None:
            return None
        e = self.b.find(b"\0", o, o + maxlen)
        if e < 0:
            return None
        try:
            return self.b[o:e].decode("utf-8")
        except UnicodeDecodeError:
            return None
