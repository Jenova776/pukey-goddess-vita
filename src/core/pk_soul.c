#include "pk_soul.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pk_rabbit.h"
#include "pk_trophy.h"
#include "pk_zen.h"

#ifdef __vita__
#include "pk_log.h"
#define SL_LOG pk_logf
#else
#define SL_LOG(...) (fprintf(stderr, __VA_ARGS__), fputc('\n', stderr))
#endif

#define GAME_PRE  "PUKEY_GODDESS_SHOT_TRICK/Content"
#define SOUL_PRE  GAME_PRE "/Bacchus/Gameplay/MainGame/Soul/DA_Soul_"
#define KEY_PRE   GAME_PRE "/Bacchus/Gameplay/MainGame/KeyItem/DA_KeyItem_"

/* EBCS_SearchModeInteractPointID (exe_enum.py) */
static const char *k_spot[PK_SOUL_SPOTS] = {
    "None", "BarEntrance", "BackRoomDoor", "Gramophone", "GramophoneBox", "BookPile", "WallMirror", "PaintingRight",
    "PaintingLeft", "Armor", "CounterShelf", "FamWallet", "ToiletMirror", "Stool", "DoorToToilet", "DoorToBar",
    "KeyItemSpot00", "KeyItemSpot01", "SpecialPoint00", "ToiletPainting", "", "", "", "", "", "", "FamRoomDoorInside",
    "FamRoomDocuments", "", "FamRoomMemo", "", "BarPainting", "FamRoomPainting", "ToiletPaintingDoorSide"
};

typedef struct {
    PkSoulSys    *ss;
    PkSchema     *s;
    PkZenPackage  z;
    uint8_t      *b;
} Ctx;

static uint32_t rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static uint32_t hash_id(const char *t)
{
    uint32_t h = 2166136261u;
    for (; *t; t++) h = (h ^ (uint8_t)*t) * 16777619u;
    return h;
}

/* ---------------------------------------------------------------- leitura dos assets */
static void name_at(const Ctx *c, const uint8_t *d, char *out, size_t cap)
{
    uint32_t i = rd32(d), num = rd32(d + 4);
    out[0] = 0;
    if (i >= c->z.name_count || !strcmp(c->z.names[i], "None")) return;
    if (num) snprintf(out, cap, "%.90s_%u", c->z.names[i], num - 1);
    else snprintf(out, cap, "%.100s", c->z.names[i]);
}

static void name_prop(const Ctx *c, const PkPropVal *v, int n, const char *prop, char *out, size_t cap)
{
    const PkPropVal *x = pk_uprops_find(v, n, prop);
    out[0] = 0;
    if (x && !x->zero && x->size >= 8) name_at(c, x->data, out, cap);
}

/* FText de StringTable: u32 flags, i8 11, FName tabela, FString chave */
static void text_prop(const PkPropVal *v, int n, const char *prop, char *out, size_t cap)
{
    const PkPropVal *x = pk_uprops_find(v, n, prop);
    out[0] = 0;
    if (!x || x->zero || x->size < 17 || x->data[4] != 11) return;
    int32_t len = (int32_t)rd32(x->data + 13);
    if (len <= 0 || (size_t)len + 17 > (size_t)x->size) return;
    snprintf(out, cap, "%.*s", (int)(len - 1), (const char *)x->data + 17);
}

static int ival(const PkPropVal *v, int n, const char *prop, int def)
{
    const PkPropVal *x = pk_uprops_find(v, n, prop);
    return x ? (int)pk_prop_i32(x) : def;
}

static int bval(const PkPropVal *v, int n, const char *prop, int def)
{
    const PkPropVal *x = pk_uprops_find(v, n, prop);
    return x ? pk_prop_bool(x) : def;
}

static int eval8(const PkPropVal *v, int n, const char *prop, int def)
{
    const PkPropVal *x = pk_uprops_find(v, n, prop);
    return x ? (x->zero ? 0 : x->data[0]) : def;
}

