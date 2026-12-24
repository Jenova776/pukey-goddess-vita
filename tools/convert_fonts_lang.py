"""Fontes dos idiomas que o Oswald/NotoSerif nao cobrem (ja, zh-Hans, zh-Hant, ko, th) e nomes dos idiomas do menu:
subconjuntos so com os caracteres usados nas tabelas de texto do jogo, repartidos pelas sub-fontes por cultura dos
CompositeFont Font_Main e Font_Heading (lidos dos .uasset). Saida local, nunca redistribuir.

Uso: python tools/convert_fonts_lang.py <pasta Paks> [saida = data_out/Font]   (precisa de build_pc/pak_test e ios_test)
Gera <saida>/Lang/<cultura>.txt (linhas "main <face>" / "head <face>", na ordem de procura) + os .ufont, "names.txt" (so
os nomes dos idiomas, para os outros idiomas) e "th.words" (palavras, da ICU: icu.dll do Windows).

Regra da UE (FCompositeFontCache): sub-fonte com a cultura atual cuja faixa contem o caractere; senao sub-fonte sem
cultura; senao a face padrao. Se essa face nao tem o glifo: FallbackTypeface (SC, depois JA/JP).

Tailandes: o Slate usa o HarfBuzz; aqui os glifos alternativos (GSUB .small/.narrow e sara am com tom) entram no subconjunto
em codigos de uso privado, ja deslocados para a posicao que o GPOS da (mediana sobre os grupos usados nos textos):
  U+F700 + (cp - 0E00) = sobre consoante de haste alta;  +80 = sobre vogal alta;  +100 = os dois;  +180 = antes de sara am.
Quem escolhe no desenho e pk_thai_shape (src/core/pk_glyph.c)."""
import ctypes
import io
import os
import re
import statistics
import struct
import subprocess
import sys

HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path[:0] = [os.path.join(HERE, "tools"), os.path.join(HERE, ".pylib")]
import pk_paths  # noqa: E402
import text_inspect  # noqa: E402
import uprops  # noqa: E402
from fontTools import subset  # noqa: E402
from fontTools.pens.ttGlyphPen import TTGlyphPen  # noqa: E402
from fontTools.pens.transformPen import TransformPen  # noqa: E402
from fontTools.ttLib import TTFont  # noqa: E402

FONT_DIR = "PUKEY_GODDESS_SHOT_TRICK/Content/Bacchus/Gameplay/Font/"
TEXT_DIR = "PUKEY_GODDESS_SHOT_TRICK/Content/Bacchus/Text/"
LANGS = ["ja", "zh-Hans", "zh-Hant", "ko", "th"]
TALL = "\u0e1b\u0e1d\u0e1f"                       # po pla, fo fa, fo fan
UPPER = "\u0e31\u0e34\u0e35\u0e36\u0e37\u0e47\u0e4d"
TONES = "\u0e48\u0e49\u0e4a\u0e4b\u0e4c\u0e4d\u0e4e"
MSYS = (pk_paths.find_msys2() or "") + "/ucrt64/bin"   # libharfbuzz-0.dll (pacote mingw-w64-ucrt-x86_64-harfbuzz)
WORK = os.path.join(pk_paths.work_dir(), "fonts")


def dump(tool, container, entry, name):
    dst = os.path.join(WORK, name)
    if not os.path.exists(dst):
        subprocess.run([os.path.join(HERE, "build_pc", tool + ".exe"), container, "dump", entry, dst], check=True,
                       stdout=subprocess.DEVNULL)
    return dst


