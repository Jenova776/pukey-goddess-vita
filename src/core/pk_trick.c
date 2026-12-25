/* Cartas de truque e regras da Fam (ver pk_trick.h). Tudo extraido do bytecode dos BP_SkillEffect_* / GA_SkillEffect_*
 * / GA_FamSkillEffect_* e do executavel:
 *
 * Cartas 1..10 (SkillDataMap[ActiveSkill].RankDataMap[rank].SkillEffects; bActivateAfterSkillMovie = depois do video):
 *  1 Check: o jogador escolhe 1 copo fechado (abre no fim do video, SE Trick_Check_Ignite); 1,2 s depois, com
 *    RandomAdditionlalChance >= RandomInteger(1..100), abre outro ao acaso.
 *  2 Twohand: tag Drink.Twice.Player + ReduceAlcoholResult (RandomPercent: soma x AlcoholMultiplier 0,5, trunca).
 *  3 Cooldown: AddAlcoholToPlayer (minimo 0) + AddAlcoholMax (permanente: PlayerProgress +0x240, 0x144e054d0).
 *  4 DemonBlessing: Multiplier do copo escolhido x Multiply, abre, 0,5 s.
 *  5 MadnessBell: RandomPercent -> tag Drink.Twice.Fam.
 *  6 Breakthrough: quebra o copo escolhido (1,0 s) + tag Drink.Skip.Player + AddDrawCard.
 *  7 Doping: no proximo gole, 1 carta 101..104 por copo bebido (DrawCardEffect).
 *  8 HeavenHell: moeda; cara -> DA_Drink_0030, coroa -> DA_Drink_0040 (Multiplier 1), abre.
 *  9 PukeyKiss: GiveDeltaAlcohol (o jogador soma 0 e a Fam recebe) + troca da mao na proxima compra (ReplaceHand).
 * 10 ResetShot: ChangeAllCurrentSkillItemsByRandom 0x144e082f0 + AddDrawCard Intermediate (direto na mao se couber).
 * 101..104 / 201..204: OffsetAlcoholResult = AddAlcohol por copo enquanto a carta estiver na mao; 2 goles e some.
 *
 * Drink 0x144da9b50: por copo clamp(trunc(alcool x mult), -99..99), efeitos AddAlcohol (cada um limitado; bebida normal
 *  nao fica negativa; bebida <= 0 so aceita o efeito que aumenta); soma; efeitos de resultado na ordem; PostApply.
 *  Fam: Invert (regra 13) e, por ultimo, OverkillOnly (regra 14: max <= novo < max + 10 -> max - 6).
 * GetAdditionalSkillRandom 0x144dc3400/0x144dcfe70: peso x HandCountDrawDecay^(iguais na mao).
 * Regras da Fam: SelectRandomFamSkillItem 0x144df6c00/0x144df6270, condicoes 0x144dcda50, escala do peso 0x144ded240,
 *  compatibilidade 0x144ded3f0/0x144dcdc30, custo 0x144df1400, ApplyFamSkill 0x144deb9c0 (cancela as anteriores
 *  0x144d38bd0), medidor 0x144df2fa0 / 0x144d273a0, alcool das bebidas 0x144dd4250, regra 17 0x144dd55f0. */
#include "pk_trick.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "pk_bpclass.h"
#include "pk_mg_int.h"
#include "pk_trophy.h"

#define CHECK_ID      1     /* DA_MainGameRule.CheckSkillItem */
#define DRINK_FRONT   30    /* GA_SkillEffect_SelectGlass_ChangeDrinkByCoinflip: cara -> Agua */
#define DRINK_BACK    40    /* coroa -> Spirytuferno */

static int clampi(int v, int a, int b) { return v < a ? a : v > b ? b : v; }

/* RandomInteger 1..100 <= pct */
static int roll(PkMainGame *m, int pct) { return pct >= pkmg_rand_range(m, 1, 100); }

/* ---------------------------------------------------------------- leitura */
/* pk_prop_array devolve o total, mesmo acima de max */
static int arr(const PkSchema *s, const PkPropVal *x, const uint8_t **el, int max)
{
    int n = x && !x->zero ? pk_prop_array(s, x, el, max) : 0;
    if (n > max) MG_LOG("[TRICK] lista com %d itens, so %d lidos", n, max);
    return n > max ? max : n;
}

static int trailing_num(const char *s)
{
    size_t n = strlen(s), i = n;
    while (i > 0 && s[i - 1] >= '0' && s[i - 1] <= '9') i--;
    return i < n ? atoi(s + i) : -1;
}

/* le o export; devolve o nome da classe ("BP:<pacote>#hash" ou nativa) e, em *native, a 1a classe nativa da cadeia */
static int read_ex(PkMainGame *m, const PkZenPackage *z, uint32_t ei, PkPropVal *v, int max, const char **cls,
                   const char **native)
{
    int t = pk_bp_export_type(m->s, m->ios, z, ei), cnt = 0;
    const char *err = NULL;
    if (t < 0) return -1;
    const PkZenExport *x = &z->exports[ei];
    const uint8_t *d = z->data + z->header_size + x->serial_offset;
    *cls = m->s->types[t].name;
    if (native) {
        int k = t;
        while (k >= 0 && !strncmp(m->s->types[k].name, "BP:", 3)) k = m->s->types[k].super;
        *native = k >= 0 ? m->s->types[k].name : "";
    }
    if (!pk_uprops_read(m->s, t, d, d + x->serial_size, v, max, &cnt, &err)) {
        MG_LOG("[TRICK] %s ilegivel: %s", *cls, err ? err : "?");
        return -1;
    }
    return cnt;
}

static int float_i(const PkPropVal *v, int n, const char *name, int def)
{
    const PkPropVal *x = pk_uprops_find(v, n, name);
    if (!x) return def;
    if (x->p->type == PKP_FLOAT || x->p->type == PKP_DOUBLE || x->p->type == PKP_LWC_REAL) return (int)pk_prop_f32(x);
    return pk_prop_i32(x);
}

static int skill_ref(const PkZenPackage *z, int32_t idx)
{
    char p[160];
    if (idx >= 0 || pk_zen_import_package(z, idx, p, sizeof(p)) != 0) return -1;
    return trailing_num(p);
}