static int sub(const Ctx *c, const PkPropVal *v, int n, const char *prop, PkPropVal *o, int max)
{
    const PkPropVal *x = pk_uprops_find(v, n, prop);
    const char *err = NULL;
    int cnt = 0;
    if (!x || x->zero || !pk_uprops_read(c->s, x->p->stype, x->data, x->data + x->size, o, max, &cnt, &err)) return 0;
    return cnt;
}

static int arr(const Ctx *c, const PkPropVal *v, int n, const char *prop, const PkPropVal **x, const uint8_t **el, int max)
{
    *x = pk_uprops_find(v, n, prop);
    int k = *x && !(*x)->zero ? pk_prop_array(c->s, *x, el, max) : 0;
    if (k > max) {
        SL_LOG("[SOUL] %s: %d elementos, so %d lidos", prop, k, max);
        k = max;
    }
    return k < 0 ? 0 : k;
}

/* lista de SoftObject -> IDs (bebida/truque) */
static int refs(const Ctx *c, const PkPropVal *v, int n, const char *prop, int kind, int *out)
{
    const PkPropVal *x;
    const uint8_t *el[PK_SOUL_REFS];
    char p[128];
    int k = arr(c, v, n, prop, &x, el, PK_SOUL_REFS), o = 0;
    for (int i = 0; i < k; i++) {
        name_at(c, el[i], p, sizeof(p));
        int id = c->ss->host.ref ? c->ss->host.ref(c->ss->host.user, kind, p) : -1;
        if (id >= 0) out[o++] = id;
        else SL_LOG("[SOUL] %s: referencia %s nao encontrada", prop, p);
    }
    return o;
}

static int names(const Ctx *c, const PkPropVal *v, int n, const char *prop, char out[][32], int max)
{
    const PkPropVal *x;
    const uint8_t *el[PK_SOUL_REFS];
    int k = arr(c, v, n, prop, &x, el, max);
    for (int i = 0; i < k; i++) name_at(c, el[i], out[i], 32);
    return k;
}

static int spots(const Ctx *c, const PkPropVal *v, int n, const char *prop, uint8_t *out)
{
    const PkPropVal *x;
    const uint8_t *el[8];
    char t[96];
    int k = arr(c, v, n, prop, &x, el, 8), o = 0;
    for (int i = 0; i < k; i++) {
        name_at(c, el[i], t, sizeof(t));   /* enum em TArray = FName "EBCS_...::WallMirror" */
        const char *q = strstr(t, "::");
        int j = 1;
        for (q = q ? q + 2 : t; j < PK_SOUL_SPOTS && (!k_spot[j][0] || strcmp(k_spot[j], q)); j++) { }
        if (j < PK_SOUL_SPOTS) out[o++] = (uint8_t)j;
        else SL_LOG("[SOUL] ponto desconhecido %s", t);
    }
    return o;
}

