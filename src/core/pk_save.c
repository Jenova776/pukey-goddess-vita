#include "pk_save.h"
#include "pk_file.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>

static uint32_t fnv1a(const uint8_t *p, size_t n)
{
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; i++) {
        h ^= p[i];
        h *= 16777619u;
    }
    return h;
}

void pk_save_default(PkSave *sv)
{
    memset(sv, 0, sizeof(*sv));
    sv->magic = PK_SAVE_MAGIC;
    sv->version = PK_SAVE_VERSION;
    sv->coins = 100;
    sv->game_level = 1;
}

void pk_save_new_run(PkSave *sv, int difficulty)
{
    PkSave n;
    pk_save_default(&n);
    n.total_xp = sv->total_xp;
    n.difficulty = difficulty;
    n.endings_mask = sv->endings_mask;
    n.tips_mask = sv->tips_mask;
    n.tips_seen = sv->tips_seen;
    n.paintings_mask = sv->paintings_mask;
    n.one_night = sv->one_night;
    memcpy(n.skill_seen, sv->skill_seen, sizeof(n.skill_seen));
    memcpy(n.reserved, sv->reserved, sizeof(n.reserved));   /* quem usar decide se zera */
    *sv = n;
}

static int load_one(PkSave *sv, const char *path)
{
    pk_save_default(sv);
    if (!path || !path[0]) return -1;
    FILE *f = fopen(path, "rb");
    if (!f) return -2;
    PkSave tmp;
    size_t nr = fread(&tmp, 1, sizeof(tmp), f);
    fclose(f);
    if (nr < 8) return -3;
    if (tmp.magic != PK_SAVE_MAGIC || tmp.version < 1 || tmp.version > PK_SAVE_VERSION) return -4;
    /* versoes antigas: o checksum fica onde comeca o 1o campo novo */
    size_t body = tmp.version == 1 ? offsetof(PkSave, skill_seen)
                : tmp.version == 2 ? offsetof(PkSave, lp1)
                : tmp.version == 3 ? offsetof(PkSave, level_wins)
                : tmp.version == 4 ? offsetof(PkSave, tips_mask)
                : tmp.version == 5 ? offsetof(PkSave, tips_seen)
                : tmp.version == 6 ? offsetof(PkSave, morning_talk) : offsetof(PkSave, checksum);
    if (nr != body + sizeof(uint32_t)) return -3;
    uint32_t sum;
    memcpy(&sum, (const uint8_t *)&tmp + body, sizeof(sum));
    if (sum != fnv1a((const uint8_t *)&tmp, body)) return -5;
    if (tmp.version == 1) memset(tmp.skill_seen, 0, sizeof(tmp.skill_seen));
    if (tmp.version < 3) tmp.lp1 = 0;
    if (tmp.version < 4) {
        memset((uint8_t *)&tmp + offsetof(PkSave, level_wins), 0, sizeof(tmp) - offsetof(PkSave, level_wins));
        tmp.level_wins = tmp.cleared_round;   /* antes o contador zerava ao trocar de nivel */
    }
    if (tmp.version < 5)
        memset((uint8_t *)&tmp + offsetof(PkSave, tips_mask), 0, sizeof(tmp) - offsetof(PkSave, tips_mask));
    if (tmp.version < 6) tmp.tips_seen = 0;
    if (tmp.version < 7)
        memset((uint8_t *)&tmp + offsetof(PkSave, morning_talk), 0, sizeof(tmp) - offsetof(PkSave, morning_talk));
    tmp.version = PK_SAVE_VERSION;
    if (tmp.nhand < 0) tmp.nhand = 0;
    if (tmp.nhand > PK_SAVE_MAX_HAND) tmp.nhand = PK_SAVE_MAX_HAND;
    if (tmp.game_level < 1) tmp.game_level = 1;
    if (tmp.cleared_round < 0) tmp.cleared_round = 0;
    if (tmp.level_wins < 0) tmp.level_wins = 0;
    if (tmp.nunlocked < 0) tmp.nunlocked = 0;
    if (tmp.nunlocked > PK_SAVE_MAX_DRINKS) tmp.nunlocked = PK_SAVE_MAX_DRINKS;
    if (tmp.srch_nrab < 0 || tmp.srch_nrab > PK_SAVE_MAX_RAB) tmp.srch_nrab = 0;
    *sv = tmp;
    return 0;
}

static int g_from;
int pk_save_source(void) { return g_from; }

int pk_save_load(PkSave *sv, const char *path)
{
    static const char *const k_ext[] = { ".tmp", ".bak" };   /* o .tmp so sobra se a troca parou no meio: e o mais novo */
    char p[256];
    int r = load_one(sv, path);
    g_from = 0;
    for (int i = 0; r != 0 && path && path[0] && i < 2; i++) {
        snprintf(p, sizeof(p), "%s%s", path, k_ext[i]);
        if (load_one(sv, p) == 0) { g_from = i + 1; return 0; }
    }
    return r;
}

void pk_save_delete(const char *path)
{
    static const char *const k_ext[] = { "", ".tmp", ".bak" };
    char p[256];
    for (int i = 0; i < 3; i++) {
        snprintf(p, sizeof(p), "%s%s", path, k_ext[i]);
        remove(p);
    }
}

int pk_save_write(const PkSave *sv, const char *path)
{
    if (!sv || !path || !path[0]) return -1;
    PkSave tmp = *sv;
    tmp.magic = PK_SAVE_MAGIC;
    tmp.version = PK_SAVE_VERSION;
    tmp.checksum = fnv1a((const uint8_t *)&tmp, sizeof(tmp) - sizeof(tmp.checksum));
    PkSave old;   /* um save estragado (ou de versao mais nova) nao toma o lugar da copia boa */
    return pk_file_replace(path, &tmp, sizeof(tmp), load_one(&old, path) == 0 ? ".bak" : ".ruim");
}