int pkt_eff_load(PkMainGame *m, const PkZenPackage *z, int ei, PkTrickEff *o)
{
    static const struct { const char *cls; uint8_t kind; } k_map[] = {
        { "BP_SkillEffect_SelectGlass_CheckGlassAlcohol", PKT_CHECK },
        { "BP_SkillEffect_SelectGlass_MultiplyAlcohol", PKT_MULT_GLASS },
        { "BP_SkillEffect_SelectGlass_ChangeDrink_CoinFlip", PKT_COIN_FLIP },
        { "BP_SkillEffect_SelectGlassTwice_Fam", PKT_TWICE_FAM },
        { "BP_SkillEffect_SelectGlassTwice", PKT_TWICE_PLAYER },
        { "BP_SkillEffect_ReduceAlcoholResultRandom", PKT_REDUCE_RESULT },
        { "BP_SkillEffect_AddAlcoholToPlayer", PKT_ADD_ALCOHOL },
        { "BP_SkillEffect_AddAlcoholMax", PKT_ADD_ALCOHOL_MAX },
        { "BP_SkillEffect_RemoveGlass", PKT_REMOVE_GLASS },
        { "BP_SkillEffect_AddDrawCardByAlcoh", PKT_ADD_DRAW_ALCOH },
        { "BP_SkillEffect_AddDrawCard", PKT_ADD_DRAW },
        { "BP_SkillEffect_GiveDeltaAlcohol", PKT_GIVE_DELTA },
        { "BP_SkillEffect_ClearCards", PKT_CLEAR_CARDS },
        { "BP_SkillEffect_ChangeOtherCardRandom", PKT_CHANGE_OTHERS },
        { "BP_SkillEffect_OffsetAlcoholResult", PKT_OFFSET_RESULT },
    };
    PkPropVal v[24];
    const char *cls = NULL;
    memset(o, 0, sizeof(*o));
    if (ei < 0 || (uint32_t)ei >= z->export_count) return -1;
    int n = read_ex(m, z, (uint32_t)ei, v, 24, &cls, NULL);
    if (n < 0) return -1;
    for (size_t i = 0; i < sizeof(k_map) / sizeof(k_map[0]) && !o->kind; i++) {
        const char *q = strstr(cls, k_map[i].cls);
        size_t l = strlen(k_map[i].cls);
        if (q && (q[l] == 0 || q[l] == '#' || q[l] == '.')) o->kind = k_map[i].kind;
    }
    if (!o->kind) { MG_LOG("[UNIMPLEMENTED] efeito de carta %s", cls); return -1; }
    o->after = (uint8_t)pkmg_bool(v, n, "bActivateAfterSkillMovie", 0);
    o->intermediate = (uint8_t)pkmg_bool(v, n, "Intermediate", 0);
    o->value = (int16_t)float_i(v, n, o->kind == PKT_COIN_FLIP ? "RotateSpeedPercent" : "Value",
                                o->kind == PKT_COIN_FLIP ? 100 : 0);
    o->pct = (int16_t)float_i(v, n, o->kind == PKT_CHECK ? "RandomAdditionlalChance" : "RandomPercent", o->kind == PKT_CHECK ? 0 : 100);
    const PkPropVal *x = pk_uprops_find(v, n, o->kind == PKT_MULT_GLASS ? "Multiply" : "AlcoholMultiplier");
    o->mult = x ? (x->p->type == PKP_INT ? (float)pk_prop_i32(x) : pk_prop_f32(x)) : o->kind == PKT_MULT_GLASS ? 2.0f : 0.5f;
    x = pk_uprops_find(v, n, "Additional Skill Item Data Asset");
    if (x && !x->zero && x->p->type != PKP_ARRAY) o->card[o->ncard++] = (int16_t)skill_ref(z, pk_prop_i32(x));
    x = pk_uprops_find(v, n, o->kind == PKT_CLEAR_CARDS ? "ReplacementSkillItems" : "Additional Skill Item Data Assets");
    if (x && !x->zero && x->p->type == PKP_ARRAY) {
        const uint8_t *el[3];
        int k = arr(m->s, x, el, 3);
        for (int i = 0; i < k && i < 3; i++) {
            int32_t ix;
            memcpy(&ix, el[i], 4);
            o->card[o->ncard++] = (int16_t)skill_ref(z, ix);
        }
    }
    return 0;
}

/* BCS_DrinkDrawModifier */
static void draw_mod_load(PkMainGame *m, const PkZenPackage *z, const PkPropVal *x, PkFamEff *o)
{
    PkPropVal v[8];
    int n = 0;
    const char *err = NULL;
    char path[160];
    const uint8_t *el[PKFR_MAX_LIST];
    if (!x || x->zero || !pk_uprops_read(m->s, x->p->stype, x->data, x->data + x->size, v, 8, &n, &err)) return;
    const PkPropVal *y = pk_uprops_find(v, n, "SpecialDrinkRateMultiplier");
    if (y) o->special_mult = pk_prop_f32(y);
    o->ignore_min_rate = (uint8_t)pkmg_bool(v, n, "bIgnoreBaseDrinkMinRate", 0);
    y = pk_uprops_find(v, n, "AllowedAlcohols");
    int k = y && !y->zero ? arr(m->s, y, el, PKFR_MAX_LIST) : 0;
    for (int i = 0; i < k; i++) { int32_t a; memcpy(&a, el[i], 4); o->allow[o->nallow++] = (int16_t)a; }
    y = pk_uprops_find(v, n, "TemporarilyDrawableDrinks");
    k = y && !y->zero ? arr(m->s, y, el, PKFR_MAX_LIST) : 0;
    for (int i = 0; i < k; i++) {
        int d = pk_glass_drink_index(m->gs, pkmg_soft(z, el[i], path, sizeof(path)));
        if (d >= 0) o->temp[o->ntemp++] = (int16_t)d;
    }
    y = pk_uprops_find(v, n, "AdditionalTransformRules");
    k = y && !y->zero ? arr(m->s, y, el, PKFR_MAX_RULES) : 0;
    for (int i = 0; i < k; i++) {
        PkPropVal r[12];
        int rn = 0;
        if (!pk_uprops_read(m->s, y->p->kids[0].stype, el[i], y->data + y->size, r, 12, &rn, &err)) continue;
        const PkPropVal *w = pk_uprops_find(r, rn, "SourceType");
        o->rule[o->nrules].src_type = w && !w->zero ? w->data[0] : 0;
        w = pk_uprops_find(r, rn, "SourceAlcoholType");
        o->rule[o->nrules].src_strong = w && !w->zero ? w->data[0] : 0;
        o->rule[o->nrules].require_unlocked = (uint8_t)pkmg_bool(r, rn, "bRequireTargetUnlocked", 0);
        o->rule[o->nrules].rate = pkmg_int(r, rn, "Rate", 0);
        for (int q = 0; q < 2; q++) {
            w = pk_uprops_find(r, rn, q ? "TargetDrink" : "SourceDrink");
            int d = w && !w->zero ? pk_glass_drink_index(m->gs, pkmg_soft(z, w->data, path, sizeof(path))) : -1;
            *(q ? &o->rule[o->nrules].dst : &o->rule[o->nrules].src) = d >= 0 ? m->gs->drinks[d].id : -1;
        }
        o->nrules++;
    }
}