static void read_soul(Ctx *c, const PkPropVal *v, int n)
{
    PkSoulSys *ss = c->ss;
    PkPropVal w[16], e[8];
    const PkPropVal *x;
    const uint8_t *el[8];
    char p[128];
    int k;
    if (ss->ndef >= PK_SOUL_MAX) { SL_LOG("[SOUL] mais de %d almas", PK_SOUL_MAX); return; }
    PkSoulDef *d = &ss->def[ss->ndef];
    memset(d, 0, sizeof(*d));
    name_prop(c, v, n, "SoulID", d->id, sizeof(d->id));
    if (!d->id[0]) return;
    d->hash = hash_id(d->id);
    d->enabled = (uint8_t)bval(v, n, "bIsEnabled", 1);
    d->category = (uint8_t)eval8(v, n, "Category", PK_SOUL_COMMON);
    d->appear = (uint8_t)eval8(v, n, "AppearOn", 0);
    d->coin = ival(v, n, "RequiredCoin", 0);
    d->weight = ival(v, n, "DrawWeight", 1);
    d->guaranteed = (uint8_t)bval(v, n, "bGuaranteedWhenAvailable", 0);
    name_prop(c, v, n, "DrawSeriesID", d->series, sizeof(d->series));
    text_prop(v, n, "SoulName", d->name, sizeof(d->name));
    text_prop(v, n, "DescriptionMain", d->desc, sizeof(d->desc));
    text_prop(v, n, "DescriptionSub", d->sub, sizeof(d->sub));
    text_prop(v, n, "AcceptDescription", d->accept, sizeof(d->accept));
    text_prop(v, n, "ChoiceAcceptText", d->yes, sizeof(d->yes));
    text_prop(v, n, "ChoiceRejectText", d->no, sizeof(d->no));
    name_prop(c, v, n, "IconFlipbook", d->icon, sizeof(d->icon));   /* SoftObjectPath: comeca pelo FName do pacote */
    name_prop(c, v, n, "MenuIconFlipbook", d->menu_icon, sizeof(d->menu_icon));
    name_prop(c, v, n, "AcquireScript", d->script, sizeof(d->script));
    d->nfixed = (uint8_t)spots(c, v, n, "FixedSpotCandidates", d->fixed);
    d->nsup = names(c, v, n, "SupersedesSoulIDs", d->sup, PK_SOUL_REFS);
    /* MakeInteractPointData 0x144e2ee00: campos de texto vazios caem nas chaves derivadas do SoulID */
    if (!d->name[0]) snprintf(d->name, sizeof(d->name), "%s_NAME", d->id);
    if (!d->sub[0]) snprintf(d->sub, sizeof(d->sub), "%s_TEXT", d->id);
    if (!d->desc[0]) snprintf(d->desc, sizeof(d->desc), "%s_010", d->id);
    if (!d->accept[0]) snprintf(d->accept, sizeof(d->accept), "%s_020", d->id);

    d->min_level = 1;
    if ((k = sub(c, v, n, "AppearCondition", w, 16)) > 0) {
        d->min_level = ival(w, k, "MinGameLevel", 1);
        d->wins = ival(w, k, "RequiredLevelWinCount", 0);
        d->special_drinks = ival(w, k, "RequiredUnlockedSpecialDrinkCount", 0);
        name_prop(c, w, k, "RequiredTipID", d->tip, sizeof(d->tip));
        d->nreq = names(c, w, k, "RequiredSoulIDs", d->req, PK_SOUL_REFS);
        int m = arr(c, w, k, "AllowedGameLevels", &x, el, 8);
        for (int i = 0; i < m; i++) d->level[d->nlevel++] = (uint8_t)rd32(el[i]);
    }
    if ((k = sub(c, v, n, "AcquireEffect", w, 16)) > 0) {
        d->ndrink = refs(c, w, k, "UnlockDrinks", PK_REF_DRINK, d->drink);
        d->nskill = refs(c, w, k, "RankUpSkillItems", PK_REF_SKILL, d->skill);
        d->rank_to = ival(w, k, "RankUpTo", 0);
        int m = arr(c, w, k, "GrantKeyItems", &x, el, PK_KEY_MAX);
        for (int i = 0; i < m; i++) {
            name_at(c, el[i], p, sizeof(p));
            int q = pk_soul_key_by_path(ss, p);
            if (q >= 0) d->key[d->nkey++] = q;
            else SL_LOG("[SOUL] %s: chave %s nao encontrada", d->id, p);
        }
    }
    if ((k = sub(c, v, n, "PassiveEffect", w, 16)) > 0) {
        d->p_alc = ival(w, k, "AlcoholMaxBonus", 0);
        d->p_free = ival(w, k, "FreeChangeCountBonus", 0);
        d->p_hand = ival(w, k, "HandLimitBonus", 0);
    }
    d->n_coin = 1.0f;
    if ((k = sub(c, v, n, "NextRoundEffect", w, 16)) > 0) {
        if ((x = pk_uprops_find(w, k, "CoinGainedMultiplier"))) d->n_coin = pk_prop_f32(x);
        d->n_free = ival(w, k, "FreeChangeCountBonus", 0);
        d->n_alc = ival(w, k, "AlcoholMaxBonus", 0);
        d->n_off = ival(w, k, "RequiredAlcoholOffset", 0);
        d->n_draw = ival(w, k, "DrawSkillItemCount", 0);
        for (int pass = 0; pass < 2; pass++) {
            int m = arr(c, w, k, pass ? "SpecialDrinkRateBoosts" : "DrawSkillItemCandidates", &x, el, PK_SOUL_REFS);
            for (int i = 0; i < m; i++) {
                int ec = 0;
                const char *err = NULL;
                if (!pk_uprops_read(c->s, x->p->kids[0].stype, el[i], x->data + x->size, e, 8, &ec, &err)) continue;
                name_prop(c, e, ec, pass ? "Drink" : "SkillItem", p, sizeof(p));
                int id = ss->host.ref ? ss->host.ref(ss->host.user, pass ? PK_REF_DRINK : PK_REF_SKILL, p) : -1;
                if (id < 0) { SL_LOG("[SOUL] %s: %s nao encontrado", d->id, p); continue; }
                if (pass) {
                    const PkPropVal *r = pk_uprops_find(e, ec, "RateMultiplier");
                    d->boost[d->nboost] = id;
                    d->boost_x[d->nboost++] = r ? pk_prop_f32(r) : 1.0f;
                } else {
                    d->card[d->ncard] = id;
                    d->card_w[d->ncard++] = ival(e, ec, "Weight", 1);
                }
            }
        }
    }
    ss->ndef++;
}

