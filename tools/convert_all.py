"""Converts YOUR copy of the game for the Vita port: runs every stage in order, checks each one and resumes where it stopped.

  python tools/convert_all.py --game "C:/.../steamapps/common/PUKEY_GODDESS_SHOT_TRICK" --out data_out

Without --game it searches the Steam libraries. When everything is ready it builds the folder copy_to_vita (next to --out) with all the files
in their final places, game files and VPK included: paste its contents into the root of the memory card (ux0:) and install the VPK.
Nothing produced here may be redistributed: it all derives from the game files.

  --list          show the stages and the state of each one
  --check         only check what already exists in the output
  --only a,b      run only these stages (and any missing ones they depend on)
  --skip a,b      skip stages (--list shows their names)
  --compute-vis   compute the scene visibility again (~45 min) instead of using the precomputed tools/vis_cells.xz
  --force         redo the requested stages even if they are ready
  --adopt         accept files already in the output (made before this script) after checking them
  --vita FOLDER   where to build the folder to copy (default: copy_to_vita next to --out)
  --vpk FILE      VPK to put in it (default: pukey_vita.vpk in the repository root or in build/, if there is one)
  --ask           if the game is not found, ask for its folder; open the finished folder at the end (used by Convert.bat)
  --filter TEXT   only textures/videos whose path contains TEXT (for testing; the stage is not marked as ready)

Needs: Windows, MSYS2 (UCRT64) with gcc, ffmpeg and harfbuzz, Python 3.9+ with fontTools. Paths: tools/pk_paths.py and local.env.example."""
import _winapi
import argparse
import atexit
import glob
import hashlib
import importlib.util
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pk_paths  # noqa: E402
import vis_pack  # noqa: E402

ROOT, NAME = pk_paths.ROOT, pk_paths.NAME
PAK_FILES = [NAME + "-Windows.pak", NAME + "-Windows.utoc", NAME + "-Windows.ucas", "global.utoc", "global.ucas"]
# game version everything was tested with (file sizes); any other one only gets a warning
TESTED = {PAK_FILES[0]: 592471391, PAK_FILES[1]: 849459, PAK_FILES[2]: 390163568}
FREE_MB = 2000
EXES = ("ios_test", "pak_test", "tex_convert", "light_bake", "ui_test")


class Fail(Exception):
    pass


class Skipped(Exception):
    """An optional stage that cannot be done here."""


def define(header, name):
    """Format version, read from the C header: if the code changes the format, the stage is redone."""
    t = open(os.path.join(ROOT, "include", header), encoding="utf-8").read()
    m = re.search(r"#define\s+" + name + r"\s+(\d+)", t)
    if not m:
        raise Fail(f"{name} not found in include/{header}")
    return int(m.group(1))


# Windows programs stop at 260 characters per path unless both the program and the PC opt in. Longest names made here:
# 146 in data_out (Tex/.../..._obi_3W_Dup_1.pktx), 116 in copy_to_vita (Movie/.../..._MABATAKI.mp4)
OUT_MAX, VITA_MAX = 100, 135


def short_path(out):
    """The same folder through a short path (a junction in the temporary folder, removed at the end) if its own path is too long."""
    if len(out) <= OUT_MAX:
        return out
    link = os.path.join(tempfile.gettempdir(), "pukey_" + hashlib.sha1(os.path.normcase(out).encode()).hexdigest()[:8])

    def drop():
        if os.path.lexists(link):
            os.rmdir(link)   # removes only the junction, never what is inside the folder
    try:
        drop()               # left by a run that was closed halfway
        _winapi.CreateJunction(out, link)
        atexit.register(drop)
        if len(link) <= OUT_MAX and os.path.samefile(link, out):
            return link
    except OSError:
        pass
    sys.exit(f"[ERROR] the folder path is too long ({len(out)} characters): {out}\n"
             "        Move the converter to a shorter one, such as C:\\PukeyVita, and run it again.")