static void restrict_load(PkMainGame *m, const PkPropVal *x, PkFamEff *o)
{
    PkPropVal v[8];
    int n = 0;
    const char *err = NULL;
    if (!x || x->zero || !pk_uprops_read(m->s, x->p->stype, x->data, x->data + x->size, v, 8, &n, &err)) return;
    o->below_fam = (uint8_t)pkmg_bool(v, n, "bRequirePlayerAlcoholAtLeastBartender", 0);
    o->lock_first = (uint8_t)pkmg_bool(v, n, "bLockToFirstUsedSkillItemID", 0);
    o->coin_cost = pkmg_int(v, n, "TrickUseCoinCost", 0);
    o->req_add = pkmg_int(v, n, "RequiredAlcoholAddition", 0);
    const PkPropVal *y = pk_uprops_find(v, n, "RequiredAlcoholMultiplier");
    if (y) o->req_mult = pk_prop_f32(y);
}

static int fam_kind(const char *native)
{
    static const struct { const char *cls; int kind; } k_map[] = {
        { "MultiplyGlassAlcohol", PKFR_GLASS_ALC }, { "MultiplyCostCoin", PKFR_COIN },
        { "HalveFamAlcoholAstequila", PKFR_ASTAKILA }, { "ModifyDrinkDraw", PKFR_DRAW_MOD },
        { "RestrictTrickUse", PKFR_RESTRICT }, { "LockRandomTrickType", PKFR_LOCK_TYPE },
        { "SealRandomTricks", PKFR_SEAL_RANDOM }, { "ChangeAllTricksRandom", PKFR_CHANGE_ALL },
        { "ReplaceRandomTrick", PKFR_REPLACE_RANDOM }, { "FamDrinkReducesAlcohol", PKFR_FAM_INVERT },
        { "OverkillOnlyFinish", PKFR_OVERKILL_ONLY }, { "PlayerMaxDownUnlessStronger", PKFR_PLAYER_MAX_DOWN },
    };
    for (size_t i = 0; i < sizeof(k_map) / sizeof(k_map[0]); i++)
        if (strstr(native, k_map[i].cls)) return k_map[i].kind;
    return PKFR_UNKNOWN;
}

int pkt_fam_eff_load(PkMainGame *m, const PkZenPackage *z, uint32_t ei, PkFamEff *o)
{
    PkPropVal v[16];
    const char *cls = NULL, *native = NULL;
    memset(o, 0, sizeof(*o));
    o->special_mult = o->req_mult = 1.0f;
    int n = read_ex(m, z, ei, v, 16, &cls, NULL);
    if (n < 0) return -1;
    const PkPropVal *mg = pk_uprops_find(v, n, "EventMagnitude"), *ac = pk_uprops_find(v, n, "FamAbilityClass");
    o->mag = mg ? pk_prop_f32(mg) : 1.0f;
    if (!ac || ac->zero) return -1;
    int32_t imp = pk_prop_i32(ac);
    if (imp >= 0 || (uint32_t)(-imp - 1) >= z->import_count) return -1;
    native = pk_schema_script_name(m->s, z->imports[-imp - 1]);
    if (native) { o->kind = (uint8_t)fam_kind(native); return 0; }
    /* GA_FamSkillEffect_* (Blueprint): valores no Default__ */
    char path[200], rel[320];
    if (pk_zen_import_package(z, imp, path, sizeof(path)) != 0) return -1;
    snprintf(rel, sizeof(rel), "PUKEY_GODDESS_SHOT_TRICK/Content/%s.uasset", strncmp(path, "/Game/", 6) ? path : path + 6);
    int idx = pk_ios_find(m->ios, rel);
    uint8_t *b = NULL;
    size_t bn = 0;
    if (idx < 0 || pk_ios_read_all(m->ios, (uint32_t)idx, &b, &bn) != 0) { MG_LOG("[TRICK] nao achei %s", rel); return -1; }
    PkZenPackage gz;
    int ok = -1;
    if (pk_zen_parse(&gz, b, bn) == 0) {
        for (uint32_t e = 0; e < gz.export_count; e++) {
            const char *nm = gz.exports[e].name < gz.name_count ? gz.names[gz.exports[e].name] : "";
            if (strncmp(nm, "Default__", 9)) continue;
            n = read_ex(m, &gz, e, v, 16, &cls, &native);
            if (n < 0) break;
            o->kind = (uint8_t)fam_kind(native);
            draw_mod_load(m, &gz, pk_uprops_find(v, n, "Modifier"), o);
            restrict_load(m, pk_uprops_find(v, n, "Restriction"), o);
            const PkPropVal *rc = pk_uprops_find(v, n, "ReplacementCandidates");
            const uint8_t *el[PKFR_MAX_LIST];
            int k = rc && !rc->zero ? arr(m->s, rc, el, PKFR_MAX_LIST) : 0;
            for (int i = 0; i < k; i++) {
                char sp[160];
                int id = trailing_num(pkmg_soft(&gz, el[i], sp, sizeof(sp)));
                if (id > 0) o->repl[o->nrepl++] = (int16_t)id;
            }
            ok = 0;
            break;
        }
        pk_zen_free(&gz);
    }
    free(b);
    if (o->kind == PKFR_UNKNOWN) MG_LOG("[UNIMPLEMENTED] regra da Fam: %s (%s)", path, native ? native : "?");
    return ok;
}

/* ---------------------------------------------------------------- alcool das bebidas */
static void raw_save(PkMainGame *m)
{
    if (m->tr.raw_ok || !m->gs) return;
    for (int i = 0; i < m->gs->ndrinks && i < 32; i++) m->tr.raw_alc[i] = m->gs->drinks[i].alcohol;
    m->tr.raw_ok = 1;
}

int pkt_raw_alcohol(const PkMainGame *m, int d)
{
    return m->tr.raw_ok && d >= 0 && d < 32 ? m->tr.raw_alc[d] : m->gs->drinks[d].alcohol;
}

void pkt_fam_deck_mod(PkMainGame *m)
{
    raw_save(m);
    const PkFamEff *e = pkt_fam_eff(m, PKFR_GLASS_ALC);
    float k = e ? e->mag : 1.0f;
    for (int i = 0; i < m->gs->ndrinks && i < 32; i++) {
        int a = m->tr.raw_alc[i];
        if (m->tr.astakila && m->gs->drinks[i].follows_fam) a = m->tr.astakila_alc;
        m->gs->drinks[i].alcohol = clampi((int)floorf((float)a * k + 0.5f), -99, 99);
    }
    for (int i = 0; i < m->gs->n; i++) {
        const PkDrinkInfo *d = pk_glass_drink(m->gs, m->gs->g[i].drink_id);
        if (d) m->gs->g[i].alcohol = d->alcohol;
    }
}

/* ---------------------------------------------------------------- mao */
static int usable(const PkSkillItem *it) { return it->can_select && it->has_usable; }

int pkt_add_card(PkMainGame *m, int id, int over_limit)
{
    if (!over_limit && m->nhand >= m->hand_limit) { MG_LOG("[TRICK] mao cheia: carta %d perdida", id); return -1; }
    if (pk_maingame_add_card(m, id) != 0) return -1;
    PkHandCard *c = &m->hand[m->nhand - 1];
    /* regra 12: vale tambem para as cartas que entram depois */
    if (m->tr.lock_type > 0 && id != m->tr.lock_type && usable(&m->skills[c->skill_idx])) c->sealed = 1;
    return 0;
}

