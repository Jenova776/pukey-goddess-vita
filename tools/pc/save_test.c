/* Save: le um v1/v2, grava na versao atual e rele. Uso: save_test <antigo.dat> <saida.dat> [chaves [finais dicas quadros]]
 * Ambiente (com 'chaves'): PK_LV nivel, PK_NIGHT OneNightCount, PK_FAMROOM=1 Fam no quarto, PK_MORNING=1,
 * PK_SOULS=<hash 0x..,...> almas obtidas, PK_DRINKS=<id,...> bebidas, PK_RANKS=<id:rank,...>, PK_SRCH=win|lose busca salva,
 * PK_SPOT=<ponto:hash> alma sorteada nela, PK_COINS=<n>, PK_HAND=<id,...> mao, PK_ALCMAX=<n>.
 * chaves (bits): so grava um save de teste com essas chaves obtidas; finais/dicas/quadros = mascaras (com Fam ja vencida) */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pk_save.h"

/* recorta 'a' no formato de cada versao antiga: tem que abrir, com os campos novos zerados */
static int old_versions(const PkSave *a, const char *path)
{
    static const uint16_t k_size[7] = { 0, 112, 128, 132, 700, 720, 724 };
    int ok = 1;
    for (uint32_t v = 1; v <= 6; v++) {
        uint8_t b[sizeof(PkSave)];
        uint32_t h = 2166136261u, n = k_size[v] - 4u;
        memcpy(b, a, n);
        memcpy(b + 4, &v, 4);
        for (uint32_t i = 0; i < n; i++) h = (h ^ b[i]) * 16777619u;
        memcpy(b + n, &h, 4);
        FILE *f = fopen(path, "wb");
        if (!f) return 0;
        fwrite(b, 1, n + 4, f);
        fclose(f);
        PkSave c;
        int r = pk_save_load(&c, path);
        int good = r == 0 && c.version == PK_SAVE_VERSION && c.coins == a->coins && c.total_xp == a->total_xp &&
                   !c.morning_talk && !c.srch_on && !c.one_night && !c.reserved[PK_SAVE_RESERVED - 1] &&
                   c.tips_mask == (v >= 5 ? a->tips_mask : 0u) && c.fam_in_room == (v >= 5 ? a->fam_in_room : 0) &&
                   c.lp1 == (v >= 3 ? a->lp1 : 0) && c.skill_seen[3] == (v >= 2 ? a->skill_seen[3] : 0);
        if (!good) printf("v%u: FALHOU (%d)\n", (unsigned)v, r);
        ok &= good;
    }
    printf("v1 a v6: %s\n", ok ? "OK" : "FALHOU");
    return ok;
}