static void read_key(Ctx *c, const PkPropVal *v, int n, const char *path)
{
    PkSoulSys *ss = c->ss;
    char p[128];
    if (ss->nkey >= PK_KEY_MAX) return;
    PkKeyDef *k = &ss->key[ss->nkey];
    memset(k, 0, sizeof(*k));
    name_prop(c, v, n, "KeyItemID", k->id, sizeof(k->id));
    text_prop(v, n, "KeyItemName", k->name, sizeof(k->name));
    text_prop(v, n, "Description", k->desc, sizeof(k->desc));
    snprintf(k->path, sizeof(k->path), "%.111s", path);
    k->enabled = bval(v, n, "bIsEnabled", 1);
    k->spot = eval8(v, n, "DisplaySpotID", 0);
    k->ndrink = refs(c, v, n, "UnlockDrinksOnFirstGrant", PK_REF_DRINK, k->drink);
    name_prop(c, v, n, "GrantOnFamDefeatedBy", p, sizeof(p));
    k->grant_skill = p[0] && ss->host.ref ? ss->host.ref(ss->host.user, PK_REF_SKILL, p) : -1;
    ss->nkey++;
}

/* ate max arquivos por chamada, a partir de ss->ld_file; 1 = ainda falta */
static int load_dir(PkSoulSys *ss, PkSchema *s, PkIoStore *ios, const char *pre, const char *cls, int max)
{
    size_t pl = strlen(pre);
    PkPropVal *v = (PkPropVal *)malloc(48 * sizeof(*v));
    for (uint32_t f = ss->ld_file; v && f < ios->file_count; f++) {
        const char *ip = ios->files[f].path;
        size_t l = strlen(ip), n = 0;
        if (strncmp(ip, pre, pl) || l < 8 || strcmp(ip + l - 7, ".uasset")) continue;
        if (max-- <= 0) { ss->ld_file = f; free(v); return 1; }
        Ctx c = { .ss = ss, .s = s };
        if (pk_ios_read_all(ios, ios->files[f].toc_index, &c.b, &n) != 0) { SL_LOG("[SOUL] nao li %s", ip); continue; }
        if (pk_zen_parse(&c.z, c.b, n) == 0) {
            for (uint32_t e = 0; e < c.z.export_count; e++) {
                const PkZenExport *x = &c.z.exports[e];
                const char *cn = PK_ZEN_IMPORT_TYPE(x->class_index) == 1 ? pk_schema_script_name(s, x->class_index) : NULL;
                const char *err = NULL;
                const uint8_t *d = c.b + c.z.header_size + x->serial_offset;
                int cnt = 0;
                if (!cn || strcmp(cn, cls)) continue;
                if (!pk_uprops_read(s, pk_schema_find(s, cls, 0), d, d + x->serial_size, v, 48, &cnt, &err)) {
                    SL_LOG("[SOUL] %s ilegivel: %s", ip, err ? err : "?");
                    break;
                }
                if (pre[pl - 2] == 'l') {
                    int at = ss->ndef;
                    read_soul(&c, v, cnt);
                    if (ss->ndef > at) snprintf(ss->def[at].asset, sizeof(ss->def[at].asset), "%.*s", (int)(l - pl - 7), ip + pl);
                } else {
                    char gp[128];
                    const char *rel = ip + sizeof(GAME_PRE) - 1;
                    snprintf(gp, sizeof(gp), "/Game%.*s", (int)(strlen(rel) - 7), rel);
                    read_key(&c, v, cnt, gp);
                }
                break;
            }
            pk_zen_free(&c.z);
        }
        free(c.b);
    }
    free(v);
    ss->ld_file = 0;
    return 0;
}