class Conv:
    def __init__(self, a, paks, out):
        self.a, self.paks = a, paks
        self.real = os.path.abspath(a.out)
        self.out = out.replace("\\", "/")
        self.tmp = self.out + "/_tmp"
        self.state_file = self.tmp + "/convert_state.json"
        self.state = {}
        if os.path.exists(self.state_file):
            try:
                self.state = json.load(open(self.state_file, encoding="utf-8"))
            except ValueError:
                print("[WARNING] unreadable state file; the stages will be checked again")
        self.pak, self.utoc = f"{paks}/{PAK_FILES[0]}", f"{paks}/{PAK_FILES[1]}"
        self.glob = f"{paks}/global.utoc"
        self.schema = self.out + "/schema.bin"
        self.msys = pk_paths.find_msys2(a.msys2)
        self.env = dict(os.environ, PYTHONUTF8="1", MSYS2_ARG_CONV_EXCL="*", PK_GAME=paks, PK_WORK=self.tmp, PK_CONV=self.out,
                        PK_SCHEMA_JSON=self.tmp + "/schema.json", PK_SCRIPT_OBJECTS=self.tmp + "/script_objects.bin")
        if self.msys:
            self.env["PK_MSYS2"] = self.msys
            self.env["PATH"] += os.pathsep + os.path.normpath(self.msys + "/ucrt64/bin")
        self.game_key = hashlib.sha1(repr([(f, os.path.getsize(f"{paks}/{f}")) for f in PAK_FILES]).encode()).hexdigest()[:12]

    # ---- running
    def run(self, cmd, env=None, keep=None):
        """Runs a program, sending its output to the stage log; error = Fail with the end of the log. keep: regex of the lines shown."""
        with open(self.log, "a", encoding="utf-8") as lf:
            lf.write("$ " + " ".join(str(c) for c in cmd) + "\n")
            try:
                p = subprocess.Popen([str(c) for c in cmd], cwd=ROOT, env=dict(self.env, **(env or {})), stdout=subprocess.PIPE,
                                     stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, text=True, encoding="utf-8", errors="replace")
            except OSError as e:
                raise Fail(f"could not run {cmd[0]}: {e}")
            tail = []
            try:
                for line in p.stdout:
                    lf.write(line)
                    tail = (tail + [line.rstrip()])[-6:]
                    if keep and re.search(keep, line):
                        print("   " + line.rstrip()[:150], flush=True)
                rc = p.wait()
            except KeyboardInterrupt:
                p.kill()
                raise
        if rc:
            raise Fail(f"{os.path.basename(str(cmd[0]))} exited with code {rc}\n     " + "\n     ".join(tail) + f"\n     log: {self.real}\\_tmp\\{os.path.basename(self.log)}")

    def py(self, script, *args, **kw):
        self.run([sys.executable, os.path.join(ROOT, "tools", script), *args], **kw)

    def exe(self, name, *args, **kw):
        self.run([os.path.join(ROOT, "build_pc", name + ".exe"), *args], **kw)

    def bake(self, name, *args, **kw):
        """light_bake writes a .part and renames it at the end: an interrupted stage never leaves half a file under the final name."""
        part = f"{self.out}/{name}.part"
        self.exe("light_bake", self.utoc, self.glob, self.schema, part, *args, **kw)
        if not os.path.exists(part):
            raise Fail(f"{name}: light_bake wrote nothing (log: {self.real}\\_tmp\\{os.path.basename(self.log)})")
        os.replace(part, f"{self.out}/{name}")

    def tools(self):
        """Builds the C converters if any is missing."""
        if all(os.path.exists(f"{ROOT}/build_pc/{e}.exe") for e in EXES):
            return
        if not self.msys:
            raise Fail("the build_pc/ programs are missing and MSYS2 was not found: use --msys2 <folder> or PK_MSYS2")
        print("== building the converters (build_pc/)", flush=True)
        self.log = self.tmp + "/log_build.txt"
        self.run([self.msys + "/usr/bin/bash.exe", "-lc", 'cd "$(cygpath -u "$PK_ROOT")" && bash tools/pc/build_pc.sh'],
                 env={"MSYSTEM": "UCRT64", "PK_ROOT": ROOT, "MSYS2_ARG_CONV_EXCL": ""}, keep="ERRO|ERROR|error")

    # ---- stages
    def do_schema(self):
        exe = pk_paths.find_exe(self.paks)
        if not exe:
            raise Fail(f"executable not found: {NAME}/Binaries/Win64/{NAME}-Win64-Shipping.exe (the given folder must be the whole game)")
        self.py("exe_reflect.py", exe, self.env["PK_SCHEMA_JSON"], keep="classes")
        self.exe("ios_test", self.glob, "dumptype", "5", self.env["PK_SCRIPT_OBJECTS"])
        self.py("schema_pack.py", self.env["PK_SCHEMA_JSON"], self.schema + ".part", keep="types")
        os.replace(self.schema + ".part", self.schema)

    def do_tex(self):
        self.exe("tex_convert", self.utoc, self.out, "1024", *([self.a.filter] if self.a.filter else []), keep="^converted=")

    def do_video(self):
        self.py("convert_videos.py", "--pak", self.pak, "--out", self.out, "--jobs", str(self.a.jobs),
                *(["--only", self.a.filter] if self.a.filter else []), *(["--force"] if self.a.force else []), keep=r"\.mp4: |done:|videos$")

    def do_font(self):
        self.py("convert_fonts.py", "--game", self.paks, "--out", self.out + "/Font")

    def do_lang(self):
        if not os.path.exists((pk_paths.bin_dir() or "") + "/libharfbuzz-0.dll"):
            raise Fail("the MSYS2 HarfBuzz package is missing: pacman -S mingw-w64-ucrt-x86_64-harfbuzz")
        for f in ("PK_SCHEMA_JSON", "PK_SCRIPT_OBJECTS"):
            if not os.path.exists(self.env[f]):   # comes from the schema stage; may have been deleted, or the output adopted
                self.do_schema()
                break
        self.py("convert_fonts_lang.py", self.paks, self.out + "/Font", env={"PK_OVERWRITE": "1"}, keep="^th.words")

    def do_look(self):
        self.bake("look.bin", "LOOK")

    def do_collide(self):
        self.bake("collide.bin", "COLLIDE")

    def do_light(self):
        self.bake("light.bin")

    def do_worldtex(self):
        self.bake("worldtex.bin", "TEXPACK", self.out)

    def do_smalltex(self):
        self.bake("smalltex.bin", "TEXSMALL", self.out)

    def do_uimask(self):
        self.exe("ui_test", self.utoc, self.glob, self.schema, self.out + "/Font", "UIMASK", self.out + "/uimask.bin.part", env={"PK_GLR": "1"})
        os.replace(self.out + "/uimask.bin.part", self.out + "/uimask.bin")

    def do_vis(self):
        if not self.a.compute_vis:
            try:
                vis_pack.unpack(self.out + "/light.bin", os.path.join(ROOT, "tools", "vis_cells.xz"), self.out + "/vis.bin")
                return
            except (vis_pack.Mismatch, OSError) as x:
                raise Skipped(f"the precomputed visibility does not fit this conversion ({x}). The game runs without it, a little slower while "
                              "walking; to compute it here (~45 min), run again with --compute-vis")
        bash = self.msys + "/usr/bin/bash.exe" if self.msys else shutil.which("bash")
        if not bash:
            raise Fail("the MSYS2 bash is missing (--msys2)")
        key = self.tmp + "/vis.chave"   # partial progress is only valid for the same light.bin/collide.bin
        now = self.key("vis")
        if not os.path.exists(key) or open(key).read() != now or self.a.force:
            for f in glob.glob(glob.escape(self.tmp) + "/vis.bin*"):
                os.remove(f)
            open(key, "w").write(now)
        self.run([bash, "-c", 'PATH=/usr/bin:$PATH; bash tools/vis_bake.sh "$@"', "vis", self.paks, self.out + "/light.bin", self.out + "/collide.bin",
                  self.tmp + "/vis.bin"], env={"SCHEMA": self.schema, "OMP_NUM_THREADS": str(self.a.threads)}, keep=r"\[VIS\]|\[ERRO\]|\[ERROR\]|cameras:")
        os.replace(self.tmp + "/vis.bin", self.out + "/vis.bin")

    def do_texlz(self):
        self.bake("texlz.bin", "TEXLZ", self.out, keep=" -> ")

    # ---- checks: return a summary or raise Fail
    def head(self, name, magic, version, min_size):
        p = f"{self.out}/{name}"
        if not os.path.exists(p):
            raise Fail(f"{name} does not exist")
        with open(p, "rb") as f:
            h = f.read(8)
        m, v = h[:4], struct.unpack("<I", h[4:].ljust(4, b"\0"))[0]
        if m != magic or v != version:
            raise Fail(f"{name}: header {m!r} v{v}, expected {magic!r} v{version}")
        n = os.path.getsize(p)
        if n < min_size:
            raise Fail(f"{name}: only {n} bytes")
        return f"{name} v{v}, {n / 1048576:.1f} MB"

    def files(self, pattern, expect, test):
        fs = [f for f in glob.glob(glob.escape(self.out) + "/" + pattern, recursive=True) if not f.endswith(".part.mp4")]
        bad = [f for f in fs if not test(f)]
        if bad:
            raise Fail(f"{len(bad)} damaged file(s), e.g. {bad[0]}")
        if len(fs) < expect:
            raise Fail(f"{len(fs)} files, expected {expect}")
        return f"{len(fs)} files, {sum(os.path.getsize(f) for f in fs) / 1048576:.1f} MB"

    def check(self, st):
        def pktx(f):
            with open(f, "rb") as h:
                b = h.read(24)
            return len(b) == 24 and b[:4] == b"PKTX" and struct.unpack_from("<I", b, 20)[0] + 24 == os.path.getsize(f)

        def mp4(f):   # +faststart: ftyp and moov come before the data, and the boxes add up to the file size
            n, o, seen = os.path.getsize(f), 0, []
            with open(f, "rb") as h:
                while o + 8 <= n:
                    h.seek(o)
                    sz, t = struct.unpack(">I4s", h.read(8))
                    if sz < 8:
                        return False
                    seen.append(t)
                    o += sz
            return o == n and seen[:2] == [b"ftyp", b"moov"] and b"mdat" in seen

        def ufont(f):
            with open(f, "rb") as h:
                b = h.read(8)
            return len(b) == 8 and struct.unpack_from("<I", b)[0] + 4 <= os.path.getsize(f) and b[4:8] in (b"\0\1\0\0", b"OTTO", b"true")

        part = self.a.filter
        if st == "tex":
            return self.files("Tex/**/*.pktx", 1 if part else 600, pktx)
        if st == "video":
            return self.files("Movie/**/*.mp4", 1 if part else 85, mp4)
        if st == "font":
            return self.files("Font/[!L]*/*.ufont", 5, ufont)
        if st == "lang":
            for x in ("ja.txt", "zh-Hans.txt", "zh-Hant.txt", "ko.txt", "th.txt", "names.txt", "th.words"):
                if not os.path.exists(f"{self.out}/Font/Lang/{x}"):
                    raise Fail(f"Font/Lang/{x} does not exist")
            return self.files("Font/Lang/*.ufont", 41, ufont)
        name, magic, ver, mn = {
            "schema": ("schema.bin", b"PKSC", 1, 1 << 20),
            "look": ("look.bin", b"PKLK", define("pk_lookdata.h", "PK_LOOKDATA_VERSION"), 1 << 24),
            "collide": ("collide.bin", b"PKCL", define("pk_collide.h", "PK_COLLIDE_VERSION"), 1 << 18),
            "light": ("light.bin", b"PKLB", define("pk_light.h", "PK_LIGHT_VERSION"), 1 << 22),
            "worldtex": ("worldtex.bin", b"WKTX", define("pk_texpack.h", "PK_TEXPACK_VERSION"), 1 << 23),
            "smalltex": ("smalltex.bin", b"WKTX", define("pk_texpack.h", "PK_TEXPACK_VERSION"), 1 << 25),
            "uimask": ("uimask.bin", b"PKUM", define("pk_uimask.h", "PK_UIMASK_VERSION"), 1000),
            "vis": ("vis.bin", b"PKVS", define("pk_vis.h", "PK_VIS_VERSION"), 1 << 20),
            "texlz": ("texlz.bin", b"PKLZ", define("pk_texlz.h", "PK_TEXLZ_VERSION"), 1 << 25)}[st]
        r = self.head(name, magic, ver, mn)
        if st == "uimask":   # too many textures missing = Tex or smalltex.bin were not found
            with open(self.out + "/uimask.bin", "rb") as f:
                n = struct.unpack("<4I", f.read(16))[2]
            if n < 160:
                raise Fail(f"uimask.bin: {n} textures, expected 160 or more")
        if st == "vis":   # vis.bin only works with the light.bin it was made from
            t = self.state.get("vis", {}).get("light")
            if t and t != self.digest("light.bin"):
                raise Fail("vis.bin was made with a different light.bin")
        if st == "texlz":   # compressed copy of the others: the engine cannot notice new content of the same size, so the date decides
            when = os.path.getmtime(self.out + "/texlz.bin")
            for f in ("smalltex.bin", "worldtex.bin", "look.bin"):
                if os.path.exists(f"{self.out}/{f}") and os.path.getmtime(f"{self.out}/{f}") > when:
                    raise Fail(f"{f} is newer than texlz.bin")
            if any(os.path.getmtime(f) > when for f in glob.iglob(glob.escape(self.out) + "/Tex/**/*.pktx", recursive=True)):
                raise Fail("a texture in Tex/ is newer than texlz.bin")
        return r

    def digest(self, name):
        h = hashlib.sha1()
        with open(f"{self.out}/{name}", "rb") as f:
            for b in iter(lambda: f.read(1 << 20), b""):
                h.update(b)
        return h.hexdigest()[:16]

    # ---- state
    def key(self, st):
        """Changes if the game, this stage's format version or the result of a stage it depends on changes."""
        s = [self.game_key, STAGES[st][3]() if STAGES[st][3] else 0]
        for d in STAGES[st][1]:
            s.append((d, self.state.get(d, {}).get("done", "")))
        return hashlib.sha1(repr(s).encode()).hexdigest()[:16]

    def ready(self, st):
        """(ready, reason)"""
        e = self.state.get(st)
        if not e:
            return False, "not done"
        if e["key"] != self.key(st):
            return False, "outdated (the game, the format or an earlier stage changed)"
        name = STAGES[st][4]
        if name and "size" in e and os.path.exists(f"{self.out}/{name}") and os.path.getsize(f"{self.out}/{name}") != e["size"]:
            return False, f"{name} changed size (truncated or replaced)"
        try:
            return True, self.check(st)
        except Fail as x:
            return False, str(x)

    def mark(self, st):
        names = STAGES[st][4]
        done = self.digest(names) if names else self.key(st)   # single file: by content; folders: by key
        self.state[st] = {"key": self.key(st), "done": done}
        if names:
            self.state[st]["size"] = os.path.getsize(f"{self.out}/{names}")
        if st == "vis":
            self.state[st]["light"] = self.digest("light.bin")
        with open(self.state_file + ".part", "w", encoding="utf-8") as f:
            json.dump(self.state, f, indent=1)
        os.replace(self.state_file + ".part", self.state_file)

    def stage(self, st):
        self.log = f"{self.tmp}/log_{st}.txt"
        open(self.log, "w").close()
        t0 = time.time()
        getattr(self, "do_" + st)()
        r = self.check(st)
        if self.a.filter and st in ("tex", "video"):
            print(f"   partial (--filter): {r}")
            return
        self.mark(st)
        print(f"   ok: {r} ({time.time() - t0:.0f} s)", flush=True)