def composite(path):
    b = open(path, "rb").read()
    z, p = uprops.Zen(b), uprops.Props()
    e = z.exports[0]
    s = z.header_size + e["serial_off"]
    v = p.read_struct_props(uprops.Reader(b, s, s + e["serial_size"], z), uprops.class_of(p, z, e), False)["CompositeFont"]

    def faces(tf):
        return [uprops.resolve(p, z, x["Font"][1])[1].split("/Gameplay/Font/")[-1] for x in tf["Fonts"]]
    subs = [(s.get("Cultures") or "", [(q["LowerBound"].get("Value", 0), q["UpperBound"].get("Value", 0))
                                       for q in s["CharacterRanges"]], faces(s["Typeface"])[0]) for s in v["SubTypefaces"]]
    return faces(v["DefaultTypeface"])[0], subs, faces(v["FallbackTypeface"]["Typeface"])


class Hb:
    class GI(ctypes.Structure):
        _fields_ = [(n, ctypes.c_uint32) for n in ("cp", "mask", "cl", "a", "b")]

    class GP(ctypes.Structure):
        _fields_ = [(n, ctypes.c_int32) for n in ("xa", "ya", "xo", "yo", "v")]

    def __init__(self, data):
        os.add_dll_directory(MSYS)
        h = self.h = ctypes.CDLL(MSYS + "/libharfbuzz-0.dll")
        for n in ("hb_blob_create", "hb_face_create", "hb_font_create", "hb_buffer_create"):
            getattr(h, n).restype = ctypes.c_void_p
        h.hb_buffer_get_glyph_infos.restype = ctypes.POINTER(self.GI)
        h.hb_buffer_get_glyph_positions.restype = ctypes.POINTER(self.GP)
        self.data = data
        blob = ctypes.c_void_p(h.hb_blob_create(data, len(data), 0, None, None))
        self.f = ctypes.c_void_p(h.hb_font_create(ctypes.c_void_p(h.hb_face_create(blob, 0))))

    def shape(self, t):
        h, u, n = self.h, t.encode(), ctypes.c_uint32()
        b = ctypes.c_void_p(h.hb_buffer_create())
        h.hb_buffer_add_utf8(b, u, len(u), 0, len(u))
        h.hb_buffer_guess_segment_properties(b)
        h.hb_shape(self.f, b, None, 0)
        i, p = h.hb_buffer_get_glyph_infos(b, ctypes.byref(n)), h.hb_buffer_get_glyph_positions(b, ctypes.byref(n))
        r = [(i[k].cp, p[k].xa, p[k].xo, p[k].yo) for k in range(n.value)]
        h.hb_buffer_destroy(b)
        return r


def thai_variants(font, data, text):
    """[(codigo privado, glifo, dx, dy)] a partir do que o HarfBuzz faz com cada grupo usado."""
    hb, order, cmap, hmtx = Hb(data), font.getGlyphOrder(), font.getBestCmap(), font["hmtx"]
    found = {}
    for c in set(re.findall("[\u0e01-\u0e2e][\u0e31-\u0e3a\u0e47-\u0e4e]*", text)):
        nom, got = [cmap[ord(x)] for x in c], hb.shape(c)
        got = [(order[g], xa, xo, yo) for g, xa, xo, yo in got]
        base_adv = hmtx[nom[0]][0]
        tall = c[0] in TALL
        if c[-1] == "\u0e33":
            if len(c) == 3:
                g, _, xo, yo = got[1]
                pen = got[0][1]
                found.setdefault(0xF880 + ord(c[1]) - 0xE00, []).append((g, pen + xo - base_adv, yo))
            continue
        if len(got) != len(nom):
            continue
        pen = 0
        for k, (g, xa, xo, yo) in enumerate(got):
            if k and g != nom[k]:
                up = k > 1 and c[k - 1] in UPPER
                code = 0xF700 + (0x80 if up else 0) + (0x80 if up and tall else 0) + ord(c[k]) - 0xE00
                found.setdefault(code, []).append((g, pen + xo - base_adv, yo))
            pen += xa
    out = []
    for code, v in sorted(found.items()):
        g = statistics.mode(x[0] for x in v)
        v = [x for x in v if x[0] == g]
        out.append((code, g, round(statistics.median(x[1] for x in v)), round(statistics.median(x[2] for x in v))))
    return out


