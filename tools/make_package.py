"""Builds the ready-to-use converter for Windows (nothing to install):

  python tools/make_package.py --version 1.0.1 --ffmpeg <work folder of tools/build_ffmpeg.sh> --sources <folder with its two archives>

ZIP: Convert.bat, README.txt, pukey_vita.vpk and app/ (scripts, compiled converters, Python, ffmpeg, HarfBuzz and their licenses). The scripts come
from the audited copy made by make_release.py (w/publicar): run it first. Python = this interpreter; HarfBuzz = the MSYS2 package. A second ZIP has the sources of ffmpeg and x264: publish both."""
import argparse
import glob
import hashlib
import os
import re
import shutil
import subprocess
import sys
import zipfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import convert_all  # noqa: E402
import pk_paths  # noqa: E402

ROOT = pk_paths.ROOT
REPO = "https://github.com/Jenova776/pukey-goddess-vita"
MARK = ".made-by-make_package"
SCRIPTS = """convert_all pk_paths convert_videos convert_fonts convert_fonts_lang font_subset exe_pe exe_reflect schema_pack vis_pack zen_inspect uprops
text_inspect pak_list pak_inspect mesh_inspect bpschema bpclass_inspect""".split()
PY_DLLS = "_asyncio _bz2 _ctypes _decimal _elementtree _hashlib _lzma _multiprocessing _overlapped _queue _socket _ssl _uuid pyexpat select unicodedata winreg winsound"
PY_SKIP = {"test", "tests", "idlelib", "tkinter", "turtledemo", "ensurepip", "site-packages", "lib2to3", "pydoc_data", "__pycache__", "venv", "idle_test"}

BAT = r"""@echo off
setlocal
chcp 65001 >nul
title PUKEY GODDESS SHOT TRICK - PS Vita converter
cd /d "%~dp0"
if not exist "app\python\python.exe" (
    echo Extract the whole ZIP to a folder first, then run Convert.bat from there.
    echo.
    pause
    exit /b 1
)
set "PYTHONHOME="
set "PYTHONPATH=%~dp0app\.pylib"
set "PYTHONNOUSERSITE=1"
set "PYTHONUTF8=1"
set "PYTHONDONTWRITEBYTECODE=1"
set "GAME="
if not "%~1"=="" set GAME=--game "%~1"
"app\python\python.exe" "app\tools\convert_all.py" --ask --out "%~dp0data_out" --vpk "%~dp0pukey_vita.vpk" %GAME%
echo.
pause
"""

README = """PUKEY GODDESS SHOT TRICK for PS Vita - converter {version}
Unofficial port by jenova. {repo}

You need your own PC copy of the game (Steam, version 1.0.2). No game files are included here.

1. Extract this whole ZIP to a folder with 2 GB free (not inside the game folder).
2. Double-click Convert.bat. It finds the game in your Steam libraries; if it does not, drag the game folder into the window when asked.
   It takes about 5 minutes. If it stops, run it again: it continues from where it was.
   If Windows shows "Windows protected your PC", click "More info" and "Run anyway" (the program is not signed).
3. The folder copy_to_vita opens. Connect the Vita by USB with VitaShell and copy "data" and "pukey_vita.vpk" to the root of the
   memory card (ux0:). Merge the folders if asked; your save is kept.
4. In VitaShell, install pukey_vita.vpk.

The Vita needs HENkaku/Enso with unsafe homebrew enabled, 1.2 GB free, and libshacccg.suprx in ur0:data/.
Afterwards you can delete this folder. Do not share the converted files: they come from your copy of the game.

Licenses and source code: app\\licenses and {repo}
"""


def imports(objdump, f):
    r = subprocess.run([objdump, "-p", f], capture_output=True, text=True, check=True)
    return re.findall(r"DLL Name: (\S+)", r.stdout)


def dll_closure(objdump, bindir, first):
    """Files of bindir needed by the first ones, read from their import tables."""
    have = {f.lower(): f for f in os.listdir(bindir)}
    todo, out = [have[f.lower()] for f in first], []
    while todo:
        f = todo.pop()
        if f in out:
            continue
        out.append(f)
        todo += [have[d.lower()] for d in imports(objdump, os.path.join(bindir, f)) if d.lower() in have]
    return sorted(out)


