#!/bin/bash
# Gera conv/vis.bin (visibilidade por celula, include/pk_vis.h). ~45 min com 4 threads. Rodar na raiz, no bash do MSYS2/Git.
# Refazer sempre que mudar light.bin, collide.bin, a cena, o movimento do jogador (pk_player) ou as cameras (k_main_rig, SetCameraOffset).
# uso: bash tools/vis_bake.sh <pasta dos Paks> <light.bin> <collide.bin> <saida vis.bin>
# Interrompido, continua do ultimo passo pronto (<saida>.passo); para comecar de novo, apague <saida>.passo. SCHEMA = schema.bin a usar.
set -e
export PYTHONUTF8=1 MSYS2_ARG_CONV_EXCL="*"
P=$1 L=$2 C=$3 O=$4 SCHEMA=${SCHEMA:-data_out/schema.bin} BAKE=${BAKE:-build_pc/light_bake.exe}
[ $# -eq 4 ] || { echo "usage: vis_bake.sh <Paks> <light.bin> <collide.bin> <output>"; exit 2; }
run() {   # o codigo de saida e o do light_bake, nao o do grep
    "$BAKE" "$P/PUKEY_GODDESS_SHOT_TRICK-Windows.utoc" "$P/global.utoc" "$SCHEMA" "$1" CELLS "$L" "$C" "${@:2}" > "$O.log" 2>&1 || {
        echo "[ERROR] light_bake failed:"; tail -5 "$O.log"; return 1; }
    grep "celulas de\|cameras\|vista\|MB\|releitura\|controle\|ERRO\|serve" "$O.log" || true
}
N=0 DONE=$(cat "$O.passo" 2>/dev/null || echo 0)
# passo <entrada> <saida final> <argumentos>: grava em <saida>.tmp e so entao troca
step() {
    N=$((N + 1))
    if [ "$N" -le "$DONE" ]; then return 0; fi
    echo "[VIS] step $N of 8"
    run "$O.tmp" "${@:2}"
    [ -s "$O.tmp" ] || { echo "[ERROR] step $N produced no file"; exit 1; }
    mv "$O.tmp" "$1"
    echo $N > "$O.passo"
}
step "$O.a" 2 4                             # cantos de 20 em 20 cm
step "$O.a" MAIS "$O.a" 45 7                # + 45 pontos sorteados por celula
step "$O.a" MAIS "$O.a" 60 11
for s in 21 22 23 24; do                    # so aprendizado: 9000 cameras, o que faltar entra
    step "$O.a" MAIS "$O.a" 0 $s
done
step "$O" MAIS "$O.a" 0 31 VIZINHAS         # cada celula leva tambem o que as 8 em volta veem
rm -f "$O.a"
run x TESTE "$O" "${TESTE:-4000}" 777       # mede com cameras novas (e um controle negativo)
rm -f "$O.passo" "$O.log"