def make_subset(src, cps, dst, thai_text=None):
    b = open(src, "rb").read()
    data = b[4:4 + struct.unpack_from("<I", b)[0]]
    font = TTFont(io.BytesIO(data), recalcTimestamp=False)
    extra = thai_variants(font, data, thai_text) if thai_text else []
    if extra:
        gs, order = font.getGlyphSet(), font.getGlyphOrder()
        for code, g, dx, dy in extra:
            pen = TTGlyphPen(None)
            rec = TransformPen(pen, (1, 0, 0, 1, dx, dy))
            from fontTools.pens.recordingPen import DecomposingRecordingPen
            d = DecomposingRecordingPen(gs)
            gs[g].draw(d)
            d.replay(rec)
            name = f"pk{code:04X}"
            glyph = pen.glyph()
            font["glyf"][name] = glyph
            glyph.recalcBounds(font["glyf"])
            font["hmtx"][name] = (0, getattr(glyph, "xMin", 0) or 0)
            for t in font["cmap"].tables:
                if t.isUnicode():
                    t.cmap[code] = name
        font.setGlyphOrder(font.getGlyphOrder())
        cps = set(cps) | {e[0] for e in extra}
    opt = subset.Options()
    opt.layout_features = []
    opt.drop_tables += ["GPOS", "GSUB", "GDEF", "BASE", "vhea", "vmtx", "VORG", "STAT", "DSIG", "meta", "name"]
    opt.hinting = False
    opt.notdef_outline = True
    opt.glyph_names = False
    opt.recommended_glyphs = False
    if extra:
        buf = io.BytesIO()
        font.save(buf)
        font = TTFont(io.BytesIO(buf.getvalue()), recalcTimestamp=False)
    sub = subset.Subsetter(opt)
    sub.populate(unicodes=sorted(cps))
    sub.subset(font)
    out = io.BytesIO()
    font.save(out)
    out = out.getvalue()
    with open(dst, "xb" if not os.environ.get("PK_OVERWRITE") else "wb") as f:   # nunca por cima de um arquivo que ja existe
        f.write(struct.pack("<I", len(out)) + out)
    return len(out)


def icu_segments(text, loc):
    icu = ctypes.WinDLL("icu.dll")
    icu.ubrk_open.restype = ctypes.c_void_p
    u = ctypes.create_unicode_buffer(text)
    n = len(text.encode("utf-16-le")) // 2
    err = ctypes.c_int(0)
    it = ctypes.c_void_p(icu.ubrk_open(2, loc.encode(), u, n, ctypes.byref(err)))
    if err.value > 0:
        raise OSError(f"ubrk_open {err.value}")
    a, raw, r = 0, text.encode("utf-16-le"), []
    icu.ubrk_first(it)
    while True:
        b = icu.ubrk_next(it)
        if b < 0:
            break
        r.append(raw[2 * a:2 * b].decode("utf-16-le"))
        a = b
    icu.ubrk_close(it)
    return r


def text_files(paks, _cache={}):
    """Tabelas de texto do jogo, extraidas do .utoc na 1a vez."""
    if not _cache:
        utoc = f"{paks}/{pk_paths.NAME}-Windows.utoc"
        r = subprocess.run([os.path.join(HERE, "build_pc", "ios_test.exe"), utoc, "list", TEXT_DIR + "DA_LocalizeTextData_"],
                           capture_output=True, text=True, errors="replace")
        for m in sorted(set(re.findall(r"DA_LocalizeTextData_\w+\.uasset", r.stdout + r.stderr))):
            _cache[m] = dump("ios_test", utoc, TEXT_DIR + m, m)
        if not _cache:
            sys.exit("[ERROR] text tables not found in the .utoc")
    return [_cache[k] for k in sorted(_cache)]


