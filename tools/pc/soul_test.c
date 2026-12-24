/* Almas e chaves (pk_soul): catalogo, sorteios de vitoria/derrota por nivel, compra e tudo o que ela muda.
 * uso: soul_test <utoc> <global.utoc> <schema.bin> */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pk_resume.h"
#include "pk_soul.h"

static int g_unlock, g_rank;
static int ref(void *u, int kind, const char *path)
{
    (void)u; (void)kind;
    const char *p = strrchr(path, '_');
    return p ? atoi(p + 1) : -1;
}
static void unlock(void *u, int id) { (void)u; (void)id; g_unlock++; }
static void rank_up(void *u, int id, int r) { (void)u; (void)id; (void)r; g_rank++; }

#define CHECK(c, ...) do { if (!(c)) { fail++; printf("[FALHA] " __VA_ARGS__); printf("\n"); } } while (0)

int main(int argc, char **argv)
{
    if (argc < 4) return 1;
    static PkIoStore ios, g;
    static PkSchema s;
    static PkSoulSys ss;
    int fail = 0;
    if (pk_ios_open(&ios, argv[1]) != 0 || pk_ios_open(&g, argv[2]) != 0 || pk_schema_load(&s, argv[3], &g) != 0) return 1;
    PkSoulHost h = { NULL, ref, unlock, rank_up };
    if (pk_soul_init(&ss, &s, &ios, &h) != 0) { printf("catalogo\n"); return 1; }
    printf("%d almas, %d chaves\n", ss.ndef, ss.nkey);
    for (int k = 0; k < ss.nkey; k++) printf("  chave %s ponto %d\n", ss.key[k].id, ss.key[k].spot);
    for (int lv = 1; lv <= 5; lv++)
        for (int win = 0; win < 2; win++) {
            int hits[PK_SOUL_MAX] = { 0 }, tot = 0, bad = 0;
            PkSoulCtx c = { lv, 1, 2, 3, 80, { 3, 6, 9, 12 }, 4, 0 };
            pk_soul_reset(&ss);
            for (int seed = 0; seed < 500; seed++) {
                pk_soul_draw(&ss, &c, win, (uint32_t)seed);
                int seen[PK_SOUL_MAX] = { 0 }, n = 0;
                for (int p = 0; p < PK_SOUL_SPOTS; p++) {
                    int a = ss.assign[p];
                    if (!a) continue;
                    n++;
                    hits[a - 1]++;
                    bad += seen[a - 1]++ != 0 || !pk_soul_eligible(&ss, a - 1, &c);
                }
                tot += n;
            }
            CHECK(!bad, "nivel %d win %d: %d repetidas/inelegiveis", lv, win, bad);
            printf("nivel %d %s: %.2f por busca;", lv, win ? "vitoria" : "derrota", tot / 500.0);
            for (int i = 0; i < ss.ndef; i++) if (hits[i]) printf(" %s=%d", ss.def[i].id + 6, hits[i]);
            printf("\n");
        }
    /* LUST01 so aparece com a dica do quarto da Fam */
    pk_soul_reset(&ss);
    int lust = pk_soul_find_asset(&ss, "/Game/Bacchus/Gameplay/MainGame/Soul/DA_Soul_Unique_Lust01");
    PkSoulCtx lc = { 5, 1, 2, 3, 80, { 3, 6, 9, 12 }, 4, 0 };
    CHECK(lust >= 0 && !pk_soul_eligible(&ss, lust, &lc), "LUST01 sem a dica");
    lc.tips = 1u << PK_TIP_LUST;
    CHECK(lust >= 0 && pk_soul_eligible(&ss, lust, &lc), "LUST01 com a dica");
    /* busca em andamento: ida e volta pelo save */
    {
        static PkSave sv;
        int was[PK_SOUL_SPOTS];
        PkResume a = { 1, 3, 4, 2, { { 20, 5 }, { 23, -1 } }, { 1, 0 } }, b;
        pk_save_default(&sv);
        CHECK(pk_resume_apply(&sv, &ss, &b) != 0, "save sem busca");
        pk_soul_draw(&ss, &lc, 1, 1234);
        memcpy(was, ss.assign, sizeof(was));
        pk_resume_export(&sv, &ss, &a);
        memset(ss.assign, 0, sizeof(ss.assign));
        CHECK(pk_resume_apply(&sv, &ss, &b) == 0 && !memcmp(was, ss.assign, sizeof(was)) && b.win == 1 && b.left == 3 &&
              b.fam_alcohol == 4 && b.nrab == 2 && b.rab[0].memo == 5 && b.rab[1].memo == -1 && b.found[0] && !b.found[1],
              "retomada da busca");
    }
    pk_soul_reset(&ss);
    for (int i = 0; i < ss.ndef; i++) {
        const PkSoulDef *d = &ss.def[i];
        if (getenv("PK_HASH")) printf("%s 0x%08x %s\n", d->id, (unsigned)d->hash, d->asset);
        int cost = pk_soul_cost(&ss, i);
        uint32_t own = ss.owned;
        CHECK(pk_soul_find_hash(&ss, d->hash) == i, "hash repetido: %s", d->id);
        CHECK(cost <= 0 || !pk_soul_can_acquire(&ss, i, cost - 1), "%s comprada sem moedas", d->id);
        CHECK(pk_soul_can_acquire(&ss, i, cost), "%s nao compravel com %d", d->id, cost);
        g_unlock = g_rank = 0;
        pk_soul_acquire(&ss, i);
        CHECK(ss.count[i] == 1 && g_unlock >= d->ndrink && g_rank == d->nskill, "%s: efeitos", d->id);
        CHECK(!d->nkey || ss.owned != own, "%s nao deu a chave", d->id);
    }
    printf("todas compradas: alcool +%d, trocas +%d, mao +%d, chaves 0x%x, pendentes %d\n", ss.p_alc, ss.p_free, ss.p_hand,
           (unsigned)ss.owned, ss.npend);
    pk_soul_begin_round(&ss);
    printf("rodada: alcool %+d, trocas %+d, moedas x%.1f, exigencia %+d\n", ss.r_alc, ss.r_free, (double)ss.r_coin, ss.r_off);
    pk_soul_free(&ss);
    printf(fail ? "%d falha(s)\n" : "OK\n", fail);
    return fail != 0;
}