static int skill_by_path(const PkMainGame *m, const char *p)
{
    for (int i = 0; p[0] && i < m->nskills; i++)
        if (!strcmp(m->skills[i].path, p)) return i;
    return -1;
}

void pkt_change_all(PkMainGame *m)
{
    int pool[PKM_MAX_SKILLS], n = 0;
    for (int i = 0; i < m->nskills; i++) {
        const PkSkillItem *it = &m->skills[i];
        int in = it->draw_rate > 0 && usable(it);
        for (int u = 0; u < m->nunlocked && !in; u++) {
            const PkDrinkInfo *d = &m->gs->drinks[m->unlocked[u]];
            in = d->special && usable(it) && skill_by_path(m, d->add_special) == i;
        }
        if (in) pool[n++] = i;
    }
    int ch = 0;
    for (int h = 0; h < m->nhand && n; h++) {
        PkHandCard *c = &m->hand[h];
        if (!usable(&m->skills[c->skill_idx])) continue;
        int k = (int)((float)pkmg_rand(m) * (float)n * 3.0518509447574615e-05f), was = c->skill_idx;
        memset(c, 0, sizeof(*c));
        c->skill_idx = pool[k < n ? k : n - 1];
        c->remain = m->skills[c->skill_idx].auto_turns;
        if (m->tr.lock_type > 0 && m->skills[c->skill_idx].id != m->tr.lock_type) c->sealed = 1;
        MG_LOG("[TRICK] ChangeAllByRandom: carta %d -> %d", m->skills[was].id, m->skills[c->skill_idx].id);
        ch++;
    }
    MG_LOG("[TRICK] ChangeAllByRandom: %d de %d (sorteio entre %d)", ch, m->nhand, n);
}

int pkt_drink_skill(PkMainGame *m, int di)
{
    if (di < 0 || di >= m->gs->ndrinks) return -1;
    const PkDrinkInfo *d = &m->gs->drinks[di];
    float w[PKG_MAX_ADD_SKILLS], tot = 0.0f;
    int si[PKG_MAX_ADD_SKILLS], n = 0;
    for (int i = 0; i < d->n_add_skill; i++) {
        int k = skill_by_path(m, d->add_skill[i]);
        if (k < 0) continue;
        float x = d->add_weight[i] > 0 ? (float)d->add_weight[i] : 0.0f, dec = m->skills[k].hand_decay;
        if (dec < 1.0f)
            for (int h = 0; h < m->nhand; h++)
                if (m->hand[h].skill_idx == k) x *= dec < 0.0f ? 0.0f : dec;
        si[n] = k;
        w[n++] = x;
        tot += x;
    }
    if (!n) return -1;
    if (tot <= 0.0f) return si[pkmg_rand_range(m, 0, n - 1)];
    float r = (float)pkmg_rand(m) * 3.0518509447574615e-05f * tot, acc = 0.0f;
    for (int i = 0; i < n; i++) {
        acc += w[i];
        if (acc > r) return si[i];
    }
    return si[n - 1];
}

static void draw_push(PkMainGame *m, const int16_t *card, int n, int replace)
{
    PkTrickState *t = &m->tr;
    if (t->ndraw >= 8) { MG_LOG("[TRICK] DrawCardEffects cheio"); return; }
    t->draw[t->ndraw].replace = (uint8_t)replace;
    t->draw[t->ndraw].n = (uint8_t)(n < 6 ? n : 6);
    for (int i = 0; i < n && i < 6; i++) t->draw[t->ndraw].card[i] = card[i];
    t->ndraw++;
}

int pkt_draw_list(PkMainGame *m, int *skills, int *drinks, int max, int *replaced)
{
    PkTrickState *t = &m->tr;
    int n = 0, best = -1;
    /* ApplyReplaceHandOnDraw: fica so o efeito ReplaceHand com mais cartas e a mao e esvaziada */
    for (int i = 0; i < t->ndraw; i++)
        if (t->draw[i].replace && (best < 0 || t->draw[i].n > t->draw[best].n)) best = i;
    *replaced = best >= 0;
    if (best >= 0) {
        MG_LOG("[TRICK] ReplaceHandOnDraw: mao de %d carta(s) trocada por %d", m->nhand, t->draw[best].n);
        t->draw[0] = t->draw[best];
        t->ndraw = 1;
        m->nhand = 0;
    } else {
        for (int i = 0; i < m->ch_pl_n; i++) {
            int di = -1;
            for (int k = 0; k < m->gs->ndrinks; k++)
                if (m->gs->drinks[k].id == m->ch_pl_drinks[i]) di = k;
            if (di < 0) continue;
            int s = pkt_drink_skill(m, di);
            if (s >= 0 && n < max) { skills[n] = s; drinks[n++] = m->ch_pl_drinks[i]; }
            s = skill_by_path(m, m->gs->drinks[di].add_special);
            if (s >= 0 && n < max) { skills[n] = s; drinks[n++] = m->ch_pl_drinks[i]; }
        }
    }
    for (int i = 0; i < t->ndraw; i++)
        for (int k = 0; k < t->draw[i].n; k++) {
            int s = pk_maingame_find_skill(m, t->draw[i].card[k]);
            if (s < 0) continue;
            if (n >= max) { MG_LOG("[TRICK] DrawCard: mais de %d cartas, %d ficou de fora", max, t->draw[i].card[k]); continue; }
            skills[n] = s;
            drinks[n++] = -1;
        }
    t->ndraw = 0;
    return n;
}

/* ---------------------------------------------------------------- uso da carta */
int pkt_glass_ok(const PkMainGame *m, int i)
{
    const PkGlassSys *gs = m->gs;
    if (i < 0 || i >= gs->n || !gs->g[i].alive || gs->g[i].hidden || gs->g[i].selected) return 0;
    return m->tr.sel_kind != PKT_CHECK || !gs->g[i].opened;
}

int pkt_glass_begin(PkMainGame *m)
{
    int n = 0;
    for (int i = 0; i < m->gs->n; i++) {
        int ok = pkt_glass_ok(m, i);
        m->gs->g[i].locked = !ok;
        n += ok;
    }
    m->tr.sel_glass = -1;
    if (n) pk_glass_wait_skill(m->gs);
    return n;
}

