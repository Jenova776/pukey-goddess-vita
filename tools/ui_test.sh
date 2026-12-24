#!/bin/bash
# uso (bash do MSYS2): bash tools/ui_test.sh /Game/Bacchus/Art/UI/Title/WB_Title [saida_sem_ext] [animacao tempo]
export MSYS2_ARG_CONV_EXCL="*"
[ -f local.env ] && . ./local.env
P=${PK_GAME:?defina PK_GAME}/PUKEY_GODDESS_SHOT_TRICK/Content/Paks
mkdir -p w
OUT=${2:-w/ui_out}
./build_pc/ui_test.exe "$P/PUKEY_GODDESS_SHOT_TRICK-Windows.utoc" "$P/global.utoc" data_out/schema.bin data_out/Font "$1" "$OUT.ppm" $3 $4 > "$OUT.txt" 2>&1
echo "rc=$? -> $OUT.txt / $OUT.ppm"
