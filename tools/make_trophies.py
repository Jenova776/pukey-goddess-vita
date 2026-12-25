"""Troféus do Vita a partir das conquistas do jogo na Steam (nomes, textos e icones de quem tem o jogo; nada disso fica no repositorio).
Uso: python tools/make_trophies.py <pasta com schema.json e icons/>
Saida: sce_sys/trophy/PUKE00001_00/TROPHY.TRP (sceNpTrophy) e sce_sys/trophy.bin (lista e aviso do proprio port, app0:trophy.bin).

schema.json = UserGameStatsSchema_<appid>.bin da Steam em JSON; icons/<nn>c.jpg (cor) e <nn>g.jpg (cinza), 256x256.

TROPHY.TRP v2 (big-endian), conferido byte a byte em 9 pacotes de outros ports:
  cabecalho 64 B: DCA24D00, u32 versao 2, u64 tamanho, u32 entradas, u32 64, u32 0, SHA-1 do arquivo com o campo zerado (deslocamento 28), zeros
  entrada 64 B: nome[32], u64 inicio, u64 tamanho, zeros; dados alinhados em 16
  TROPCONF.SFM, TROP.SFM (padrao = ingles), TROP_<idioma do sistema>.SFM, ICON0.PNG 320x176, TROP<nnn>.PNG 240x240
trophy.bin (little-endian): "PKTY", u32 versao 1, u32 idiomas, u32 lado do atlas, u32 inicio e tamanho do atlas (DXT1, 8x8 celulas),
  u8 oculta[36], u8 celula cor[36], u8 celula cinza[36] (255 = nenhuma), {u32 inicio, u32 tamanho}[idiomas];
  bloco do idioma = textos UTF-8 terminados em 0: N_UI textos do port e, para 0 (platina) a 35, nome e descricao."""
import hashlib
import io
import json
import os
import struct
import sys

from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
COMM = "PUKE00001_00"
VERSION = "01.00"
TITLE = "PUKEY GODDESS SHOT TRICK"
N = 35
# ordem de k_culture (src/core/pk_settings.c) -> nome do idioma na Steam
LANGS = [("en", "english"), ("ja", "japanese"), ("zh-Hans", "schinese"), ("zh-Hant", "tchinese"), ("ko", "koreana"), ("ru", "russian"),
         ("fr", "french"), ("de", "german"), ("es-ES", "spanish"), ("es-419", "latam"), ("it", "italian"), ("pt-BR", "brazilian"),
         ("pl", "polish"), ("tr", "turkish"), ("th", "thai")]
# SCE_SYSTEM_PARAM_LANG_* -> cultura; so codigos vistos em pacotes que funcionam
VITA = {0: "ja", 1: "en", 2: "fr", 3: "es-ES", 4: "de", 5: "it", 7: "pt-BR", 8: "ru", 9: "ko", 10: "zh-Hant", 11: "zh-Hans", 16: "pl", 17: "pt-BR"}
# graus: escolha do port (a Steam nao tem). Finais e feitos dificeis = prata; ultimo final e nivel maximo = ouro
GOLD = {14, 24}
SILVER = set(range(5, 14)) | {28, 31, 33, 34}
# so letras que os subconjuntos de fonte do conversor tem (sem elas o texto sai com buracos)
# textos do port: titulo da lista, aviso, nome e texto da secreta, detalhe da platina
UI = {
    "en": ("Achievements", "Achievement unlocked", "Hidden achievement", "Keep playing to find out.", "Unlock every achievement."),
    "ja": ("トロフィー", "トロフィーを獲得しました", "シークレットトロフィー", "ゲームを進めるとわかります。", "すべてのトロフィーを獲得する。"),
    "zh-Hans": ("成就", "已解锁成就", "秘密成就", "继续游戏即可得知。", "解锁所有成就。"),
    "zh-Hant": ("成就", "已解鎖成就", "秘密成就", "繼續遊戲即可得知。", "解鎖所有成就。"),
    "ko": ("도전 과제", "도전 과제 달성", "숨겨진 도전 과제", "계속 플레이하면 알 수 있습니다.", "모든 도전 과제를 달성한다."),
    "ru": ("Достижения", "Достижение получено", "Скрытое достижение", "Продолжайте играть, чтобы узнать.", "Получите все достижения."),
    "fr": ("Succès", "Succès débloqué", "Succès caché", "Continuez à jouer pour le découvrir.", "Débloquez tous les succès."),
    "de": ("Errungenschaften", "Errungenschaft freigeschaltet", "Versteckte Errungenschaft", "Spiele weiter, um es herauszufinden.",
           "Schalte alle Errungenschaften frei."),
    "es-ES": ("Logros", "Logro desbloqueado", "Logro oculto", "Sigue jugando para descubrirlo.", "Desbloquea todos los logros."),
    "es-419": ("Logros", "Logro desbloqueado", "Logro oculto", "Sigue jugando para descubrirlo.", "Desbloquea todos los logros."),
    "it": ("Obiettivi", "Obiettivo sbloccato", "Obiettivo nascosto", "Continua a giocare per scoprirlo.", "Sblocca tutti gli obiettivi."),
    "pt-BR": ("Conquistas", "Conquista desbloqueada", "Conquista secreta", "Continue jogando para descobrir.", "Desbloqueie todas as conquistas."),
    "pl": ("Osiągnięcia", "Osiągnięcie odblokowane", "Ukryte osiągnięcie", "Graj dalej, aby je odkryć.", "Odblokuj wszystkie osiągnięcia."),
    "tr": ("Başarımlar", "Başarım açıldı", "Gizli başarım", "Öğrenmek için oynamaya devam et.", "Tüm başarımları aç."),
    "th": ("ความสำเร็จ", "ปลดล็อกความสำเร็จ", "ความสำเร็จลับ", "เล่นต่อไปเพื่อค้นหา", "ปลดล็อกความสำเร็จทั้งหมด"),
}