int pkt_activate(PkMainGame *m, int si, int rank, int phase)
{
    PkTrickState *t = &m->tr;
    const PkSkillItem *it = &m->skills[si];
    int need = 0;
    rank = clampi(rank, 0, 3);
    if (!phase) {
        t->use_rank = rank;
        t->sel_kind = 0;
        t->sel_eff = NULL;
        t->fx_step = 0;
        t->fx_t = 0.0f;
        if (it->id > 0 && it->id < 256) {
            t->used_rank[it->id] = (uint8_t)rank;
            if (t->used_count[it->id] < 255) t->used_count[it->id]++;
        }
    }
    for (int i = 0; i < it->neff[rank]; i++) {
        const PkTrickEff *e = &it->eff[rank][i];
        if (e->after != phase) continue;
        switch (e->kind) {
        case PKT_CHECK: case PKT_MULT_GLASS: case PKT_REMOVE_GLASS: case PKT_COIN_FLIP:
            t->sel_kind = e->kind;
            t->sel_eff = e;
            need = 1;
            break;
        case PKT_TWICE_PLAYER: t->twice_player = 1; break;
        case PKT_TWICE_FAM:
            if (roll(m, e->pct)) t->twice_fam = 1;
            else MG_LOG("[TRICK] carta %d: falhou (%d%%)", it->id, e->pct);
            break;
        case PKT_REDUCE_RESULT:
            if (!roll(m, e->pct)) { MG_LOG("[TRICK] carta %d: sem reducao (%d%%)", it->id, e->pct); break; }
            /* fall through */
        case PKT_GIVE_DELTA:
            if (t->nres >= 4) break;
            t->res[t->nres].kind = e->kind;
            t->res[t->nres].mult = e->mult;
            t->res[t->nres++].skill = (int16_t)si;
            break;
        case PKT_ADD_ALCOHOL:
            m->player_alcohol = m->player_alcohol + e->value < 0 ? 0 : m->player_alcohol + e->value;
            break;
        case PKT_ADD_ALCOHOL_MAX:
            t->alc_max_add += e->value;
            pkmg_refresh_limits(m);
            break;
        case PKT_ADD_DRAW:
            if (!roll(m, e->pct)) { MG_LOG("[TRICK] carta %d: sem carta extra (%d%%)", it->id, e->pct); break; }
            if (e->intermediate) { for (int k = 0; k < e->ncard; k++) pkt_add_card(m, e->card[k], 0); }
            else draw_push(m, e->card, e->ncard, 0);
            break;
        case PKT_ADD_DRAW_ALCOH:
            if (t->ndoping < 4 && e->ncard) t->doping[t->ndoping++] = e->card[0];
            break;
        case PKT_CLEAR_CARDS: draw_push(m, e->card, e->ncard, 1); break;
        case PKT_CHANGE_OTHERS: pkt_change_all(m); break;
        default: MG_LOG("[UNIMPLEMENTED] efeito %d ativo na carta %d", e->kind, it->id); break;
        }
    }
    MG_LOG("[TRICK] carta %d rank %d fase %d: alcool %d/%d, 2x jog %d, 2x Fam %d, resultado %d, compra %d, copo %d", it->id,
           rank, phase, m->player_alcohol, m->player_alcohol_max, t->twice_player, t->twice_fam, t->nres, t->ndraw, t->sel_kind);
    return need;
}

static void sel_end(PkMainGame *m)
{
    m->tr.sel_kind = 0;
    m->tr.sel_eff = NULL;
    for (int i = 0; i < m->gs->n; i++) m->gs->g[i].locked = 0;
    m->gs->picked = -1;
}

int pkt_glass_tick(PkMainGame *m, float dt, int confirm)
{
    PkTrickState *t = &m->tr;
    PkGlassSys *gs = m->gs;
    int g = t->sel_glass;
    if (!t->sel_kind) return 1;
    if (g < 0 || g >= gs->n) { MG_LOG("[TRICK] efeito sem copo escolhido"); sel_end(m); return 1; }
    t->fx_t += dt;
    switch (t->sel_kind) {
    case PKT_CHECK:
        if (t->fx_step == 0) {
            pk_glass_open(gs, g);
            pk_glass_fx(gs, g, PKG_FX_FIRE);
            pkmg_se(m, "Trick_Check_Ignite");
            t->fx_step = 1;
            t->fx_t = 0.0f;
        } else if (t->fx_step == 1 && t->fx_t >= 1.2f) {
            int c[PKG_MAX], n = 0;
            for (int i = 0; i < gs->n; i++)
                if (gs->g[i].alive && !gs->g[i].opened) c[n++] = i;
            if (!n || !roll(m, t->sel_eff->pct)) { sel_end(m); return 1; }
            g = c[pkmg_rand_range(m, 0, n - 1)];
            pk_glass_open(gs, g);
            pk_glass_fx(gs, g, PKG_FX_FIRE);
            pkmg_se(m, "Trick_Check_Ignite");
            MG_LOG("[TRICK] Check: abriu mais 1 copo (%d)", g);
            t->fx_step = 2;
            t->fx_t = 0.0f;
        } else if (t->fx_step == 2 && t->fx_t >= 1.2f) { sel_end(m); return 1; }
        return 0;
    case PKT_MULT_GLASS:
        if (t->fx_step == 0) {
            gs->g[g].mult *= t->sel_eff->mult;
            pk_glass_open(gs, g);
            pk_glass_fx(gs, g, PKG_FX_THUNDER);
            pkmg_se(m, "Trick_DemonBlessing_Effect");
            MG_LOG("[TRICK] copo %d x%.0f -> %d", g, (double)t->sel_eff->mult, pk_glass_value(&gs->g[g]));
            t->fx_step = 1;
            t->fx_t = 0.0f;
        } else if (t->fx_t >= 0.5f) { sel_end(m); return 1; }
        return 0;
    case PKT_REMOVE_GLASS:
        if (t->fx_step == 0) {
            pk_glass_fx(gs, g, PKG_FX_HAMMER);
            pkmg_se(m, "Trick_Breakthrough_Shatter");
            pk_glass_remove(gs, g);
            t->skip_player = 1;
            MG_LOG("[TRICK] copo %d quebrado (restam %d), jogador nao bebe neste turno", g, gs->n);
            t->sel_glass = 0;
            t->fx_step = 1;
            t->fx_t = 0.0f;
        } else if (t->fx_t >= 1.0f) { sel_end(m); return 1; }
        return 0;
    default:   /* PKT_COIN_FLIP */
        if (t->fx_step == 0) {
            pkt_coin_open(m, t->sel_eff->value);
            t->fx_step = 1;
        } else if (t->fx_step == 1) {
            int f = pkt_coin_tick(m, dt, confirm);
            if (f < 0) break;
            pkmg_se(m, "Cointoss_Decided");
            t->coin_front = f;
            pkt_coin_result(m, f);
            t->fx_step = 2;
            t->fx_t = 0.0f;
        } else if (t->fx_step == 2) {
            pkt_coin_tick(m, dt, 0);
            if (t->fx_t < 2.0f) break;
            pkt_coin_close(m);
            const PkDrinkInfo *d = pk_glass_drink(gs, t->coin_front ? DRINK_FRONT : DRINK_BACK);
            if (d) {
                gs->g[g].drink_id = d->id;
                gs->g[g].alcohol = d->alcohol;
                gs->g[g].mult = 1.0f;
            }
            pk_glass_open(gs, g);
            pk_glass_fx(gs, g, PKG_FX_SMOKE);
            pkmg_se(m, t->coin_front ? "Trick_HeavenHell_Water" : "Trick_HeavenHell_Spirytus");
            MG_LOG("[TRICK] moeda: %s -> bebida %d no copo %d", t->coin_front ? "cara" : "coroa", gs->g[g].drink_id, g);
            sel_end(m);
            return 1;
        }
        return 0;
    }
    return 0;
}