# stage: (description, depends on, measured order of magnitude, format version, single file)
STAGES = {
    "schema": ("reflection tables from the executable", [], "up to 1 min", None, "schema.bin"),
    "tex": ("BC7/BC5/float textures -> DXT", [], "up to 1 min", None, None),
    "video": ("85 videos -> H.264 960x540", [], "2 min", None, None),
    "font": ("basic fonts", [], "seconds", None, None),
    "lang": ("ja/zh/ko/th fonts", ["schema"], "up to 1 min", None, None),
    "look": ("color tables", ["schema"], "seconds", lambda: define("pk_lookdata.h", "PK_LOOKDATA_VERSION"), "look.bin"),
    "collide": ("collision", ["schema"], "seconds", lambda: define("pk_collide.h", "PK_COLLIDE_VERSION"), "collide.bin"),
    "light": ("lighting, reduced meshes and visible triangles", ["schema"], "2 min", lambda: define("pk_light.h", "PK_LIGHT_VERSION"), "light.bin"),
    "worldtex": ("scenery textures", ["schema", "tex"], "up to 1 min", lambda: define("pk_texpack.h", "PK_TEXPACK_VERSION"), "worldtex.bin"),
    "smalltex": ("character, card and screen textures", ["schema", "tex"], "up to 1 min", lambda: define("pk_texpack.h", "PK_TEXPACK_VERSION"),
                 "smalltex.bin"),
    "uimask": ("visible parts of the UI", ["schema", "tex", "font", "smalltex"], "seconds",
               lambda: define("pk_uimask.h", "PK_UIMASK_VERSION"), "uimask.bin"),
    "vis": ("per-cell visibility", ["schema", "light", "collide"], "seconds", lambda: define("pk_vis.h", "PK_VIS_VERSION"), "vis.bin"),
    "texlz": ("all textures in one compressed file", ["schema", "tex", "worldtex", "smalltex", "look"], "seconds",   # always last
              lambda: (define("pk_texlz.h", "PK_TEXLZ_VERSION"), define("pk_texpack.h", "PK_TEXPACK_VERSION"),
                       define("pk_lookdata.h", "PK_LOOKDATA_VERSION")), "texlz.bin"),
}

