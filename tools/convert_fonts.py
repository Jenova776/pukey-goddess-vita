"""Extrai do .pak do jogo as faces .ufont usadas pela UI (Font_Main / Font_Heading e simbolos). Saida local, nunca redistribuir.
Uso: python tools/convert_fonts.py [--game pasta do jogo] [--out data_out/Font]   (precisa de build_pc/pak_test.exe e do fontTools)"""
import argparse
import os
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import pk_paths  # noqa: E402

SRC = pk_paths.NAME + "/Content/Bacchus/Gameplay/Font/"
FACES = ("Oswald-Medium/Oswald-Medium", "NotoSerif/NotoSerif-Black", "NotoSansSymbols/NotoSansSymbols", "promptfont/promptfont")
# fallback "SC" do Font_Main (NotoSerifSC-Black, 41 MB): so os simbolos que o Oswald nao tem
SC_RANGES = "2000-206F,2100-214F,2150-218F,2190-21FF,2460-24FF,2500-257F,2580-259F,25A0-25FF,2600-26FF,2700-27BF,FF01-FF5E"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--game")
    ap.add_argument("--out", default=os.path.join(pk_paths.ROOT, "data_out", "Font"))
    a = ap.parse_args()
    paks = pk_paths.find_paks(a.game)
    if not paks:
        sys.exit("[ERROR] game not found: use --game <folder> or the PK_GAME variable")

    def dump(face, dst):
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        r = subprocess.run([os.path.join(pk_paths.ROOT, "build_pc", "pak_test.exe"), f"{paks}/{pk_paths.NAME}-Windows.pak", "dump",
                            SRC + face + ".ufont", dst], capture_output=True, text=True, errors="replace")
        if r.returncode or not os.path.exists(dst):
            sys.exit(f"[ERROR] {face}: {(r.stdout + r.stderr).strip()[-300:]}")
        print(f"{dst}: {os.path.getsize(dst)} B")

    for face in FACES:
        dump(face, os.path.join(a.out, face + ".ufont"))
    sc = os.path.join(pk_paths.work_dir(), "NotoSerifSC-Black.ufont")
    dump("NotoSerifSC-Black/NotoSerifSC-Black", sc)
    sys.exit(subprocess.run([sys.executable, os.path.join(pk_paths.ROOT, "tools", "font_subset.py"), sc,
                             os.path.join(a.out, "NotoSerifSC-Black", "NotoSerifSC-Symbols.ufont"), SC_RANGES]).returncode)


if __name__ == "__main__":
    main()