int pk_soul_init(PkSoulSys *ss, PkSchema *s, PkIoStore *ios, const PkSoulHost *host)
{
    int rc = pk_soul_init_begin(ss, host);
    while (rc > 0) rc = pk_soul_init_step(ss, s, ios, 1000);
    return rc;
}

int pk_soul_init_begin(PkSoulSys *ss, const PkSoulHost *host)
{
    memset(ss, 0, sizeof(*ss));
    if (host) ss->host = *host;
    ss->def = (PkSoulDef *)calloc(PK_SOUL_MAX, sizeof(PkSoulDef));
    return ss->def ? 1 : -1;
}

int pk_soul_init_step(PkSoulSys *ss, PkSchema *s, PkIoStore *ios, int max)
{
    if (!ss->ld_keys) {   /* antes: as almas citam as chaves */
        ss->ld_keys = !load_dir(ss, s, ios, KEY_PRE, "BCS_KeyItemDataAsset", max);
        return 1;
    }
    if (load_dir(ss, s, ios, SOUL_PRE, "BCS_SoulDataAsset", max)) return 1;
    pk_soul_reset(ss);
    SL_LOG("[SOUL] %d almas, %d chaves", ss->ndef, ss->nkey);
    return ss->ndef ? 0 : -2;
}

void pk_soul_free(PkSoulSys *ss)
{
    free(ss->def);
    memset(ss, 0, sizeof(*ss));
}

void pk_soul_reset(PkSoulSys *ss)
{
    memset(ss->count, 0, sizeof(ss->count));
    memset(ss->assign, 0, sizeof(ss->assign));
    ss->owned = ss->ever = ss->returned_now = ss->spit_now = 0;
    ss->approved = ss->nrecent = ss->npend = ss->nrboost = 0;
    ss->r_alc = ss->r_free = ss->r_off = 0;
    ss->r_coin = 1.0f;
    pk_soul_recalc(ss);
}

int pk_soul_find(const PkSoulSys *ss, const char *id)
{
    for (int i = 0; i < ss->ndef; i++)
        if (!strcmp(ss->def[i].id, id)) return i;
    return -1;
}

int pk_soul_find_hash(const PkSoulSys *ss, uint32_t hash)
{
    for (int i = 0; i < ss->ndef; i++)
        if (ss->def[i].hash == hash) return i;
    return -1;
}