def texts(paks, lang):
    out = []
    for f in text_files(paks):
        _, langs, entries, _, _ = text_inspect.parse(open(f, "rb").read())
        i = [x.lower() for x in langs].index(lang.lower())
        out += [(k, t[i]) for k, t in entries]
    return out


def main():
    paks = sys.argv[1]
    out = os.path.join(sys.argv[2] if len(sys.argv) > 2 else os.path.join(HERE, "data_out", "Font"), "Lang")
    os.makedirs(WORK, exist_ok=True)
    os.makedirs(out, exist_ok=True)
    pak, utoc = paks + "/PUKEY_GODDESS_SHOT_TRICK-Windows.pak", paks + "/PUKEY_GODDESS_SHOT_TRICK-Windows.utoc"
    comp = {r: composite(dump("ios_test", utoc, FONT_DIR + f"Composite/Font_{n}.uasset", f"Font_{n}.uasset"))
            for r, n in (("main", "Main"), ("head", "Heading"))}
    cmaps = {}

    def cmap(face):
        if face not in cmaps:
            p = dump("pak_test", pak, FONT_DIR + face + ".ufont", os.path.basename(face) + ".ufont")
            b = open(p, "rb").read()
            cmaps[face] = set(TTFont(io.BytesIO(b[4:]), lazy=True).getBestCmap())
        return cmaps[face]

    def resolve(role, cp, culture):
        default, subs, fallback = comp[role]
        first = default
        for want in (culture, ""):
            hit = [f for c, rs, f in subs if c == want and any(a <= cp <= b for a, b in rs)]
            if hit:
                first = hit[0]
                break
        for f in [first] + fallback:
            if cp in cmap(f):
                return f
        return None

    names = {k: t for k, t in texts(paks, "en") if k.startswith("SYS_05BTN_LNG_")}
    # cada idioma aparece na propria escrita em todas as tabelas
    name_chars = {ord(c) for lang in LANGS + ["en", "pt-BR"] for k, t in texts(paks, lang) if k in names for c in t}
    for lang in LANGS + ["names"]:
        tx = "" if lang == "names" else "\n".join(t for _, t in texts(paks, lang))
        cps = {ord(c) for c in tx if c not in "\r\n"} | name_chars
        if lang != "names":
            cps |= {0xFF1F, 0x2026} | set(range(0x30, 0x3A))   # textos montados pelo codigo
        lines, total = [], 0
        for role in ("main", "head"):
            by = {}
            for cp in cps:
                f = resolve(role, cp, "" if lang == "names" else lang)
                if f is None:
                    if lang != "names":
                        print(f"  {lang}/{role}: U+{cp:04X} {chr(cp)!r} has no face")
                elif f != comp[role][0]:
                    by.setdefault(f, set()).add(cp)
            for f, s in sorted(by.items(), key=lambda x: -len(x[1])):
                if os.path.basename(f) in ("NotoSansSymbols",):
                    continue   # ja esta entre as faces basicas
                name = f"{lang}-{role}-{os.path.basename(f)}"
                size = make_subset(dump("pak_test", pak, FONT_DIR + f + ".ufont", os.path.basename(f) + ".ufont"), s,
                                   os.path.join(out, name + ".ufont"), tx if "Thai" in f and tx else None)
                lines.append(f"{role} Lang/{name}\n")
                total += size
                print(f"  {name}: {len(s)} characters, {size} B")
        with open(os.path.join(out, lang + ".txt"), "w", newline="") as f:
            f.writelines(lines)
        print(f"{lang}: {len(cps)} characters, {total} B")
    words = set()
    for _, t in texts(paks, "th"):
        for seg in icu_segments(t, "th"):
            m = re.match("[\u0e01-\u0e5b]+", seg)
            if m:
                words.add(m.group(0).encode())
    with open(os.path.join(out, "th.words"), "wb") as f:
        f.write(b"\n".join(sorted(words)) + b"\n")
    print(f"th.words: {len(words)} words, {sum(len(w) + 1 for w in words)} B")


if __name__ == "__main__":
    main()
