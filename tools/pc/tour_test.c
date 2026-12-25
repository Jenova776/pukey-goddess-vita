/* Teste automatico sem o jogo: percorre todos os trechos nas duas resolucoes com um relogio inventado e confere o relatorio; mais o QOI.
 * tour_test <relatorio> [log.txt do jogo]: com o log, mostra o que a tabela de recursos reconhece nele. */
#include "pk_proof.h"
#include "pk_shot.h"
#include "pk_tour.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_bad;
#define CHECK(c, ...) do { if (!(c)) { g_bad++; printf("FALHOU: "); printf(__VA_ARGS__); putchar('\n'); } } while (0)

static void run(PkTour *t, const char *rep, const char *opt, int want)
{
    uint64_t now = 1000;
    int n = 0;
    pk_tour_begin(t, rep, opt);
    while (pk_tour_seg(t)) {
        int pass = t->pass;
        pk_proof_line("[UIW] textura da UI falhou: /Game/x_12");
        pk_proof_line(pass ? "[TESTE] cena na resolucao pedida: 960x544" : "[TESTE] cena na resolucao pedida: 720x408");
        if (pass) pk_proof_line("[LOOK] nivel 3 pronto (partida) em 1 ms");
        else pk_proof_line("[PK] mundo carregado em 9 ms");
        pk_tour_enter(t);
        while (!pk_tour_frame(t, now += pass ? 20000 : 16667, PKT_GLASS)) { }
        pk_tour_next(t, "tempo completo");
        n++;
    }
    CHECK(n == want, "%s: %d trechos, esperado %d", opt, n, want);
}

static int qoi_ok(const uint8_t *px, int w, int h)   /* decodificador da especificacao */
{
    uint8_t *q = malloc(PK_QOI_MAX(w, h)), ix[64][4], c[4] = { 0, 0, 0, 255 };
    int n = pk_qoi_encode(px, w, h, q), at = 14, run = 0, ok = 1;
    memset(ix, 0, sizeof(ix));
    for (int i = 0; i < w * h && ok; i++) {
        if (run) run--;
        else {
            int b = q[at++];
            if (b == 0xFE) { memcpy(c, q + at, 3); at += 3; }
            else if (b >> 6 == 0) memcpy(c, ix[b], 4);
            else if (b >> 6 == 1) { c[0] += (b >> 4 & 3) - 2; c[1] += (b >> 2 & 3) - 2; c[2] += (b & 3) - 2; }
            else if (b >> 6 == 2) { int d = q[at++], g = (b & 63) - 32; c[0] += g - 8 + (d >> 4); c[1] += g; c[2] += g - 8 + (d & 15); }
            else run = b & 63;
            memcpy(ix[(c[0] * 3 + c[1] * 5 + c[2] * 7 + c[3] * 11) & 63], c, 4);
        }
        ok = c[3] == 255 && !memcmp(c, px + i * 4, 3);
    }
    ok = ok && at + 8 == n;
    free(q);
    return ok;
}

int main(int argc, char **argv)
{
    static PkTour t;
    if (argc < 2) return 2;
    int all = pk_tour_count();
    CHECK(all <= PK_TOUR_MAX, "trechos demais");
    run(&t, argv[1], "100 so=2-3", 4);
    CHECK(t.fps[0][1] > 59.0f && t.fps[0][1] < 61.0f && t.fps[1][2] > 49.0f && t.fps[1][2] < 51.0f && t.fps[0][0] == 0.0f, "FPS %f %f", t.fps[0][1], t.fps[1][2]);
    run(&t, argv[1], "uma so=2-3", 2);
    CHECK(t.npass == 1 && t.fps[0][2] > 59.0f && t.fps[1][2] == 0.0f, "uma resolucao: %f %f", t.fps[0][2], t.fps[1][2]);
    run(&t, argv[1], "", all * 2);
    int world = -1, l3 = -1, res = -1, mouth = -1;
    for (int i = 0; i < pk_proof_count(); i++) {
        const char *n = pk_proof_name(i, NULL);
        if (!strcmp(n, "carga do mundo")) world = i;
        if (!strcmp(n, "visual do nivel 3")) l3 = i;
        if (!strncmp(n, "resolucao", 9)) res = i;
        if (!strncmp(n, "boca", 4)) mouth = i;
    }
    CHECK(pk_proof_state(world, 0) == PK_PF_OK && pk_proof_state(world, 1) == PK_PF_BEFORE, "carga do mundo");
    CHECK(pk_proof_state(l3, 0) == PK_PF_NOTSEEN && pk_proof_state(l3, 1) == PK_PF_OK, "nivel 3");
    CHECK(pk_proof_state(res, 0) == PK_PF_OK && pk_proof_state(res, 1) == PK_PF_OK && pk_proof_state(mouth, 0) == PK_PF_NOTSEEN, "resolucao/boca");
    enum { W = 97, H = 61 };
    static uint8_t px[W * H * 4];
    for (int k = 0; k < 4; k++) {
        for (int i = 0; i < W * H * 4; i++) px[i] = i % 4 == 3 ? (uint8_t)rand() : (uint8_t)(k == 0 ? 0 : k == 1 ? rand() : k == 2 ? i / 40 : i / 300 % 7 * 30);
        CHECK(qoi_ok(px, W, H), "QOI %d", k);
    }
    if (argc > 2) {
        FILE *f = fopen(argv[2], "rb");
        char b[512];
        pk_proof_start();
        while (f && fgets(b, sizeof(b), f)) { b[strcspn(b, "\r\n")] = 0; pk_proof_line(b); }
        if (f) fclose(f);
        pk_proof_report(stdout, 1);
    }
    printf("tour_test: %d trechos, %d recursos, %d falha(s)\n", all, pk_proof_count(), g_bad);
    return g_bad ? 1 : 0;
}