# what the game needs on the Vita once texlz.bin is ready
VITA = ("schema.bin", "light.bin", "collide.bin", "vis.bin", "uimask.bin", "worldtex.bin", "texlz.bin", "Font", "Movie")


HOWTO = """How to copy to the PS Vita

1. On the Vita, open VitaShell and press SELECT to connect it by USB (if it opens FTP instead, change it with START).
2. Copy the "data" folder{vpk} from here to the root of the memory card that shows up on the PC. If Windows asks, merge the folders;
   your save is not touched.
3. {inst}

These files come from your own copy of the game: do not share them.
"""
HOWTO_NAME = "HOW_TO_COPY.txt"   # also tells that the folder was made by this script


def place(src, dst):
    """Puts src at dst without using more disk space if possible (hard link; a copy on another drive or file system)."""
    if os.path.exists(dst):
        if os.path.samefile(src, dst):
            return
        a, b = os.stat(src), os.stat(dst)
        if a.st_size == b.st_size and abs(a.st_mtime - b.st_mtime) < 2:
            return
        os.remove(dst)
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    try:
        os.link(src, dst)
    except OSError:
        if shutil.disk_usage(os.path.dirname(dst)).free < os.path.getsize(src) + (50 << 20):
            raise Fail(f"not enough free space for {dst}")
        shutil.copy2(src, dst + ".part")
        os.replace(dst + ".part", dst)


