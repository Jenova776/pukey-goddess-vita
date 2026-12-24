"""Caminhos usados pelos scripts, sem nada fixo. Ordem de procura de cada um: opcao da linha de comando, variavel de ambiente, deteccao.
  PK_GAME   pasta do jogo (a que tem PUKEY_GODDESS_SHOT_TRICK.exe) ou a pasta Paks
  PK_MSYS2  raiz do MSYS2 (ex.: C:/msys64)
  PK_FFMPEG ffmpeg.exe
  PK_WORK   pasta de trabalho dos conversores (extracoes temporarias)
  PK_CONFIG arquivo com linhas NOME=valor para as variaveis acima e VITASDK (padrao: local.env na raiz; nao vai ao git)"""
import os
import re
import shutil

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
NAME = "PUKEY_GODDESS_SHOT_TRICK"
SUB_PAKS = NAME + "/Content/Paks"


def _load_env():
    p = os.environ.get("PK_CONFIG") or os.path.join(ROOT, "local.env")
    if os.path.exists(p):
        for line in open(p, encoding="utf-8-sig"):
            m = re.match(r"\s*(\w+)\s*=\s*\"?(.*?)\"?\s*$", line)
            if m and m.group(2):
                os.environ.setdefault(m.group(1), m.group(2))


_load_env()


def steam_libraries():
    roots = []
    try:
        import winreg
        for hive, key, val in ((winreg.HKEY_CURRENT_USER, r"Software\Valve\Steam", "SteamPath"),
                               (winreg.HKEY_LOCAL_MACHINE, r"SOFTWARE\WOW6432Node\Valve\Steam", "InstallPath")):
            try:
                with winreg.OpenKey(hive, key) as k:
                    roots.append(winreg.QueryValueEx(k, val)[0])
            except OSError:
                pass
    except ImportError:
        roots.append(os.path.expanduser("~/.steam/steam"))
    out = []
    for r in roots:
        out.append(r)
        vdf = os.path.join(r, "steamapps", "libraryfolders.vdf")
        if os.path.exists(vdf):
            out += [m.replace("\\\\", "\\") for m in re.findall(r'"path"\s+"([^"]+)"', open(vdf, encoding="utf-8", errors="replace").read())]
    return list(dict.fromkeys(os.path.normpath(x) for x in out))


def find_paks(game=None):
    """Pasta com os .pak/.utoc/.ucas; None se nao achar. Aceita a pasta do jogo, a interna, ou a propria Paks."""
    def in_dir(d):
        for c in (d, os.path.join(d, SUB_PAKS), os.path.join(d, "Content", "Paks")):
            if os.path.exists(os.path.join(c, NAME + "-Windows.utoc")):
                return os.path.normpath(c).replace("\\", "/")
        return None
    game = game or os.environ.get("PK_GAME")
    if game:
        return in_dir(game)
    for lib in steam_libraries():
        r = in_dir(os.path.join(lib, "steamapps", "common", NAME))
        if r:
            return r
    return None


def find_exe(paks):
    """Executavel do jogo (o de Binaries/Win64; o da raiz e so um lancador)."""
    p = os.path.join(os.path.dirname(os.path.dirname(paks)), "Binaries", "Win64", NAME + "-Win64-Shipping.exe")
    return p.replace("\\", "/") if os.path.exists(p) else None


def find_msys2(path=None):
    for c in (path, os.environ.get("PK_MSYS2"), "C:/msys64", "D:/msys64"):
        if c and os.path.exists(os.path.join(c, "usr", "bin", "bash.exe")):
            return c.replace("\\", "/").rstrip("/")
    return None


def bin_dir():
    """Pasta com ffmpeg.exe e libharfbuzz-0.dll: bin/ do pacote pronto (tools/make_package.py) ou a do MSYS2."""
    p = os.path.join(ROOT, "bin")
    if os.path.exists(os.path.join(p, "ffmpeg.exe")):
        return p
    m = find_msys2()
    return m + "/ucrt64/bin" if m else None


def find_ffmpeg(path=None):
    m = bin_dir()
    for c in (path, os.environ.get("PK_FFMPEG"), os.path.join(ROOT, "bin", "ffmpeg.exe"), shutil.which("ffmpeg"), m and m + "/ffmpeg.exe"):
        if c and os.path.exists(c):
            return c
    return None


def work_dir():
    return os.environ.get("PK_WORK") or os.path.join(ROOT, "w", "conv")