int main(int argc, char **argv)
{
    if (argc < 3) return 2;
    PkSave a, b;
    int r = pk_save_load(&a, argv[1]);
    printf("entrada: %d lv=%d rodada=%d moedas=%d xp=%d mao=%d v=%u\n", r, a.game_level, a.cleared_round, a.coins, a.total_xp,
           a.nhand, (unsigned)a.version);
    if (getenv("PK_LV")) a.game_level = atoi(getenv("PK_LV"));   /* visual por nivel */
    if (argc > 3) {
        a.keys_owned = a.keys_ever = (uint32_t)atoi(argv[3]);
        const char *e;
        if ((e = getenv("PK_NIGHT"))) a.one_night = atoi(e);
        if (getenv("PK_FAMROOM")) a.fam_in_room = 1;
        if (getenv("PK_MORNING")) a.morning_talk = 1;
        char *q;
        if ((e = getenv("PK_SOULS")))
            for (int i = 0; *e && i < PK_SAVE_MAX_SOULS; i++) {
                a.soul_hash[i] = (uint32_t)strtoul(e, &q, 0);
                a.soul_count[i] = 1;
                e = *q ? q + 1 : q;
            }
        if ((e = getenv("PK_DRINKS")))
            while (*e && a.nunlocked < PK_SAVE_MAX_DRINKS) { a.unlocked_ids[a.nunlocked++] = (int32_t)strtol(e, &q, 10); e = *q ? q + 1 : q; }
        if ((e = getenv("PK_RANKS")))
            while (*e) {
                int id = (int)strtol(e, &q, 10), rk = *q ? (int)strtol(q + 1, &q, 10) : 0;
                if (id > 0 && id < PK_SAVE_MAX_SEEN) a.skill_ranks[id] = (uint8_t)rk;
                e = *q ? q + 1 : q;
            }
        if ((e = getenv("PK_HAND")))
            for (a.nhand = 0; *e && a.nhand < PK_SAVE_MAX_HAND; e = *q ? q + 1 : q) a.hand_ids[a.nhand++] = (int)strtol(e, &q, 10);
        if ((e = getenv("PK_SRCH"))) { a.srch_on = 1; a.srch_win = e[0] == 'w'; a.srch_left = 2; }
        if ((e = getenv("PK_SPOT"))) {
            int sp = (int)strtol(e, &q, 0);
            if (*q == ':' && sp >= 0 && sp < PK_SAVE_MAX_SPOTS) a.srch_soul[sp] = (uint32_t)strtoul(q + 1, NULL, 0);
        }
        if ((e = getenv("PK_ALCMAX"))) a.alc_bonus = atoi(e);   /* PersistentAlcoholMaxBonus */
        if ((e = getenv("PK_COINS"))) a.coins = atoi(e);
        if ((e = getenv("PK_XP"))) a.total_xp = atoi(e);
        if ((e = getenv("PK_LIVES"))) a.lp1 = atoi(e) + 1;   /* vidas restantes */
        if (argc > 6) {
            a.endings_mask = (uint32_t)strtoul(argv[4], NULL, 0);
            a.tips_mask = (uint32_t)strtoul(argv[5], NULL, 0);
            a.paintings_mask = (uint32_t)strtoul(argv[6], NULL, 0);
            a.fam_won_once = 1;
        }
        return r != 0 || pk_save_write(&a, argv[2]) != 0;
    }
    a.skill_seen[3] = 2;
    a.lp1 = 3;
    a.tips_mask = 0x1234;
    a.fam_in_room = 1;
    a.morning_talk = 1;
    a.one_night = 2;
    a.endings_run = 0x18;
    a.srch_on = a.srch_win = 1;
    a.srch_left = 3;
    a.srch_soul[33] = 0xdeadbeefu;
    a.srch_nrab = 2;
    a.srch_rab_memo[1] = -1;
    a.srch_rab_found[0] = 1;
    a.reserved[PK_SAVE_RESERVED - 1] = 7;
    if (r != 0 || pk_save_write(&a, argv[2]) != 0) return 1;
    r = pk_save_load(&b, argv[2]);
    int same = r == 0 && !memcmp(&a, &b, offsetof(PkSave, checksum));
    PkSave n = a;   /* novo jogo: fica so o que passa de uma partida para outra */
    n.total_xp = 77;
    pk_save_new_run(&n, 1);
    int keep = n.total_xp == 77 && n.difficulty == 1 && n.tips_mask == a.tips_mask && n.endings_mask == a.endings_mask &&
               n.skill_seen[3] == 2 && n.one_night == 2 && !n.srch_on && !n.fam_in_room && !n.endings_run && !n.nunlocked &&
               !n.soul_count[0] && n.game_level == 1 && !n.keys_owned;
    printf("novo jogo: %s\n", keep ? "OK" : "FALHOU");
    same &= keep & old_versions(&a, argv[2]);
    if (pk_save_write(&a, argv[2]) != 0) return 1;
    FILE *f = fopen(argv[2], "r+b");   /* corrompe 1 byte: tem que ser recusado */
    if (!f) return 1;
    fseek(f, 20, SEEK_SET);
    fputc(0x5A, f);
    fclose(f);
    int bk = pk_save_load(&b, argv[2]) == 0 && pk_save_source() == 2 && b.coins == a.coins;   /* o anterior (.bak) entra no lugar */
    char bak[300];
    snprintf(bak, sizeof(bak), "%s.bak", argv[2]);
    bk &= pk_save_write(&a, argv[2]) == 0 && pk_save_load(&b, bak) == 0;   /* o estragado vai para .ruim, nao por cima do .bak */
    remove(argv[2]);
    bk &= pk_save_load(&b, argv[2]) == 0 && pk_save_source() == 2;
    snprintf(bak, sizeof(bak), "%s.ruim", argv[2]);
    int bad = pk_save_load(&b, bak);
    remove(bak);
    pk_save_delete(argv[2]);
    bk &= pk_save_load(&b, argv[2]) == -2 && pk_save_write(&a, argv[2]) == 0 && pk_save_load(&b, argv[2]) == 0;
    printf("copia anterior: %s\n", bk ? "OK" : "FALHOU");
    same &= bk;
    printf("atual: %d igual=%d corrompido=%d\n%s\n", r, same, bad, same && bad == -5 ? "OK" : "FALHOU");
    return !(same && bad == -5);
}