def pack(c, dest, vpk):
    """Builds the folder whose contents go to the root of ux0:."""
    howto = f"{dest}/{HOWTO_NAME}"
    if os.path.isdir(dest) and os.listdir(dest) and not os.path.exists(howto):
        raise Fail(f"{dest} already exists and was not made by this script; use --vita with another folder")
    base = dest + "/data/pukey"
    want = {f"{base}/Paks/{f}": f"{c.paks}/{f}" for f in PAK_FILES}
    for n in VITA:
        src = f"{c.out}/{n}"
        if os.path.isdir(src):
            for f in glob.glob(glob.escape(src) + "/**/*", recursive=True):
                if os.path.isfile(f) and not f.endswith((".part", ".part.mp4")):
                    want[f"{base}/conv/{os.path.relpath(f, c.out)}".replace("\\", "/")] = f
        elif n != "vis.bin" or c.ready("vis")[0]:   # vis.bin is optional
            want[f"{base}/conv/{n}"] = src
    if vpk:
        want[f"{dest}/pukey_vita.vpk"] = vpk
    os.makedirs(dest, exist_ok=True)
    with open(howto, "w", encoding="utf-8", newline="\r\n") as f:
        f.write(HOWTO.format(vpk=" and pukey_vita.vpk" if vpk else "",
                             inst="In VitaShell, open ux0: and install pukey_vita.vpk (only the first time or when it changes)." if vpk else
                             "Download pukey_vita.vpk from the project's Releases page, copy it too and install it with VitaShell."))
    keep = {os.path.normcase(os.path.normpath(p)) for p in want}
    for f in glob.glob(glob.escape(base) + "/**/*", recursive=True):   # leftovers of an earlier run
        if os.path.isfile(f) and os.path.normcase(os.path.normpath(f)) not in keep:
            os.remove(f)
    for dst, src in want.items():
        place(src, dst)
    bad = [d for d, s in want.items() if os.path.getsize(d) != os.path.getsize(s)]
    if bad:
        raise Fail(f"{bad[0]} was not copied correctly")
    return len(want), sum(os.path.getsize(d) for d in want) / 1048576