/* ---------------------------------------------------------------- rodada e turno */
void pkt_reset_round(PkMainGame *m)
{
    PkTrickState *t = &m->tr;
    t->nres = t->ndoping = t->ndraw = 0;
    t->max_down = 0;
    memset(t->used_rank, 0, sizeof(t->used_rank));
    memset(t->used_count, 0, sizeof(t->used_count));
    t->twice_player = t->twice_fam = t->skip_player = 0;
    t->max_down_done = t->after_cheer_done = t->sealed_on_cheer = 0;
    t->sel_kind = 0;
    t->gauge_excess = t->changes = 0;
    t->sug[0] = t->sug[1] = -1;
    t->sug_cost = -1;
    pkt_fam_clear(m);
    t->fam[0] = t->fam[1] = -1;
    pkt_fam_deck_mod(m);
    pkmg_refresh_limits(m);
}

void pkt_end_turn(PkMainGame *m)
{
    PkTrickState *t = &m->tr;
    t->twice_player = t->twice_fam = t->skip_player = 0;
    t->nres = 0;
    t->max_down_done = t->after_cheer_done = t->sealed_on_cheer = 0;
}

/* ---------------------------------------------------------------- brinde */
static int player_sum(PkMainGame *m, const int *alc, int n)
{
    int sum = 0;
    for (int i = 0; i < n; i++) {
        int v = clampi(alc[i], -99, 99), neg = v < 0;
        for (int h = 0; h < m->nhand; h++) {
            const PkSkillItem *it = &m->skills[m->hand[h].skill_idx];
            for (int k = 0; k < it->nbuff; k++) {
                if (it->buff_eff[k].kind != PKT_OFFSET_RESULT) continue;
                int nv = clampi(v + it->buff_eff[k].value, -99, 99);
                if (!neg || nv > v) v = nv;
            }
        }
        if (!neg && v < 0) v = 0;
        sum += v;
    }
    for (int i = 0; i < m->tr.nres; i++)
        if (m->tr.res[i].kind == PKT_REDUCE_RESULT && sum > 0) sum = (int)((float)sum * m->tr.res[i].mult);
    return sum;
}

static int fam_delta(const PkMainGame *m, int d)
{
    if (m->tr.invert) {
        if (d > 0) d = -(d < m->fam_alcohol ? d : m->fam_alcohol);
        else if (d < 0) d = -d < 99 ? -d : 99;
    }
    if (m->tr.overkill_only) {
        int nv = m->fam_alcohol + d;
        if (nv >= m->fam_alcohol_max && nv < m->fam_alcohol_max + 10) d = (m->fam_alcohol_max - 6 < 0 ? 0 : m->fam_alcohol_max - 6) - m->fam_alcohol;
    }
    return d;
}

static void fam_add(PkMainGame *m, int d)
{
    m->fam_alcohol = m->fam_alcohol + d < 0 ? 0 : m->fam_alcohol + d;
    if (m->fam_alcohol >= m->fam_alcohol_max) m->fam_busted = 1;
}

int pkt_drink_fam(PkMainGame *m, const int *alc, int n, int commit)
{
    int sum = 0;
    for (int i = 0; i < n; i++) sum += clampi(alc[i], -99, 99);
    int d = fam_delta(m, sum);
    if (commit) fam_add(m, d);
    return d;
}

int pkt_would_bust_player(PkMainGame *m, const int *alc, int n)
{
    int s = player_sum(m, alc, n);
    for (int i = 0; i < m->tr.nres; i++)
        if (m->tr.res[i].kind == PKT_GIVE_DELTA) s = 0;
    return m->player_alcohol + s >= m->player_alcohol_max;
}

int pkt_drink_player(PkMainGame *m, const int *alc, int n, int commit)
{
    PkTrickState *t = &m->tr;
    int s = player_sum(m, alc, n), give = 0, has = 0;
    for (int i = 0; i < t->nres; i++)
        if (t->res[i].kind == PKT_GIVE_DELTA) { has = 1; give = s > 0 ? s : 0; s = 0; }
    if (!commit) return s;
    if (has) {
        int d = fam_delta(m, give);
        fam_add(m, d);
        MG_LOG("[TRICK] GiveDeltaAlcohol: %d para a Fam (%+d) -> %d/%d%s", give, d, m->fam_alcohol, m->fam_alcohol_max,
               m->fam_busted ? " (BUST)" : "");
    }
    t->nres = 0;
    /* cartas 101..204: menos 1 gole; em 0 saem da mao */
    for (int h = 0; h < m->nhand; h++) {
        PkHandCard *c = &m->hand[h];
        const PkSkillItem *it = &m->skills[c->skill_idx];
        if (!it->auto_remove || !it->nbuff) continue;
        if (c->remain > 0) c->remain--;
        if (c->remain > 0) continue;
        MG_LOG("[TRICK] carta %d acabou", it->id);
        memmove(c, c + 1, sizeof(*c) * (size_t)(m->nhand - h - 1));
        m->nhand--;
        h--;
    }
    /* Doping (OnUpdatedAlcoholByDrink, 1 vez) */
    for (int i = 0; i < t->ndoping; i++) {
        int16_t c[6];
        int k = 0;
        for (; k < n && k < 6; k++) c[k] = t->doping[i];
        if (k) draw_push(m, c, k, 0);
    }
    t->ndoping = 0;
    m->player_alcohol = m->player_alcohol + s < 0 ? 0 : m->player_alcohol + s;
    if (m->player_alcohol >= m->player_alcohol_max) m->player_busted = 1;
    return s;
}

void pkt_after_both_drank(PkMainGame *m, int ps, int fs)
{
    if (m->tr.max_down_done || !pkt_fam_eff(m, PKFR_PLAYER_MAX_DOWN)) return;
    m->tr.max_down_done = 1;
    if (ps > fs) return;
    m->tr.max_down += 10;
    pkmg_refresh_limits(m);
    MG_LOG("[TRICK] regra 17: jogador %d <= Fam %d -> maximo %d", ps, fs, m->player_alcohol_max);
    if (m->player_alcohol >= m->player_alcohol_max) m->player_busted = 1;
}

const char *pkt_after_cheer_script(PkMainGame *m, int *rank)
{
    PkTrickState *t = &m->tr;
    if (t->after_cheer_done) return NULL;
    for (int i = 0; i < t->nres; i++) {
        const PkSkillItem *it = &m->skills[t->res[i].skill];
        if (!it->active.after_cheer[0]) continue;
        t->after_cheer_done = 1;
        *rank = it->id > 0 && it->id < 256 ? t->used_rank[it->id] : 0;
        return it->active.after_cheer;
    }
    return NULL;
}