def copytree(src, dst):
    shutil.copytree(src, dst, ignore=lambda d, n: [x for x in n if x in PY_SKIP or x.endswith(".pyc")])


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--version", required=True)
    ap.add_argument("--out", default=os.path.join(ROOT, "w", "pacote"))
    ap.add_argument("--ffmpeg", required=True)
    ap.add_argument("--sources", required=True)
    ap.add_argument("--vpk", default=os.path.join(ROOT, "build", "pukey_vita.vpk"))
    a = ap.parse_args()
    name = f"PukeyGoddessVita-Converter-v{a.version}-Windows"
    msys = pk_paths.find_msys2()
    src = os.path.join(ROOT, "w", "publicar")
    if not msys or not os.path.exists(a.vpk) or not os.path.exists(src + "/tools/convert_all.py"):
        sys.exit("[ERROR] needs MSYS2, the VPK and the output of tools/make_release.py")
    if os.path.isdir(a.out) and os.listdir(a.out) and not os.path.exists(f"{a.out}/{MARK}"):
        sys.exit(f"[ERROR] {a.out} was not made by this script")
    shutil.rmtree(a.out, ignore_errors=True)
    top = os.path.join(a.out, name)
    app = os.path.join(top, "app")
    for d in ("tools", "build_pc", "bin", "python/DLLs", ".pylib"):
        os.makedirs(os.path.join(app, d))
    open(f"{a.out}/{MARK}", "w").close()
    ubin, objdump = msys + "/ucrt64/bin", msys + "/ucrt64/bin/objdump.exe"

    # scripts, headers (format versions) and licenses: only what is already public
    for s in SCRIPTS:
        shutil.copy2(f"{src}/tools/{s}.py", f"{app}/tools/")
    shutil.copy2(f"{src}/tools/vis_cells.xz", f"{app}/tools/")
    shutil.copytree(f"{src}/include", f"{app}/include")
    shutil.copytree(f"{src}/licenses", f"{app}/licenses")
    for f in ("LICENSE", "THIRD_PARTY.md"):
        shutil.copy2(f"{src}/{f}", f"{app}/licenses/")

    # converters: static, only system DLLs
    for e in convert_all.EXES:
        f = f"{ROOT}/build_pc/{e}.exe"
        extra = [d for d in imports(objdump, f) if os.path.exists(f"{ubin}/{d}")]
        if extra:
            sys.exit(f"[ERROR] {e}.exe needs {extra}")
        shutil.copy2(f, f"{app}/build_pc/")
        subprocess.run([ubin + "/strip.exe", f"{app}/build_pc/{e}.exe"], check=True)

    # Python
    py = sys.base_prefix
    for f in ("python.exe", "python3.dll", f"python{sys.version_info[0]}{sys.version_info[1]}.dll", "vcruntime140.dll", "vcruntime140_1.dll"):
        shutil.copy2(f"{py}/{f}", f"{app}/python/")
    shutil.copy2(f"{py}/LICENSE.txt", f"{app}/licenses/Python-LICENSE.txt")
    for m in PY_DLLS.split():
        if os.path.exists(f"{py}/DLLs/{m}.pyd"):
            shutil.copy2(f"{py}/DLLs/{m}.pyd", f"{app}/python/DLLs/")
    for f in glob.glob(f"{glob.escape(py)}/DLLs/lib*.dll"):
        shutil.copy2(f, f"{app}/python/DLLs/")
    copytree(f"{py}/Lib", f"{app}/python/Lib")
    ft = next(p for p in [ROOT + "/.pylib"] + sys.path if os.path.isdir(p + "/fontTools"))
    copytree(ft + "/fontTools", f"{app}/.pylib/fontTools")
    for f in glob.glob(glob.escape(ft) + "/fonttools-*.dist-info/licenses/LICENSE*"):
        shutil.copy2(f, f"{app}/licenses/fontTools-{os.path.basename(f)}.txt")

    # ffmpeg (static, tools/build_ffmpeg.sh) and HarfBuzz with its DLLs
    extra = [d for d in imports(objdump, f"{a.ffmpeg}/ffmpeg.exe") if os.path.exists(f"{ubin}/{d}")]
    if extra:
        sys.exit(f"[ERROR] ffmpeg.exe needs {extra}")
    shutil.copy2(f"{a.ffmpeg}/ffmpeg.exe", f"{app}/bin/")
    os.makedirs(f"{app}/licenses/bin/ffmpeg")
    for f in ("LICENSE.md", "COPYING.GPLv2", "COPYING.GPLv3", "COPYING.LGPLv2.1", "COPYING.LGPLv3", "x264-COPYING"):
        shutil.copy2(f"{a.ffmpeg}/{f}", f"{app}/licenses/bin/ffmpeg/")
    archives = [f"{a.sources}/{f}" for f in ("ffmpeg-9.1.tar.xz", "x264-b35605a.tar.bz2")]
    sums = [hashlib.sha256(open(f, "rb").read()).hexdigest() for f in archives]
    script = open(ROOT + "/tools/build_ffmpeg.sh", encoding="utf-8").read()
    if any(s not in script for s in sums):
        sys.exit("[ERROR] the source archives are not the ones tools/build_ffmpeg.sh uses")
    files = dll_closure(objdump, ubin, ["libharfbuzz-0.dll"])
    for f in files:
        shutil.copy2(f"{ubin}/{f}", f"{app}/bin/")
    env = dict(os.environ, MSYSTEM="UCRT64", LC_ALL="C", MSYS2_ARG_CONV_EXCL="*")
    pac = lambda *x: subprocess.run([msys + "/usr/bin/pacman.exe", *x], capture_output=True, text=True, env=env, check=True).stdout  # noqa: E731
    pk = sorted(set(pac("-Qqo", *["/ucrt64/bin/" + f for f in files]).split()))
    rows, missing = [], []
    for block in pac("-Qi", *pk).strip().split("\n\n"):
        d = dict(re.findall(r"^(\S[^:]*?)\s*: (.*)$", block, re.M))
        n = d["Name"]
        base = re.sub(r"^mingw-w64-ucrt-x86_64-", "", n)
        rows.append((base, d["Version"], d["Licenses"], d["URL"]))
        got = [x for x in pac("-Qql", n).split("\n") if "/share/licenses/" in x and not x.endswith("/")]
        for x in got:
            dst = f"{app}/licenses/bin/{base}/" + x.split("/share/licenses/", 1)[1].split("/", 1)[1]
            os.makedirs(os.path.dirname(dst), exist_ok=True)
            shutil.copy2(msys + x, dst)
        if not got:
            missing.append(base)
    if missing:
        sys.exit(f"[ERROR] packages without a license text: {missing}")
    with open(f"{app}/licenses/SOURCES.txt", "w", encoding="utf-8", newline="\r\n") as f:
        f.write(f"""Programs in this package and where to get their source code

app/tools, app/build_pc, pukey_vita.vpk
    GPL 3 or later. Source: {REPO}
app/python
    Python {sys.version.split()[0]}, unmodified (parts not used here were left out). https://www.python.org/downloads/source/
app/.pylib/fontTools
    MIT, unmodified. https://github.com/fonttools/fonttools
app/bin/ffmpeg.exe
    ffmpeg 9.1 with x264 (commit b35605a), unmodified, GPL 3. Built with tools/build_ffmpeg.sh, which has the options used. The complete source
    is in {name.replace("Converter", "FFmpeg-Source").replace("-Windows", "")}.zip, published next to this package at {REPO}/releases
app/bin/*.dll
    HarfBuzz and the libraries it needs: unmodified binaries from the MSYS2 project (UCRT64).
    The exact source of each package (original code, patches and build recipe) is at
        https://repo.msys2.org/mingw/sources/   (mingw-w64-<package>-<version>.src.tar.zst)
    and the recipes at https://github.com/msys2/MINGW-packages

Package | version | license | site
""")
        for r in sorted(rows):
            f.write(" | ".join(r) + "\n")
    print(f"ffmpeg.exe + {len(files)} DLLs, {len(pk)} packages, all with their license")

    # do not depend on this machine
    shutil.copy2(a.vpk, f"{top}/pukey_vita.vpk")
    with open(f"{top}/Convert.bat", "w", encoding="utf-8", newline="\r\n") as f:
        f.write(BAT)
    with open(f"{top}/README.txt", "w", encoding="utf-8", newline="\r\n") as f:
        f.write(README.format(version=a.version, repo=REPO))
    z = f"{a.out}/{name}.zip"
    bad = []
    with zipfile.ZipFile(z, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as o:
        for d, _, fs in os.walk(top):
            for x in fs:
                p = os.path.join(d, x)
                if x.lower().endswith((".pak", ".utoc", ".ucas", ".uasset", ".ubulk", ".ufont", ".mp4", ".bin", ".suprx", ".env")):
                    bad.append(p)
                o.write(p, os.path.relpath(p, a.out))
    if bad:
        os.remove(z)
        sys.exit(f"[ERROR] files that must not be distributed: {bad}")
    zs = f"{a.out}/{name.replace('Converter', 'FFmpeg-Source').replace('-Windows', '')}.zip"
    with zipfile.ZipFile(zs, "w", zipfile.ZIP_STORED) as o:
        for f in archives + [ROOT + "/tools/build_ffmpeg.sh"]:
            o.write(f, os.path.basename(f))
    print(f"{zs}: {os.path.getsize(zs) / 1048576:.1f} MB")
    print(f"{z}: {os.path.getsize(z) / 1048576:.1f} MB\nsha256 {hashlib.sha256(open(z, 'rb').read()).hexdigest()}")


if __name__ == "__main__":
    main()