def pick(txt, opt):
    r = [x.strip() for x in txt.split(",") if x.strip()]
    for x in r:
        if x not in STAGES:
            sys.exit(f"[ERROR] {opt}: there is no stage '{x}'. Stages: {', '.join(STAGES)}")
    return r


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--game", help="game folder (default: PK_GAME or the Steam libraries)")
    ap.add_argument("--out", default=os.path.join(ROOT, "data_out"))
    ap.add_argument("--msys2", help="MSYS2 root (default: PK_MSYS2 or C:/msys64)")
    ap.add_argument("--only", default="")
    ap.add_argument("--skip", default="")
    ap.add_argument("--filter", default="")
    ap.add_argument("--vita", default="")
    ap.add_argument("--vpk", default="")
    ap.add_argument("--jobs", type=int, default=3, help="videos at the same time")
    ap.add_argument("--threads", type=int, default=max(1, (os.cpu_count() or 4) - 2), help="processors used by the vis stage")
    for x in ("list", "check", "force", "adopt", "compute-vis", "ask"):
        ap.add_argument("--" + x, action="store_true")
    a = ap.parse_args()
    only, skip = pick(a.only, "--only"), pick(a.skip, "--skip")

    paks = pk_paths.find_paks(a.game)
    while a.ask and not paks:
        print(f"Game not found{' in ' + a.game if a.game else ' in your Steam libraries'}.\n"
              f"Drag the game folder ({NAME}) into this window and press Enter (or just Enter to quit):")
        try:
            a.game = input("> ").strip().strip('"')
        except EOFError:
            a.game = ""
        if not a.game:
            break
        paks = pk_paths.find_paks(a.game)
    if not paks:
        sys.exit(f"[ERROR] game not found{' in ' + a.game if a.game else ' in the Steam libraries'}. Use --game with the folder that has "
                 f"{NAME}.exe; it must contain {pk_paths.SUB_PAKS}/{PAK_FILES[1]}")
    miss = [f for f in PAK_FILES if not os.path.exists(f"{paks}/{f}")]
    if miss:
        sys.exit(f"[ERROR] missing in {paks}: {', '.join(miss)} (verify the game files in Steam)")
    out = os.path.abspath(a.out)
    vita = os.path.abspath(a.vita or os.path.join(os.path.dirname(out), "copy_to_vita")).replace("\\", "/")
    if a.vpk and not os.path.isfile(a.vpk):
        sys.exit(f"[ERROR] VPK not found: {a.vpk}")
    vpk = a.vpk or next((p for p in (ROOT + "/pukey_vita.vpk", ROOT + "/build/pukey_vita.vpk") if os.path.isfile(p)), "")
    for p in (paks, out, ROOT):
        if not p.isascii() and sys.getwindowsversion().build < 18362:   # tools/pc/utf8.manifest needs Windows 10 1903
            sys.exit(f"[ERROR] path with non-ASCII characters: {p}\n       the C converters cannot open it; use an ASCII-only folder")
    if os.path.normcase(out).startswith(os.path.normcase(os.path.dirname(os.path.dirname(os.path.normpath(paks))))):
        sys.exit("[ERROR] the output cannot be inside the game folder")
    print(f"game:   {paks}\noutput: {out}")
    if any(os.path.getsize(f"{paks}/{f}") != n for f, n in TESTED.items()):
        print("[WARNING] this is not the game version the port was tested with (1.0.2): it may fail or miss content")
    if len(vita) > VITA_MAX:   # Windows Explorer could not copy the result to the Vita
        sys.exit(f"[ERROR] the folder path is too long ({len(vita)} characters): {vita}\n"
                 "        Move the converter to a shorter one, such as C:\\PukeyVita, and run it again.")
    if not (a.list or a.check):
        os.makedirs(os.path.join(out, "_tmp"), exist_ok=True)
    c = Conv(a, paks, short_path(out) if os.path.isdir(out) else out)

    if a.list or a.check:
        bad = 0
        for st, (desc, dep, t, _, _) in STAGES.items():
            if a.list:
                ok, why = c.ready(st)
            else:
                try:
                    ok, why = True, c.check(st)
                except Fail as x:
                    ok, why = False, str(x)
            bad += not ok
            print(f"  [{'ok' if ok else '--'}] {st:9s} {desc} ({t}): {why}")
        sys.exit(1 if a.check and bad else 0)

    if shutil.disk_usage(out).free < FREE_MB << 20:
        sys.exit(f"[ERROR] less than {FREE_MB} MB free in {out}")
    want = [s for s in STAGES if s not in skip]
    if only:
        need = set(only)
        for s in reversed(STAGES):
            if s in need:
                need |= set(STAGES[s][1])
        want = [s for s in STAGES if s in need and s not in skip]
    sys.path.insert(0, os.path.join(ROOT, ".pylib"))
    if {"font", "lang"} & set(want) and not importlib.util.find_spec("fontTools"):
        sys.exit(f"[ERROR] fontTools is missing from this Python ({sys.executable}):\n       \"{sys.executable}\" -m pip install fonttools")
    try:
        c.tools()
        for i, st in enumerate(want, 1):
            print(f"[{i}/{len(want)}] {st}: {STAGES[st][0]}", flush=True)
            ok, why = c.ready(st)
            if ok and not (a.force and (not only or st in only)) and not (st == "vis" and a.compute_vis and "vis" in only):
                print(f"   already done: {why}")
                continue
            if a.adopt and st not in c.state:
                try:
                    r = c.check(st)
                    c.mark(st)
                    print(f"   accepted as is: {r}")
                    continue
                except Fail as x:
                    print(f"   cannot be accepted ({x}); redoing")
            try:
                c.stage(st)
            except Skipped as x:
                print(f"   skipped: {x}")
    except Fail as x:
        sys.exit(f"[ERROR] stage stopped: {x}\nFix it and run the same command again: it resumes from this stage.")
    except KeyboardInterrupt:
        sys.exit("\ninterrupted; run the same command again to resume from this stage")
    left = [s for s in STAGES if not c.ready(s)[0]]
    if [s for s in left if s != "vis"]:
        print(f"finished; still missing: {', '.join(left)}. Run again without --only/--skip/--filter to get the folder to copy to the Vita.")
        return
    print("building the folder to copy to the Vita...", flush=True)
    try:
        n, mb = pack(c, vita, vpk)
    except (Fail, OSError) as x:
        sys.exit(f"[ERROR] {x}\nThe conversion itself is done; run the same command again to retry only this step.")
    print(f"\ndone: {n} files, {mb:.0f} MB in\n\n  {os.path.normpath(vita)}\n\nPaste its contents into the root of the Vita memory card (ux0:); see {HOWTO_NAME} there.")
    if not vpk:
        print("The VPK is not in it: download pukey_vita.vpk from the project's Releases page.")
    if a.ask:
        os.startfile(os.path.normpath(vita))
    if left:
        print("vis.bin (optional) was not made: the game runs, but draws more than needed while walking.")


if __name__ == "__main__":
    main()