/* ---------------------------------------------------------------- regras da Fam */
const PkFamEff *pkt_fam_eff(const PkMainGame *m, int kind)
{
    for (int a = 0; a < 2; a++) {
        int i = m->tr.fam[a];
        if (i < 0 || i >= m->nfam_skills) continue;
        for (int k = 0; k < m->fam_skills[i].neff; k++)
            if (m->fam_skills[i].eff[k].kind == kind) return &m->fam_skills[i].eff[k];
    }
    return NULL;
}

/* grupos de conflito 0x144dcdc30 */
static uint32_t conflict(const PkFamSkillItem *it)
{
    uint32_t r = 0;
    for (int k = 0; k < it->neff; k++)
        switch (it->eff[k].kind) {
        case PKFR_DRAW_MOD: case PKFR_ASTAKILA: r |= 1; break;
        case PKFR_RESTRICT: r |= 2; break;
        case PKFR_COIN: r |= 4; break;
        case PKFR_GLASS_ALC: r |= 8; break;
        case PKFR_SEAL_RANDOM: case PKFR_LOCK_TYPE: r |= 16; break;
        case PKFR_REPLACE_RANDOM: case PKFR_CHANGE_ALL: r |= 32; break;
        default: break;
        }
    return r;
}

int pkt_fam_compatible(const PkMainGame *m, int a, int b)
{
    return a != b && a >= 0 && b >= 0 && !(conflict(&m->fam_skills[a]) & conflict(&m->fam_skills[b]));
}

int pkt_fam_available(const PkMainGame *m, int i)
{
    const PkFamSkillItem *it = &m->fam_skills[i];
    if (!it->enabled) return 0;
    int sp = 0;
    for (int u = 0; u < m->nunlocked; u++) sp += m->gs->drinks[m->unlocked[u]].special != 0;
    if (sp < it->need_special) return 0;
    for (int k = 0; k < it->nneed; k++)
        if (!pkmg_drink_unlocked(m, it->need[k])) return 0;
    if (it->need_fam_pct > 0 && !(m->hard && (m->hard_ignore >> it->id & 1u)) &&
        m->fam_alcohol * 100 < it->need_fam_pct * m->fam_alcohol_max) return 0;
    return 1;
}

static float weight_scale(const PkMainGame *m, int mode)   /* 0x144ded240 */
{
    float mx = (float)m->fam_alcohol_max, c = (float)m->fam_alcohol;
    if (mode == 1) return mx > 0.0f ? (c / mx > 1.0f ? 1.0f : c / mx) : 0.0f;
    if (mode == 2) return m->fam_alcohol_max > 0 && mx <= 2.0f * c ? 2.0f : 1.0f;
    return 1.0f;
}

static int pick_w(PkMainGame *m, const float *w, int n)
{
    float tot = 0.0f, acc = 0.0f;
    for (int i = 0; i < n; i++) tot += w[i] > 0.0f ? w[i] : 0.0f;
    if (n <= 0) return -1;
    if (tot <= 0.0f) return pkmg_rand_range(m, 0, n - 1);
    float r = (float)pkmg_rand(m) * 3.0518509447574615e-05f * tot;
    for (int i = 0; i < n; i++) {
        if (w[i] <= 0.0f) continue;
        acc += w[i];
        if (acc > r) return i;
    }
    for (int i = n - 1; i > 0; i--)
        if (w[i] > 0.0f) return i;
    return 0;
}

int pkt_fam_pick(PkMainGame *m)
{
    PkTrickState *t = &m->tr;
    int c[PKM_MAX_FAM_SKILLS], n = 0;
    float w[PKM_MAX_FAM_SKILLS];
    t->sug[0] = t->sug[1] = -1;
    t->sug_cost = -1;
    for (int i = 0; i < m->nfam_skills; i++) {
        const PkFamSkillItem *it = &m->fam_skills[i];
        if (it->weight <= 0.0f || !pkt_fam_available(m, i)) continue;
        c[n] = i;
        w[n++] = it->weight * weight_scale(m, it->scaling);
    }
    if (!n) return -1;
    float p = m->combo_chance < 0.0f ? 0.0f : m->combo_chance > 1.0f ? 1.0f : m->combo_chance;
    p *= weight_scale(m, 1);
    if (m->ncombos && p > 0.0f && (float)pkmg_rand(m) * 3.0518509447574615e-05f < p) {
        int k[PKT_MAX_COMBOS], nk = 0;
        float kw[PKT_MAX_COMBOS];
        for (int i = 0; i < m->ncombos; i++) {
            const PkFamCombo *q = &m->combos[i];
            if (q->weight <= 0.0f || (q->random_pair ? n < 2 : !pkt_fam_available(m, q->a) || !pkt_fam_available(m, q->b))) continue;
            float x = q->weight * weight_scale(m, q->scaling);
            if (m->hard && !q->random_pair)   /* FamSkillComboWeightMultipliers */
                for (int s = 0; s < 2; s++) x *= m->hard_combo_mult[m->fam_skills[s ? q->b : q->a].id & 31];
            k[nk] = i;
            kw[nk++] = x;
        }
        int s = nk ? pick_w(m, kw, nk) : -1;
        if (s >= 0) {
            const PkFamCombo *q = &m->combos[k[s]];
            if (!q->random_pair) {
                t->sug[0] = q->a;
                t->sug[1] = q->b;
                t->sug_cost = q->cost;
                return 0;
            }
            for (int tr = 0; tr < 32; tr++) {
                int a = c[pick_w(m, w, n)], b = c[pick_w(m, w, n)];
                if (!pkt_fam_compatible(m, a, b)) continue;
                int ca = m->fam_skills[a].change_cost, cb = m->fam_skills[b].change_cost;
                t->sug[0] = a;
                t->sug[1] = b;
                t->sug_cost = ca < 0 || cb < 0 ? -1 : (int)((float)(ca + cb) * (float)m->pair_cost_pct * 0.01f);
                return 0;
            }
        }
    }
    t->sug[0] = c[pick_w(m, w, n)];
    t->sug_cost = m->fam_skills[t->sug[0]].change_cost;
    return 0;
}

int pkt_fam_cost(const PkMainGame *m)
{
    int b = m->tr.sug_cost;
    if (b < 0) b = m->reroll_base * (m->tr.changes + 1);
    return (int)floorf((float)b * m->cost_coin_mult + 0.5f);
}

void pkt_fam_clear(PkMainGame *m)
{
    PkTrickState *t = &m->tr;
    t->fam[0] = t->fam[1] = -1;
    t->invert = t->overkill_only = 0;
    t->astakila = t->astakila_alc = 0;
    t->lock_type = -1;
    t->req_add = 0;
    t->req_mult = t->gain_mult = 1.0f;
    t->gauge_mult = 1;
    m->cost_coin_mult = 1.0f;
    m->trick_coin_cost = 0;
    m->forbid_trick_below_fam = m->only_same_trick = 0;
    for (int i = 0; i < m->nhand; i++) m->hand[i].sealed = 0;
}