int pk_soul_find_key(const PkSoulSys *ss, const char *id)
{
    for (int i = 0; i < ss->nkey; i++)
        if (!strcmp(ss->key[i].id, id)) return i;
    return -1;
}

int pk_soul_find_asset(const PkSoulSys *ss, const char *path)
{
    const char *n = strstr(path, "/DA_Soul_");
    for (int i = 0; n && i < ss->ndef; i++) {
        const char *a = ss->def[i].asset;
        if (!strcmp(a, n + 1) || !strcmp(a, n + 9)) return i;
    }
    return -1;
}

int pk_soul_key_by_path(const PkSoulSys *ss, const char *path)
{
    for (int i = 0; i < ss->nkey; i++)
        if (!strcmp(ss->key[i].path, path)) return i;
    return -1;
}

/* ---------------------------------------------------------------- sorteio */
static int has(const PkSoulSys *ss, const char *id)
{
    int i = pk_soul_find(ss, id);
    return i >= 0 && ss->count[i] > 0;
}

int pk_soul_eligible(PkSoulSys *ss, int i, const PkSoulCtx *c)
{
    const PkSoulDef *d = &ss->def[i];
    if (!d->enabled || (d->category != PK_SOUL_COMMON && ss->count[i] > 0)) return 0;
    if (c->level < d->min_level || c->level_wins < d->wins || c->special_drinks < d->special_drinks) return 0;
    int ok = d->nlevel == 0;
    for (int k = 0; k < d->nlevel; k++) ok |= d->level[k] == c->level;
    for (int k = 0; k < d->nreq; k++) ok &= has(ss, d->req[k]);
    if (!ok) return 0;
    if (d->tip[0]) {   /* 0x144e2f600 -> HasAcquiredTip 0x144e0bdb0 */
        int t = pk_tip_find(d->tip);
        return t >= 0 && (c->tips >> t & 1u);
    }
    return 1;
}

/* FRandomStream: s = s * 196314165 + 907633515; fracao = float(0x3f800000 | s >> 9) - 1 */
static float frac(uint32_t *s)
{
    union { uint32_t u; float f; } x;
    *s = *s * 196314165u + 907633515u;
    x.u = 0x3f800000u | *s >> 9;
    return x.f - 1.0f;
}

static int rnd(uint32_t *s, int n)
{
    int r = n > 1 ? (int)(frac(s) * (float)n) : 0;
    return r < n ? r : n - 1;
}

static int by_weight(uint32_t *s, const int *w, int n)
{
    int tot = 0, i;
    for (i = 0; i < n; i++) tot += w[i];
    int r = rnd(s, tot);
    for (i = 0; i < n - 1 && r >= w[i]; i++) r -= w[i];
    return i;
}

/* 0x144e2f820: serie pelo maior DrawWeight dela, depois uniforme dentro; sem serie = grupo proprio. Devolve a posicao */
static int pick_unique(PkSoulSys *ss, uint32_t *s, const int *l, int n)
{
    int g[PK_SOUL_MAX] = { 0 }, w[PK_SOUL_MAX] = { 0 }, ng = 0, in[PK_SOUL_MAX] = { 0 }, ni = 0;
    for (int i = 0; i < n; i++) {
        const PkSoulDef *d = &ss->def[l[i]];
        int k = ng;
        if (d->series[0])
            for (k = 0; k < ng && strcmp(ss->def[l[g[k]]].series, d->series); k++) { }
        if (k == ng) { g[ng] = i; w[ng++] = d->weight; }
        else if (d->weight > w[k]) w[k] = d->weight;
    }
    int k = g[by_weight(s, w, ng)];
    const char *ser = ss->def[l[k]].series;
    if (!ser[0]) return k;
    for (int i = 0; i < n; i++)
        if (!strcmp(ss->def[l[i]].series, ser)) in[ni++] = i;
    return in[rnd(s, ni)];
}

