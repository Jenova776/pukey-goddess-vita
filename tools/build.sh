#!/bin/bash
# Compila o VPK. Windows: chamado por tools/build.ps1 dentro do bash do MSYS2 (UCRT64). Precisa de VITASDK, cmake e ninja.
[ -n "$VITASDK" ] || { echo "[ERROR] set VITASDK (VitaSDK folder)"; exit 1; }
command -v cygpath > /dev/null && VITASDK=$(cygpath -u "$VITASDK")
export VITASDK
export PATH="$VITASDK/bin:/ucrt64/bin:/usr/bin:$PATH"
cd "$(dirname "$0")/.." || exit 1
cmake -B build -G Ninja -DCMAKE_TOOLCHAIN_FILE="$VITASDK/share/vita.toolchain.cmake" || exit 1
cmake --build build -j 4 2>&1 | tee build/build_output.txt
exit "${PIPESTATUS[0]}"