static void lock_random_type(PkMainGame *m)
{
    int id[PKM_MAX_HAND], n = 0;
    for (int pass = 0; pass < 2 && !n; pass++)
        for (int h = 0; h < m->nhand; h++) {
            const PkSkillItem *it = &m->skills[m->hand[h].skill_idx];
            int dup = 0;
            if (!usable(it) || m->hand[h].sealed || (!pass && !pkmg_can_use(m, &m->hand[h], NULL))) continue;
            for (int k = 0; k < n; k++) dup |= id[k] == it->id;
            if (!dup) id[n++] = it->id;
        }
    if (!n) { MG_LOG("[TRICK] regra 12: nenhum truque na mao, nada a travar"); return; }
    int pick = id[pkmg_rand_range(m, 0, n - 1)];
    if (pick == CHECK_ID && n > 1 && pkmg_rand_range(m, 1, 3) == 1) pick = id[pkmg_rand_range(m, 0, n - 1)];
    m->tr.lock_type = pick;
    for (int h = 0; h < m->nhand; h++) {
        const PkSkillItem *it = &m->skills[m->hand[h].skill_idx];
        if (usable(it) && it->id != pick) m->hand[h].sealed = 1;
    }
    MG_LOG("[TRICK] regra 12: so a carta %d pode ser usada", pick);
}

static void seal_random(PkMainGame *m)
{
    int c[PKM_MAX_HAND], n = 0, s = 0;
    for (int h = 0; h < m->nhand; h++) {
        const PkSkillItem *it = &m->skills[m->hand[h].skill_idx];
        if (!usable(it)) continue;
        c[n++] = h;
        float p = it->id == CHECK_ID ? 0.25f : 1.0f / 3.0f;
        if ((float)pkmg_rand(m) * 3.0518509447574615e-05f < p) { m->hand[h].sealed = 1; s++; }
    }
    if (n && !s) m->hand[c[pkmg_rand_range(m, 0, n - 1)]].sealed = 1;
}

void pkt_fam_apply(PkMainGame *m)
{
    PkTrickState *t = &m->tr;
    pkt_fam_clear(m);
    t->fam[0] = t->sug[0];
    t->fam[1] = t->sug[1];
    for (int a = 0; a < 2; a++) {
        if (t->fam[a] < 0) continue;
        const PkFamSkillItem *it = &m->fam_skills[t->fam[a]];
        MG_LOG("[TRICK] ApplyFamSkill %d (%d efeito(s))%s", it->id, it->neff, a ? " em dupla" : "");
        for (int k = 0; k < it->neff; k++) {
            const PkFamEff *e = &it->eff[k];
            switch (e->kind) {
            case PKFR_GLASS_ALC: t->gauge_mult = (int)floorf(e->mag + 0.5f) < 1 ? 1 : (int)floorf(e->mag + 0.5f); break;
            case PKFR_COIN: m->cost_coin_mult = t->gain_mult = e->mag; break;
            case PKFR_ASTAKILA:
                m->fam_alcohol /= 2;
                t->astakila = 1;
                t->astakila_alc = m->fam_alcohol;
                break;
            case PKFR_RESTRICT:
                m->forbid_trick_below_fam = e->below_fam;
                m->only_same_trick = e->lock_first;
                m->trick_coin_cost = e->coin_cost;
                t->req_add = e->req_add;
                t->req_mult = e->req_mult;
                break;
            case PKFR_LOCK_TYPE: lock_random_type(m); break;
            case PKFR_SEAL_RANDOM: seal_random(m); break;
            case PKFR_CHANGE_ALL: pkt_change_all(m); break;
            case PKFR_REPLACE_RANDOM: {
                int c[PKM_MAX_HAND], n = 0;
                for (int h = 0; h < m->nhand; h++) {
                    int is = 0;
                    for (int q = 0; q < e->nrepl; q++) is |= m->skills[m->hand[h].skill_idx].id == e->repl[q];
                    if (!is) c[n++] = h;
                }
                if (!n || !e->nrepl) break;
                int h = c[pkmg_rand_range(m, 0, n - 1)], id = e->repl[pkmg_rand_range(m, 0, e->nrepl - 1)];
                int si = pk_maingame_find_skill(m, id);
                if (si < 0) break;
                MG_LOG("[TRICK] regra 15: carta %d -> %d", m->skills[m->hand[h].skill_idx].id, id);
                memset(&m->hand[h], 0, sizeof(m->hand[h]));
                m->hand[h].skill_idx = si;
                m->hand[h].remain = m->skills[si].auto_turns;
                pk_trophy_hand_card(id);   /* HANGOVER 0x144e0f570 */
                break;
            }
            case PKFR_FAM_INVERT: t->invert = 1; break;
            case PKFR_OVERKILL_ONLY: t->overkill_only = 1; break;
            case PKFR_PLAYER_MAX_DOWN: case PKFR_DRAW_MOD: break;   /* lidos na hora de beber / sortear */
            default: MG_LOG("[UNIMPLEMENTED] ApplyFamSkill %d: efeito %d", it->id, e->kind); break;
            }
        }
    }
    pkt_fam_deck_mod(m);
}

void pkt_gauge_add(PkMainGame *m, int drinks)
{
    int mx = m->fam_rule_gauge_max < 1 ? 1 : m->fam_rule_gauge_max;
    int tot = drinks * m->tr.gauge_mult + m->fam_rule_gauge + m->tr.gauge_excess;
    m->tr.gauge_excess = tot > mx ? tot - mx : 0;
    m->fam_rule_gauge = tot < mx ? tot : mx;
}

void pkt_gauge_reset(PkMainGame *m)
{
    int mx = m->fam_rule_gauge_max < 1 ? 1 : m->fam_rule_gauge_max, ex = m->tr.gauge_excess;
    if (m->fam_rule_gauge >= mx && ex >= 1) {
        m->fam_rule_gauge = ex < mx ? ex : mx;
        m->tr.gauge_excess = ex - m->fam_rule_gauge;
    } else {
        m->fam_rule_gauge = 0;
        m->tr.gauge_excess = 0;
    }
}

int pkt_cutin(const PkMainGame *m)
{
    /* EBCS_FamTrickCutIn: 1 Bottle, 2 Rule, 3 Card, 4 BottleBottle, 5 BottleRule, 6 BottleCard, 7 RuleRule, 8 RuleCard, 9 CardCard */
    static const uint8_t pair[4][4] = { { 0, 1, 2, 3 }, { 1, 4, 5, 6 }, { 2, 5, 7, 8 }, { 3, 6, 8, 9 } };
    int a = m->tr.sug[0] >= 0 ? m->fam_skills[m->tr.sug[0]].cutin_cat : 0;
    int b = m->tr.sug[1] >= 0 ? m->fam_skills[m->tr.sug[1]].cutin_cat : 0;
    return pair[a & 3][b & 3];
}