void pk_soul_draw(PkSoulSys *ss, const PkSoulCtx *c, int win, uint32_t seed)
{
    uint32_t s = seed;
    memset(ss->assign, 0, sizeof(ss->assign));
    for (int i = 0; i < ss->ndef; i++) {
        const PkSoulDef *d = &ss->def[i];
        uint8_t fr[8];
        int nf = 0;
        if (!d->guaranteed || !d->nfixed || (d->appear != 2 && d->appear != (win ? 0 : 1))) continue;
        if (!pk_soul_eligible(ss, i, c)) continue;
        for (int k = 0; k < d->nfixed; k++)
            if (!ss->assign[d->fixed[k]]) fr[nf++] = d->fixed[k];
        if (nf) ss->assign[fr[rnd(&s, nf)]] = i + 1;
    }
    if (win) {
        uint8_t sp[8];
        int ns = 0, l[2][PK_SOUL_MAX], n[2] = { 0, 0 };
        for (int k = 0; k < c->nspot; k++)
            if (!ss->assign[c->spot[k]]) sp[ns++] = c->spot[k];
        for (int k = 0; k < ns - 1; k++) {   /* Fisher-Yates da frente para tras */
            int j = k + rnd(&s, ns - k);
            uint8_t t = sp[k];
            sp[k] = sp[j];
            sp[j] = t;
        }
        for (int i = 0; i < ss->ndef; i++) {
            const PkSoulDef *d = &ss->def[i];
            if (d->weight <= 0 || d->nfixed || d->appear == 1 || !pk_soul_eligible(ss, i, c)) continue;
            if (d->category == PK_SOUL_UNIQUE && !d->guaranteed) l[0][n[0]++] = i;
            else if (d->category == PK_SOUL_COMMON) l[1][n[1]++] = i;
        }
        for (int k = 0; k < ns && k < c->drop_count; k++) {
            int q = (int)(frac(&s) * 100.0f) < c->unique_rate ? 0 : 1, at;
            if (!n[q]) q ^= 1;
            if (!n[q]) break;
            if (q == 0) {
                at = pick_unique(ss, &s, l[0], n[0]);
            } else {
                int w[PK_SOUL_MAX];
                for (int i = 0; i < n[1]; i++) w[i] = ss->def[l[1][i]].weight;
                at = by_weight(&s, w, n[1]);
            }
            ss->assign[sp[k]] = l[q][at] + 1;
            n[q]--;
            memmove(&l[q][at], &l[q][at + 1], (size_t)(n[q] - at) * sizeof(int));
        }
    }
    for (int k = 0; k < PK_SOUL_SPOTS; k++)
        if (ss->assign[k])
            SL_LOG("[SOUL] ponto %d (%s): %s, %d moedas", k, k_spot[k], ss->def[ss->assign[k] - 1].id,
                   pk_soul_cost(ss, ss->assign[k] - 1));
}

/* ---------------------------------------------------------------- aquisicao */
int pk_soul_cost(const PkSoulSys *ss, int i) { return ss->def[i].coin > 0 ? ss->def[i].coin : 0; }

int pk_soul_can_acquire(const PkSoulSys *ss, int i, int coins)
{
    return coins >= pk_soul_cost(ss, i) && (ss->def[i].category == PK_SOUL_COMMON || !ss->count[i]);
}

void pk_soul_grant_key(PkSoulSys *ss, int k)
{
    if (k < 0 || k >= ss->nkey || !ss->key[k].enabled) return;
    if (!(ss->ever >> k & 1u) && ss->host.unlock_drink)
        for (int i = 0; i < ss->key[k].ndrink; i++) ss->host.unlock_drink(ss->host.user, ss->key[k].drink[i]);
    ss->owned |= 1u << k;
    ss->ever |= 1u << k;
    SL_LOG("[SOUL] chave %s obtida", ss->key[k].id);
    pk_trophy_key(ss->key[k].id);
}

