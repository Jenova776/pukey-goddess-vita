/* Progresso do jogador: ver pk_progress.h (enderecos das funcoes do executavel). */
#include "pk_progress.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pk_smesh.h"   /* pk_game_path_to_ios */
#include "pk_zen.h"

#ifdef __vita__
#include "pk_log.h"
#define PG_LOG pk_logf
#else
#define PG_LOG(...) (fprintf(stderr, __VA_ARGS__), fputc('\n', stderr))
#endif

#define LEVEL_TABLE "/Game/Bacchus/Gameplay/MainGame/DT_PlayerLevelStatus"

static int32_t rdi32(const uint8_t *p) { return (int32_t)((uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24); }

static int32_t field(const PkPropVal *v, int n, const char *name)
{
    const PkPropVal *f = pk_uprops_find(v, n, name);
    return f ? pk_prop_i32(f) : 0;
}

int pk_progress_load(PkProgress *p, const PkSchema *s, PkIoStore *ios)
{
    memset(p, 0, sizeof(*p));
    char ip[512];
    pk_game_path_to_ios(LEVEL_TABLE, ip, sizeof(ip));
    int idx = pk_ios_find(ios, ip);
    uint8_t *b = NULL;
    size_t n = 0;
    if (idx < 0 || pk_ios_read_all(ios, (uint32_t)idx, &b, &n) != 0) {
        PG_LOG("[PROG] tabela de niveis nao encontrada: %s", ip);
        return -1;
    }
    PkZenPackage z;
    int r = -2;
    if (pk_zen_parse(&z, b, n) == 0 && z.export_count > 0) {
        const PkZenExport *x = &z.exports[0];
        const uint8_t *q = b + z.header_size + x->serial_offset, *end = q + x->serial_size;
        int dt = pk_schema_find(s, "DataTable", 0), rt = pk_schema_find(s, "BCS_PlayerLevelTableRow", 1);
        int cnt = 0;
        const char *err = NULL;
        if (dt >= 0 && rt >= 0) q = pk_uprops_read(s, dt, q, end, NULL, 0, &cnt, &err);
        else q = NULL;
        /* UDataTable::Serialize: u32 0, i32 linhas; linha = FName + propriedades do RowStruct */
        if (q && q + 8 <= end) {
            int32_t rows = rdi32(q + 4);
            q += 8;
            r = 0;
            for (int i = 0; i < rows && q && q + 8 <= end; i++) {
                const char *nm = rdi32(q) >= 0 && (uint32_t)rdi32(q) < z.name_count ? z.names[rdi32(q)] : "?";
                q += 8;
                PkPropVal v[16];
                q = pk_uprops_read(s, rt, q, end, v, 16, &cnt, &err);
                if (!q) { r = -3; break; }
                int lv = atoi(nm);
                if (lv < 1 || lv > PK_PROGRESS_MAX_ROWS) { PG_LOG("[PROG] linha inesperada '%s'", nm); continue; }
                PkLevelRow *row = &p->rows[lv - 1];
                row->xp = field(v, cnt, "XPToThisLevel");
                row->xp_hard = field(v, cnt, "XPToThisLevelHard");
                row->alcohol_max = field(v, cnt, "AlcoholMax");
                row->trick_count = field(v, cnt, "TrickCount");
                row->hand_limit = field(v, cnt, "HandLimit");
                row->lp = field(v, cnt, "LP");
                row->soul_capacity = field(v, cnt, "SoulCapacity");
                row->soul_variety = field(v, cnt, "SoulVariety");
                if (lv > p->nrows) p->nrows = lv;
            }
            if (r == -3) PG_LOG("[PROG] erro lendo linha: %s", err ? err : "?");
        } else {
            PG_LOG("[PROG] DataTable ilegivel: %s", err ? err : "sem schema");
        }
        pk_zen_free(&z);
    }
    free(b);
    PG_LOG("[PROG] %d niveis (nivel 1: alcool %d, maos %d/%d, LP %d)", p->nrows, p->rows[0].alcohol_max,
           p->rows[0].trick_count, p->rows[0].hand_limit, p->rows[0].lp);
    /* teto opcional do nivel ([subsistema+0x2d0]+0x180) vem de um objeto de configuracao ainda nao lido */
    return r;
}

int pk_progress_max_level(const PkProgress *p)
{
    return p->nrows > 1 ? p->nrows : 1;   /* sem tabela o jogo usa 20 (0x14) */
}

static int32_t row_xp(const PkLevelRow *r, int difficulty)
{
    if (difficulty == PK_DIFF_HARD && r->xp_hard >= 0) return r->xp_hard;
    return r->xp;
}

int pk_progress_cumulative(const PkProgress *p, int difficulty, int32_t *out, int max)
{
    int n = pk_progress_max_level(p), k = 0;
    int32_t sum = 0;
    for (int lv = 1; lv <= n && k < max; lv++) {
        sum += row_xp(&p->rows[lv - 1], difficulty);
        out[k++] = sum;
    }
    return k;
}

int pk_progress_level_for_xp(const PkProgress *p, int32_t xp, int difficulty)
{
    int n = pk_progress_max_level(p), level = 1;
    int32_t sum = 0;
    for (int lv = 1; lv <= n; lv++) {
        sum += row_xp(&p->rows[lv - 1], difficulty);
        if (xp >= sum) level = lv;
        else break;
    }
    return level;
}

void pk_progress_preview(const PkProgress *p, int difficulty, PkDifficultyPreview *o)
{
    memset(o, 0, sizeof(*o));
    o->max_level = pk_progress_max_level(p);
    /* XP efetivo = XP do save x multiplicador da dificuldade (configuracao); jogo novo = 0 */
    o->effective_xp = p->total_xp;
    o->raw_xp = p->total_xp;
    int lv = pk_progress_level_for_xp(p, o->effective_xp, difficulty);
    if (lv > o->max_level) lv = o->max_level;
    if (lv < 1) lv = 1;
    o->level = lv;
    if (p->nrows < 1) return;
    const PkLevelRow *r = &p->rows[lv - 1], *b = &p->rows[0];
    o->alcohol_max = r->alcohol_max > 0 ? r->alcohol_max : 0;
    o->lp = r->lp;
    o->initial_hand = r->trick_count;
    o->hand_limit = r->hand_limit > 0 ? r->hand_limit : 0;
#define BONUS(a, c) ((a) - (c) > 0 ? (a) - (c) : 0)
    o->alcohol_bonus = BONUS(o->alcohol_max, b->alcohol_max);
    o->lp_bonus = BONUS(o->lp, b->lp);
    o->initial_hand_bonus = BONUS(o->initial_hand, b->trick_count);
    o->hand_limit_bonus = BONUS(o->hand_limit, b->hand_limit > 0 ? b->hand_limit : 0);
#undef BONUS
}