def load(src):
    root = json.load(open(os.path.join(src, "schema.json"), encoding="utf-8"))
    out = {}
    for st in next(iter(root.values()))["stats"].values():
        for b in st.get("bits", {}).values() if str(st.get("type")) == "ACHIEVEMENTS" else ():
            d = b["display"]
            txt = {}
            for cult, steam in LANGS:
                nm = {k.lower(): str(v) for k, v in d["name"].items()}
                ds = {k.lower(): str(v) for k, v in d["desc"].items()}
                if steam not in nm or steam not in ds:
                    sys.exit(f"{b['name']}: sem texto em {steam}")
                txt[cult] = (nm[steam].strip(), ds[steam].strip())
            out[int(b["name"].split("_")[1])] = {"txt": txt, "hidden": int(d.get("hidden", 0) or 0)}
    if sorted(out) != list(range(1, N + 1)):
        sys.exit(f"esperava {N} conquistas, achei {sorted(out)}")
    return out


def esc(s):
    return s.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;").replace("\r", "").replace("\n", " ")


def grade(i):
    return "P" if i == 0 else "G" if i in GOLD else "S" if i in SILVER else "B"


def sfm(ach, cult):
    """cult None = TROPCONF (sem textos)"""
    o = ["<!--Sce-Np-Trophy-Signature: " + "x" * SIG_LEN + "-->", '<trophyconf version="1.1" platform="psp2" policy="large">',
         f" <npcommid>{COMM}</npcommid>", f" <trophyset-version>{VERSION}</trophyset-version>",
         ' <parental-level license-area="default">0</parental-level>']
    if cult:
        o += [f" <title-name>{TITLE}</title-name>", f" <title-detail>{TITLE} - Vita Edition</title-detail>"]
    for i in range(N + 1):
        hid = "yes" if i and ach[i]["hidden"] else "no"
        head = f' <trophy id="{i:03d}" hidden="{hid}" ttype="{grade(i)}" pid="{"000" if i else "-1"}"'
        if not cult:
            o.append(head + "/>")
            continue
        name, det = ach[i]["txt"][cult] if i else (TITLE, UI[cult][4])
        o += [head + ">", f"  <name>{esc(name)}</name>", f"  <detail>{esc(det)}</detail>", " </trophy>"]
    return ("\n".join(o + ["</trophyconf>"]) + "\n").encode("utf-8")


def png(im):
    b = io.BytesIO()
    im.convert("RGB").save(b, "PNG", optimize=True)
    return b.getvalue()