void pk_soul_recalc(PkSoulSys *ss)
{
    ss->p_alc = ss->p_free = ss->p_hand = 0;
    for (int i = 0; i < ss->ndef; i++) {
        const PkSoulDef *d = &ss->def[i];
        int skip = !ss->count[i];
        for (int k = 0; k < ss->ndef && !skip; k++)
            for (int j = 0; ss->count[k] && j < ss->def[k].nsup; j++) skip |= !strcmp(ss->def[k].sup[j], d->id);
        if (skip) continue;
        ss->p_alc += d->p_alc * ss->count[i];
        ss->p_free += d->p_free * ss->count[i];
        ss->p_hand += d->p_hand * ss->count[i];
    }
}

static int has_next(const PkSoulDef *d)
{
    return d->n_coin != 1.0f || d->n_free || d->n_alc || d->n_off || d->n_draw || d->nboost;
}

void pk_soul_acquire(PkSoulSys *ss, int i)
{
    const PkSoulDef *d = &ss->def[i];
    ss->count[i]++;
    if (ss->nrecent == PK_SOUL_RECENT) memmove(ss->recent, ss->recent + 1, (size_t)--ss->nrecent * sizeof(int));
    ss->recent[ss->nrecent++] = i;
    for (int k = 0; k < d->ndrink && ss->host.unlock_drink; k++) ss->host.unlock_drink(ss->host.user, d->drink[k]);
    for (int k = 0; k < d->nskill && ss->host.rank_up; k++) ss->host.rank_up(ss->host.user, d->skill[k], d->rank_to);
    for (int k = 0; k < d->nkey; k++) pk_soul_grant_key(ss, d->key[k]);
    pk_soul_recalc(ss);
    if (has_next(d)) {
        if (ss->npend < PK_SOUL_PEND) ss->pend[ss->npend++] = i;
        else SL_LOG("[SOUL] fila da proxima rodada cheia: %s sem efeito", d->id);
    }
    SL_LOG("[SOUL] AcquireSoul %s (x%d): passivo alcool +%d, troca +%d, mao +%d; %d pendente(s)", d->id, ss->count[i],
           ss->p_alc, ss->p_free, ss->p_hand, ss->npend);
}

void pk_soul_begin_round(PkSoulSys *ss)
{
    ss->r_alc = ss->r_free = ss->r_off = ss->nrboost = 0;
    ss->r_coin = 1.0f;
    ss->returned_now = ss->spit_now = 0;
    for (int p = 0; p < ss->npend; p++) {
        const PkSoulDef *d = &ss->def[ss->pend[p]];
        ss->r_alc += d->n_alc;
        ss->r_free += d->n_free;
        ss->r_off += d->n_off;
        ss->r_coin *= d->n_coin;
        for (int k = 0; k < d->nboost; k++) {
            int j = 0;
            while (j < ss->nrboost && ss->rboost[j] != d->boost[k]) j++;
            if (j == PK_SOUL_PEND) continue;
            if (j == ss->nrboost) { ss->rboost[j] = d->boost[k]; ss->rboost_x[j] = 1.0f; ss->nrboost++; }
            ss->rboost_x[j] *= d->boost_x[k];
        }
    }
    if (ss->npend)
        SL_LOG("[SOUL] BeginRound: %d alma(s): moedas x%.2f, alcool +%d, trocas +%d, exigencia %+d, %d bebida(s) com peso",
               ss->npend, (double)ss->r_coin, ss->r_alc, ss->r_free, ss->r_off, ss->nrboost);
}

int pk_soul_free_changes(const PkSoulSys *ss) { return ss->p_free + ss->r_free; }

float pk_soul_drink_mult(const PkSoulSys *ss, int drink_id)
{
    for (int i = 0; i < ss->nrboost; i++)
        if (ss->rboost[i] == drink_id) return ss->rboost_x[i];
    return 1.0f;
}
