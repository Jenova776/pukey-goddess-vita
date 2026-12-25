#!/bin/bash
# Compila os testes de PC (gcc do MSYS2 UCRT64).
# Duas fases em paralelo (JOBS processos): 1) objetos, so os que mudaram (dependencias em .d); 2) executaveis.
# "bash tools/pc/build_pc.sh clean" recompila tudo (os warnings so aparecem ao compilar o arquivo).
export PATH="/ucrt64/bin:/usr/bin:$PATH"
cd "$(dirname "$0")/../.." || exit 1
mkdir -p build_pc
JOBS=${JOBS:-4}
export W="-O2 -Wall -Wextra"
[ "$1" = clean ] && rm -f build_pc/*.o build_pc/*.d

run() {   # imprime o comando que falhou; xargs devolve 123 se algum falhar
    eval "$1" || { echo "[ERROR] $1"; exit 1; }
}
export -f run
jobs_file=$(mktemp)

stale() {   # objeto fonte -> 0 se precisa compilar
    local o=$1 d=${1%.o}.d f
    [ -f "$o" ] && [ -f "$d" ] && [ ! "$2" -nt "$o" ] && [ ! tools/pc/build_pc.sh -nt "$o" ] || return 0
    for f in $(sed -e 's/^[^:]*://' -e 's/\\$//' "$d"); do
        [ -f "$f" ] && [ ! "$f" -nt "$o" ] || return 0
    done
    return 1
}
obj() {   # compilador flags fonte
    local o="build_pc/$(basename "${3%.*}").o"
    stale "$o" "$3" && echo "$1 $W $2 -Iinclude -MMD -MF ${o%.o}.d -c $3 -o $o" >> "$jobs_file"
}
obj g++ "-Isrc/ooz" src/ooz/kraken_port.cpp
obj g++ "-Isrc/ooz" src/ooz/pk_oodle.cpp
CORE="pk_file pk_iostore pk_prefetch pk_zen pk_pak pk_text pk_binka pk_ueba pk_uprops pk_smesh pk_material pk_scene pk_collide pk_player
      pk_bpclass pk_font pk_glyph pk_linebreak pk_uifonts pk_widget pk_progress pk_difficulty pk_confirm pk_settings pk_chobi pk_chooser pk_glass pk_hud pk_save
      pk_light pk_maingame pk_trick pk_trickui pk_dxt pk_gamemenu pk_tricklist pk_interact pk_soul pk_searchui pk_rabbit pk_tipslist pk_camfx pk_lookdata pk_mp4 pk_tour pk_proof pk_shot
      pk_comickey pk_resume pk_growth pk_run pk_mgext pk_board pk_overlay pk_scenefx pk_check pk_credits pk_cardburn pk_puke pk_liquid pk_fx pk_help pk_soulrow pk_trickfade pk_voicefx pk_uimask pk_vis pk_lz4 pk_texlz pk_install pk_bmfont pk_trophy pk_fammouth pk_notice"
for f in $CORE; do obj gcc "-std=c11" src/core/$f.c; done
# interface do jogo sobre um GL por software (ui_test com PK_GLR)
for f in src/gfx/pk_ui.c src/gfx/pk_uiw.c src/gfx/pk_texture.c src/gfx/pk_trophyui.c tools/pc/glsoft.c; do obj gcc "-std=gnu11 -Itools/pc/glstub -Itools/pc" $f; done
echo "[CC] $(wc -l < "$jobs_file") object(s), $JOBS in parallel"
tr '\n' '\0' < "$jobs_file" | xargs -0 -r -P "$JOBS" -I{} bash -c 'run "$1"' _ {} || { rm -f "$jobs_file"; exit 1; }

: > "$jobs_file"
windres tools/pc/utf8.rc -O coff -o build_pc/utf8_res.o || exit 1
exe() {   # nome "objetos" [flags no lugar de -Wextra]
    local n=$1 l="" f
    for f in $2; do l="$l build_pc/$f.o"; done
    echo "gcc ${3:-$W} -std=c11 -Iinclude tools/pc/$n.c$l build_pc/utf8_res.o -lstdc++ -lm -o build_pc/$n.exe && echo '[OK] $n'" >> "$jobs_file"
}
OOZ="kraken_port pk_oodle"
IOS="pk_file pk_iostore pk_prefetch pk_zen $OOZ"
PROPS="$IOS pk_uprops pk_smesh"
echo "g++ $W -Iinclude -Isrc/ooz tools/pc/revbits_test.cpp -o build_pc/revbits_test.exe && echo '[OK] revbits_test'" >> "$jobs_file"
exe ios_test "$IOS"
exe pak_test "pk_file pk_pak $OOZ"
exe text_test "$IOS pk_text"
exe tex_convert "$IOS" "-O2 -Wall"
exe binka_test "pk_binka"
exe ueba_test "$IOS pk_binka pk_ueba"
exe audio_test "$IOS pk_binka pk_ueba pk_voicefx"
exe umap_test "$PROPS pk_bpclass pk_material pk_scene pk_collide pk_player pk_interact pk_rabbit pk_widget pk_linebreak pk_text pk_font pk_pak"
exe glyph_test "$IOS pk_font pk_glyph pk_pak"
exe lb_test "$IOS pk_linebreak pk_font pk_pak"
exe wload_test "$PROPS pk_bpclass pk_widget pk_linebreak pk_text pk_font pk_pak"
exe font_test "$IOS pk_font pk_pak pk_text"
UI="$PROPS pk_hud pk_save pk_maingame pk_trick pk_trickui pk_glass pk_scene pk_material pk_widget pk_linebreak pk_uifonts pk_glyph pk_progress pk_difficulty pk_confirm pk_settings
    pk_chobi pk_chooser pk_bpclass pk_font pk_pak pk_text pk_gamemenu pk_tricklist pk_soul pk_searchui pk_rabbit pk_tipslist pk_camfx pk_comickey pk_resume pk_growth pk_run pk_mgext pk_board pk_overlay pk_scenefx pk_check pk_credits pk_cardburn pk_puke pk_liquid pk_fx pk_help pk_soulrow pk_trickfade pk_voicefx pk_trophy"
exe trophy_test "$UI"
exe mouth_test "$UI pk_fammouth pk_notice"
exe ui_test "$UI pk_trophyui pk_ui pk_uiw pk_uimask pk_texture glsoft pk_light pk_dxt pk_lz4 pk_texlz" "$W -Itools/pc/glstub"
exe save_test "pk_save pk_file"
exe tour_test "pk_tour pk_proof pk_shot"
exe install_test "pk_install pk_bmfont pk_file"
exe mp4_test "pk_mp4"
exe rabbit_test "pk_rabbit"
exe soul_test "$UI"
exe trick_test "$UI"
exe camp_test "$UI pk_interact pk_collide"
exe chooser_test "$PROPS pk_chooser"
exe glass_test "$PROPS pk_glass pk_scene pk_material pk_bpclass"
exe dxt_test "$IOS pk_dxt"
exe texlz_test "$PROPS pk_bpclass pk_material pk_scene pk_texture pk_light pk_dxt pk_lz4 pk_texlz pk_lookdata" "$W -Itools/pc/glstub"
exe shader_dump "$IOS"
exe light_bake "$PROPS pk_bpclass pk_material pk_scene pk_light pk_collide pk_player pk_vis pk_dxt pk_lookdata pk_lz4 pk_texlz" "$W -fopenmp -static"
tr '\n' '\0' < "$jobs_file" | xargs -0 -r -P "$JOBS" -I{} bash -c 'run "$1"' _ {}
rc=$?
rm -f "$jobs_file"
[ $rc -eq 0 ] && echo "[OK] build_pc"
exit $rc