def trp(files):
    n, pos, table, body = len(files), 64 + 64 * len(files), b"", b""
    for name, d in files:
        table += name.encode().ljust(32, b"\0") + struct.pack(">QQ", pos, len(d)) + bytes(16)
        pad = -len(d) % 16
        body += d + bytes(pad)
        pos += len(d) + pad
    head = struct.pack(">IIQIII", 0xDCA24D00, 2, pos, n, 64, 0)
    raw = head + bytes(36) + table + body
    return head + hashlib.sha1(raw).digest() + raw[48:]


SIG_LEN = 320   # igual nos 9 exemplos


def main():
    a = sys.argv[1:]
    if not a:
        sys.exit(__doc__)
    src = a[0]
    ach = load(src)
    icon = lambda i, k: Image.open(os.path.join(src, "icons", f"{i:02d}{k}.jpg")).convert("RGB")
    cover = Image.open(os.path.join(ROOT, "sce_sys", "livearea", "contents", "bg.png")).convert("RGB")
    w, h = cover.size
    cw = min(w, h * 320 // 176)
    wide = cover.crop(((w - cw) // 2, 0, (w - cw) // 2 + cw, cw * 176 // 320)).resize((320, 176), Image.LANCZOS)
    pic = Image.open(os.path.join(ROOT, "sce_sys", "pic0.png")).convert("RGB")
    k = pic.size[1] / 544
    plat = pic.crop(tuple(int(v * k) for v in (214, 0, 566, 352))).resize((240, 240), Image.LANCZOS)   # o rosto, sem cortar o logo
    files = [("TROPCONF.SFM", sfm(ach, None)), ("TROP.SFM", sfm(ach, "en"))]
    files += [(f"TROP_{k:02d}.SFM", sfm(ach, c)) for k, c in sorted(VITA.items())]
    files += [("ICON0.PNG", png(wide)), ("TROP000.PNG", png(plat))]
    files += [(f"TROP{i:03d}.PNG", png(icon(i, "c").resize((240, 240), Image.LANCZOS))) for i in range(1, N + 1)]
    dst = os.path.join(ROOT, "sce_sys", "trophy", COMM)
    os.makedirs(dst, exist_ok=True)
    b = trp(files)
    open(os.path.join(dst, "TROPHY.TRP"), "wb").write(b)

    side, cell = 1024, 128
    atlas, cc, cg, k = Image.new("RGB", (side, side)), [255] * (N + 1), [255] * (N + 1), 0
    for i in range(N + 1):
        ims = [(cc, plat)] if i == 0 else [(cc, icon(i, "c"))] + ([] if ach[i]["hidden"] else [(cg, icon(i, "g"))])
        for tab, im in ims:
            tab[i] = k
            atlas.paste(im.resize((cell, cell), Image.LANCZOS), (k % 8 * cell, k // 8 * cell))
            k += 1
    if k > 64:
        sys.exit("atlas cheio")
    dds = io.BytesIO()
    atlas.save(dds, "DDS", pixel_format="DXT1")
    tex = dds.getvalue()[128:]
    assert len(tex) == side * side // 2
    blocks = []
    for cult, _ in LANGS:
        s = list(UI[cult])
        for i in range(N + 1):
            s += ach[i]["txt"][cult] if i else (TITLE, UI[cult][4])
        blocks.append(b"".join(x.encode("utf-8") + b"\0" for x in s))
    head = 24 + 3 * (N + 1) + 8 * len(LANGS)
    pos, tab = head, b""
    for x in blocks:
        tab += struct.pack("<II", pos, len(x))
        pos += len(x)
    pos += -pos % 16
    out = b"PKTY" + struct.pack("<5I", 1, len(LANGS), side, pos, len(tex)) + bytes([0] + [ach[i]["hidden"] for i in range(1, N + 1)])
    out += bytes(cc) + bytes(cg) + tab + b"".join(blocks)
    out += bytes(pos - len(out)) + tex
    open(os.path.join(ROOT, "sce_sys", "trophy.bin"), "wb").write(out)
    pts = sum({"P": 0, "G": 90, "S": 30, "B": 15}[grade(i)] for i in range(N + 1))
    print(f"TROPHY.TRP {len(b)} bytes, {len(files)} arquivos; trophy.bin {len(out)} bytes; {k} icones; {pts} pontos; graus",
          "".join(grade(i) for i in range(N + 1)))


main()
