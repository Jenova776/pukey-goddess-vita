/* Copos (ver pk_glass.h). Tudo extraido dos assets e do executavel:
 *
 * BCS_GlassPlacementHandler (StaticClass 0x144cfb700, ctor 0x144dc53b0): GlassesOnBoard +0x310, SpawnLocationOffset
 *   +0x320. AddGlassToBoard (virtual +0x738, 0x144dc54a0): transform do RootComponent do handler; com n copos ja na
 *   mesa soma sinal * ((n + 1) / 2) * SpawnLocationOffset, sinal = +1 se n impar, -1 se par (0 no centro, 1 a
 *   direita, 2 a esquerda...); SpawnActor(GlassClass), DrinkData (+0x2e0), PlacedBy (+0x2f8), bIsKnownToPlayer
 *   (+0x2ee) / bIsKnownToBartender (+0x2ef) = 1 conforme quem colocou (ninguem = os dois). bIsOpenedToPlayer fica 0.
 *   No nivel LV_Sandbox_MainGame_GamePlay: handler em (0,-140,141), SpawnLocationOffset (26,0,0).
 * GetDrinkData (0x144e09f50): TMap DrinkID -> BCS_DrinkDataAsset; aqui: varre Gameplay/MainGame/Drink/DA_Drink_*
 *   e compara DrinkID.
 * BP_Glass (bytecode, assets_test/kismet_glass.txt):
 *   - PaperFlipbook_Glass: relativo (0,0,-10), escala 0,025, MI_SpriteMaterialMask (masked, sem luz). Sprite: eixo X
 *     do sprite = X do mundo, eixo Y = Z (Paper2D). Flipbooks do CDO: Start PF_GLASS_A_TYPEA_START (sem loop ->
 *     "Finished Start Animation" -> Loop PF_GLASS_A_TYPEA_LOOP em loop), Pick PF_GLASS_A_TYPEA_SELECT (sem loop ->
 *     FinishedPickAnimation -> Selected PF_GLASS_A_TYPEB em loop).
 *   - BeginPlay: Default Color = (0.8,0.8,0.8,1), ou Minus Color se DrinkData.Alcohol < 0; Timeline (balanco, 1,95 s
 *     em loop) com SetNewTime(Random 0..2) e SetPlayRate(Random 0,3..0,8); PlacedBy == Bartender -> "Play Put Glass
 *     From Fam" (Loop + Timeline_0 0,3 s: Y = Ease(handler.Y - 20, handler.Y, curva, Linear), SE PutGlass), senao
 *     "Play Sprite Start Animation".
 *   - Foco (BeginCursorOver): SE FocusGlass, cor = Default * 2 (Minus Focus Color se negativo... o select do BP usa
 *     sempre a 1a opcao), IsFocused; fim do foco: cor = Default.
 *   - Clique com foco: Select(Player) -> BCS_Glass.Select (OnSelected -> WaitSelectGlass.HandleGlassSelected
 *     0x144ce3cc0), SE SelectGlass, Pick, IsSelected.
 *   - Componente "Scale" (filho do root): posicao = Location * 0,5 e pitch = Pitch * 8 do Timeline; escala 0,8 com
 *     foco, senao 0,6. Filhos SM_DrinkPlane0/1 (Shape_Plane 100x100 no plano XY, rotacao roll 90, escala
 *     (0.13125,0.175,0.13125)), material BaseM_T2DArrayAnimation_RemovePostProcess_CustomDepth (translucido) com
 *     TextureArray = T2DA_Number (BGRA8 317x438 x24: 0-9, 10 "?", 11-21 rosa (foco), 22/23 "-").
 *   - "Update Text V2": valor = trunc(Alcohol * EffectToDrink.Multiplier) em -99..99; um digito (0..9): so Plane1 em
 *     (0,0,9), fatia = (aberto ? digito : 10) + (foco ? 11 : 0). Dois digitos/negativo aberto: Plane0/1 em (-7,0,9)/(7,0,9)
 *     (foco +-5) + BCS_Glass.ApplyWideNumber (UNIMPL).
 *   - NS_Glass em (0,0,-20) (Active Effect ao abrir para o jogador; Deactive Effect ao fechar): 1 particula de malha
 *     Shape_Plane x 0,21 deitada, MI_Mat_Circle (T_MAT_CIRCLE, Color (1,1,1,0.7144)), girando 1,257 rad/s (literais 0.21 e 1.257 do SpawnScript;
 *     o sentido do giro nao foi lido); escala do componente = Timeline_1 para a frente / Timeline_2 ao contrario.
 *   - DrinkData.PlayEffects(ToGlass/ToDrink): nenhum DA_Drink_* preenche os efeitos visuais -> nada a fazer.
 * MPC_WaitSelectGlass: nenhum material do jogo (M_*, BaseM_*) o usa. */
#include "pk_glass.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pk_bpclass.h"
#include "pk_smesh.h"   /* pk_game_path_to_ios */
#include "pk_zen.h"

#ifdef __vita__
#include "pk_log.h"
#define GL_LOG pk_logf
#else
#define GL_LOG(...) (fprintf(stderr, __VA_ARGS__), fputc('\n', stderr))
#endif

#define GLASS_BP   "/Game/Bacchus/Gameplay/Prop/Glass/BP_Glass"
#define DRINK_DIR  "PUKEY_GODDESS_SHOT_TRICK/Content/Bacchus/Gameplay/MainGame/Drink/DA_Drink_"

static float rdf(const uint8_t *p) { float f; memcpy(&f, p, 4); return f; }
static double rdd(const uint8_t *p) { double d; memcpy(&d, p, 8); return d; }

typedef struct {
    uint8_t     *b;
    size_t       n;
    PkZenPackage z;
} Pkg;

static int pkg_open(PkIoStore *ios, const char *game_path, Pkg *p)
{
    char ip[320];
    memset(p, 0, sizeof(*p));
    pk_game_path_to_ios(game_path, ip, sizeof(ip));
    int idx = pk_ios_find(ios, ip);
    if (idx < 0 || pk_ios_read_all(ios, (uint32_t)idx, &p->b, &p->n) != 0) { GL_LOG("[GLASS] nao achei %s", ip); return -1; }
    if (pk_zen_parse(&p->z, p->b, p->n) != 0) { free(p->b); p->b = NULL; return -2; }
    return 0;
}

static void pkg_close(Pkg *p)
{
    if (!p->b) return;
    pk_zen_free(&p->z);
    free(p->b);
    p->b = NULL;
}

/* props de um export de classe nativa 'cls' (ou do tipo BP, se cls NULL) */
static int read_export(PkSchema *s, PkIoStore *ios, Pkg *p, uint32_t e, const char *cls, PkPropVal *v, int max)
{
    int t = cls ? pk_schema_find(s, cls, 0) : pk_bp_export_type(s, ios, &p->z, e);
    if (t < 0) return -1;
    const PkZenExport *x = &p->z.exports[e];
    const uint8_t *d = p->b + p->z.header_size + x->serial_offset;
    int cnt = 0;
    const char *err = NULL;
    if (!pk_uprops_read(s, t, d, d + x->serial_size, v, max, &cnt, &err)) {
        GL_LOG("[GLASS] export %u ilegivel: %s", e, err ? err : "?");
        return -1;
    }
    return cnt;
}

static int find_export(const PkSchema *s, const Pkg *p, const char *cls)
{
    for (uint32_t e = 0; e < p->z.export_count; e++) {
        const char *c = pk_schema_script_name(s, p->z.exports[e].class_index);
        if (c && !strcmp(c, cls)) return (int)e;
    }
    return -1;
}

static const char *export_name(const Pkg *p, uint32_t e)
{
    uint32_t n = p->z.exports[e].name;
    return n < p->z.name_count ? p->z.names[n] : "";
}

/* ---- curvas ---- */
float pk_curve_eval(const PkCurve *c, float t)
{
    if (c->n <= 0) return 0.0f;
    if (t <= c->t[0]) return c->v[0];
    if (t >= c->t[c->n - 1]) return c->v[c->n - 1];
    int i = 0;
    while (i + 1 < c->n && t >= c->t[i + 1]) i++;
    float dt = c->t[i + 1] - c->t[i];
    if (dt <= 0.0f) return c->v[i + 1];
    float a = (t - c->t[i]) / dt;
    if (c->interp[i] == 1) return c->v[i];
    if (c->interp[i] == 0) return c->v[i] + (c->v[i + 1] - c->v[i]) * a;
    /* cubica (Hermite com as tangentes da chave, como FRichCurve::Eval sem pesos) */
    float p0 = c->v[i], p1 = c->v[i + 1], m0 = c->lt[i] * dt, m1 = c->at[i + 1] * dt;
    float a2 = a * a, a3 = a2 * a;
    return (2 * a3 - 3 * a2 + 1) * p0 + (a3 - 2 * a2 + a) * m0 + (-2 * a3 + 3 * a2) * p1 + (a3 - a2) * m1;
}

/* struct RichCurve em v -> chaves */
static void curve_read(PkSchema *s, const PkPropVal *v, PkCurve *c)
{
    memset(c, 0, sizeof(*c));
    if (!v || v->zero) return;
    PkPropVal kv[16];
    int cnt = 0;
    const char *err = NULL;
    if (!pk_uprops_read(s, v->p->stype, v->data, v->data + v->size, kv, 16, &cnt, &err)) return;
    const PkPropVal *k = pk_uprops_find(kv, cnt, "Keys");
    const uint8_t *el[PK_CURVE_MAX];
    int n = k ? pk_prop_array(s, k, el, PK_CURVE_MAX) : 0;
    for (int i = 0; i < n; i++) {
        c->interp[i] = el[i][0];
        c->t[i] = rdf(el[i] + 3);
        c->v[i] = rdf(el[i] + 7);
        c->at[i] = rdf(el[i] + 11);
        c->lt[i] = rdf(el[i] + 19);
    }
    c->n = n > 0 ? n : 0;
}

/* export CurveFloat (comp < 0) ou CurveVector (FloatCurves[comp]) */
static void curve_export(PkSchema *s, PkIoStore *ios, Pkg *p, int e, int comp, PkCurve *c)
{
    PkPropVal v[16];
    memset(c, 0, sizeof(*c));
    if (e < 0 || (uint32_t)e >= p->z.export_count) return;
    int cnt = read_export(s, ios, p, (uint32_t)e, comp < 0 ? "CurveFloat" : "CurveVector", v, 16);
    for (int i = 0; i < cnt; i++)
        if (!strcmp(v[i].p->name, comp < 0 ? "FloatCurve" : "FloatCurves") && (comp < 0 || v[i].elem == comp))
            curve_read(s, &v[i], c);
}

/* TimelineTemplate com VariableName 'name': duracao, curva do 1o FloatTrack e do 1o VectorTrack (exports) */
static float timeline_read(PkSchema *s, PkIoStore *ios, Pkg *p, const char *name, int *fexp, int *vexp)
{
    PkPropVal v[16];
    *fexp = *vexp = -1;
    for (uint32_t e = 0; e < p->z.export_count; e++) {
        const char *c = pk_schema_script_name(s, p->z.exports[e].class_index);
        if (!c || strcmp(c, "TimelineTemplate")) continue;
        int cnt = read_export(s, ios, p, e, "TimelineTemplate", v, 16);
        const PkPropVal *vn = pk_uprops_find(v, cnt, "VariableName");
        char nb[64];
        if (!vn || strcmp(pk_prop_name(vn, &p->z, nb, sizeof(nb)), name)) continue;
        const char *tn[2] = { "FloatTracks", "VectorTracks" };
        int *out[2] = { fexp, vexp };
        for (int k = 0; k < 2; k++) {
            const PkPropVal *tr = pk_uprops_find(v, cnt, tn[k]);
            const uint8_t *el[1];
            if (!tr || pk_prop_array(s, tr, el, 1) < 1) continue;
            PkPropVal tv[8];
            int tc = 0;
            const char *err = NULL;
            const PkSProp *inner = &tr->p->kids[0];
            if (!pk_uprops_read(s, inner->stype, el[0], tr->data + tr->size, tv, 8, &tc, &err)) continue;
            const PkPropVal *cv = pk_uprops_find(tv, tc, k ? "CurveVector" : "CurveFloat");
            int32_t o = cv ? pk_prop_i32(cv) : 0;
            if (o > 0) *out[k] = o - 1;
        }
        const PkPropVal *len = pk_uprops_find(v, cnt, "TimelineLength");
        return len ? pk_prop_f32(len) : 5.0f;   /* UTimelineTemplate: TimelineLength padrao 5 */
    }
    GL_LOG("[GLASS] Timeline %s nao encontrado", name);
    return 0.0f;
}

/* ---- PaperSprite / PaperFlipbook ---- */
static int sprite_load(PkSchema *s, PkIoStore *ios, const char *path, PkSprite *o)
{
    Pkg p;
    memset(o, 0, sizeof(*o));
    if (pkg_open(ios, path, &p) != 0) return -1;
    int e = find_export(s, &p, "PaperSprite"), rc = -2;
    PkPropVal v[32];
    int cnt = e >= 0 ? read_export(s, ios, &p, (uint32_t)e, "PaperSprite", v, 32) : -1;
    const PkPropVal *t = cnt > 0 ? pk_uprops_find(v, cnt, "BakedSourceTexture") : NULL;
    const PkPropVal *rd = cnt > 0 ? pk_uprops_find(v, cnt, "BakedRenderData") : NULL;
    const uint8_t *el[6];
    if (t && rd && pk_zen_import_package(&p.z, pk_prop_i32(t), o->tex, sizeof(o->tex)) == 0 &&
        pk_prop_array(s, rd, el, 6) == 6) {
        for (int i = 0; i < 6; i++)
            for (int k = 0; k < 4; k++) o->v[i][k] = (float)rdd(el[i] + 8 * k);
        rc = 0;
    } else {
        GL_LOG("[GLASS] sprite %s sem textura/render data (BakedRenderData com != 6 vertices = UNIMPL)", path);
    }
    pkg_close(&p);
    return rc;
}

static int flipbook_load(PkSchema *s, PkIoStore *ios, const char *path, PkFlipbook *fb)
{
    Pkg p;
    memset(fb, 0, sizeof(*fb));
    snprintf(fb->path, sizeof(fb->path), "%s", path);
    if (pkg_open(ios, path, &p) != 0) return -1;
    int e = find_export(s, &p, "PaperFlipbook");
    PkPropVal v[16];
    int cnt = e >= 0 ? read_export(s, ios, &p, (uint32_t)e, "PaperFlipbook", v, 16) : -1;
    const PkPropVal *fps = cnt > 0 ? pk_uprops_find(v, cnt, "FramesPerSecond") : NULL;
    const PkPropVal *kf = cnt > 0 ? pk_uprops_find(v, cnt, "KeyFrames") : NULL;
    fb->fps = fps ? pk_prop_f32(fps) : 15.0f;   /* UPaperFlipbook: FramesPerSecond padrao 15 */
    const uint8_t *el[128];
    int n = kf ? pk_prop_array(s, kf, el, 128) : 0;
    int32_t imp[128];
    int run[128], total = 0;
    for (int i = 0; i < n; i++) {
        PkPropVal kv[4];
        int kc = 0;
        const char *err = NULL;
        imp[i] = 0;
        run[i] = 1;   /* FPaperFlipbookKeyFrame: FrameRun padrao 1 */
        if (pk_uprops_read(s, kf->p->kids[0].stype, el[i], kf->data + kf->size, kv, 4, &kc, &err)) {
            const PkPropVal *sp = pk_uprops_find(kv, kc, "Sprite"), *fr = pk_uprops_find(kv, kc, "FrameRun");
            imp[i] = sp ? pk_prop_i32(sp) : 0;
            if (fr) run[i] = pk_prop_i32(fr);
        }
        total += run[i] > 0 ? run[i] : 0;
    }
    if (n < 0) n = 0;
    if (total <= 0 || total > 4096) total = 0;
    fb->frame = (short *)calloc((size_t)total + 1, sizeof(short));
    fb->spr = (PkSprite *)calloc((size_t)n + 1, sizeof(PkSprite));
    int32_t simp[128];
    for (int i = 0, f = 0; i < n; i++) {
        int si = -1;
        for (int k = 0; k < fb->nspr; k++)
            if (simp[k] == imp[i]) si = k;
        if (si < 0) {
            char sp[160];
            if (pk_zen_import_package(&p.z, imp[i], sp, sizeof(sp)) == 0 && sprite_load(s, ios, sp, &fb->spr[fb->nspr]) == 0) {
                simp[fb->nspr] = imp[i];
                si = fb->nspr++;
            }
        }
        for (int r = 0; r < run[i] && f < total; r++) fb->frame[f++] = (short)si;
    }
    fb->nframes = total;
    pkg_close(&p);
    GL_LOG("[GLASS] %s: %d quadros a %.0f fps, %d sprites", path, fb->nframes, fb->fps, fb->nspr);
    return fb->nspr > 0 ? 0 : -3;
}

static void flipbook_free(PkFlipbook *fb)
{
    free(fb->frame);
    free(fb->spr);
    memset(fb, 0, sizeof(*fb));
}

static const PkSprite *flipbook_sprite(const PkFlipbook *fb, float t, int loop)
{
    if (fb->nframes <= 0) return NULL;
    int f = (int)floorf(t * fb->fps);
    f = loop ? f % fb->nframes : (f >= fb->nframes ? fb->nframes - 1 : f);
    if (f < 0) f = 0;
    int si = fb->frame[f];
    return si >= 0 ? &fb->spr[si] : NULL;
}

/* ---- sistema ---- */
static uint32_t g_rng = 0x12345678u;
static float frand(float a, float b)
{
    g_rng = g_rng * 1664525u + 1013904223u;
    return a + (b - a) * (float)(g_rng >> 8) / 16777216.0f;
}

static int  drinks_load(PkGlassSys *gs, int max);
static void board_update(PkGlassSys *gs, float dt);
static void shuffle_update(PkGlassSys *gs, float dt);
static void shuffle_load(PkGlassSys *gs);

static void lincol(const PkPropVal *v, float out[4])
{
    if (v && !v->zero && v->size >= 16)
        for (int k = 0; k < 4; k++) out[k] = rdf(v->data + 4 * k);
}

int pk_glass_init(PkGlassSys *gs, PkIoStore *ios, PkSchema *s, const float handler[3], const float offset[3])
{
    int rc = pk_glass_init_begin(gs, ios, s, handler, offset);
    while (rc > 0) rc = pk_glass_init_step(gs);
    return rc;
}

/* carga em partes (1 = falta, 0 = pronto, < 0 = erro): o main.c faz uma por vez durante os quadrinhos do prologo */
int pk_glass_init_begin(PkGlassSys *gs, PkIoStore *ios, PkSchema *s, const float handler[3], const float offset[3])
{
    memset(gs, 0, sizeof(*gs));
    gs->ios = ios;
    gs->s = s;
    gs->picked = -1;
    memcpy(gs->handler, handler, sizeof(gs->handler));
    memcpy(gs->offset, offset, sizeof(gs->offset));
    Pkg p;
    if (pkg_open(ios, GLASS_BP, &p) != 0) return -1;
    /* CDO: flipbooks e cores */
    static const char *fbn[PKG_FB_COUNT] = { "Flipbook Start", "Flipbook Loop", "Flipbook Selected", "Flipbook Pick" };
    for (uint32_t e = 0; e < p.z.export_count; e++) {
        if (strncmp(export_name(&p, e), "Default__", 9)) continue;
        PkPropVal v[64];
        int cnt = read_export(s, ios, &p, e, NULL, v, 64);
        for (int k = 0; k < PKG_FB_COUNT; k++) {
            const PkPropVal *f = pk_uprops_find(v, cnt, fbn[k]);
            char fp[160];
            if (f && pk_zen_import_package(&p.z, pk_prop_i32(f), fp, sizeof(fp)) == 0) flipbook_load(s, ios, fp, &gs->fb[k]);
        }
        static const float one[4] = { 1, 1, 1, 1 };
        memcpy(gs->col_minus, one, sizeof(one));
        memcpy(gs->col_minus_focus, one, sizeof(one));
        lincol(pk_uprops_find(v, cnt, " Minus Color"), gs->col_minus);   /* o nome da variavel comeca com espaco */
        lincol(pk_uprops_find(v, cnt, "Minus Focus Color"), gs->col_minus_focus);
        break;
    }
    /* Default Color do BeginPlay (bytecode 2245) */
    gs->col_default[0] = gs->col_default[1] = gs->col_default[2] = 0.8f;
    gs->col_default[3] = 1.0f;
    int fe, ve;
    gs->wob_len = timeline_read(s, ios, &p, "Timeline", &fe, &ve);
    curve_export(s, ios, &p, fe, -1, &gs->pitch);
    curve_export(s, ios, &p, ve, 0, &gs->loc);   /* as 3 componentes sao iguais no asset */
    for (int i = 0; i < 2; i++) {
        gs->ring_len[i] = timeline_read(s, ios, &p, i ? "Timeline_2" : "Timeline_1", &fe, &ve);
        curve_export(s, ios, &p, fe, -1, &gs->ring_c[i]);
    }
    gs->slide_len = timeline_read(s, ios, &p, "Timeline_0", &fe, &ve);
    curve_export(s, ios, &p, fe, -1, &gs->slide);
    pkg_close(&p);
    /* CurveFloat_GlassMoveToCenter (GA_MainGameState_SelectedGlassBoth): 2 chaves cubicas 0..0,3 s */
    Pkg cp;
    if (pkg_open(ios, "/Game/Bacchus/Gameplay/MainGame/State/CurveFloat_GlassMoveToCenter", &cp) == 0) {
        int ce = find_export(s, &cp, "CurveFloat");
        if (ce >= 0) {
            curve_export(s, ios, &cp, ce, -1, &gs->center_curve);
            if (gs->center_curve.n > 0) gs->center_len = gs->center_curve.t[gs->center_curve.n - 1];
        }
        pkg_close(&cp);
    }
    return 1;
}

int pk_glass_init_step(PkGlassSys *gs)
{
    if (drinks_load(gs, 2)) return 1;
    shuffle_load(gs);
    gs->ok = gs->fb[PKG_FB_START].nspr && gs->fb[PKG_FB_LOOP].nspr;
    GL_LOG("[GLASS] pronto=%d: balanco %.2f s (%d+%d chaves), deslize %.2f s (%d chaves), handler (%.0f %.0f %.0f) "
           "passo (%.0f %.0f %.0f)", gs->ok, gs->wob_len, gs->pitch.n, gs->loc.n, gs->slide_len, gs->slide.n,
           gs->handler[0], gs->handler[1], gs->handler[2], gs->offset[0], gs->offset[1], gs->offset[2]);
    return gs->ok ? 0 : -2;
}

void pk_glass_free(PkGlassSys *gs)
{
    for (int k = 0; k < PKG_FB_COUNT; k++) flipbook_free(&gs->fb[k]);
    for (int k = 0; k < 4; k++) flipbook_free(&gs->fx_fb[k]);
    memset(gs, 0, sizeof(*gs));
}

int pk_flipbook_load(PkSchema *s, PkIoStore *ios, const char *path, PkFlipbook *fb)
{
    return flipbook_load(s, ios, path, fb);
}

void pk_flipbook_free(PkFlipbook *fb) { flipbook_free(fb); }

/* catalogo: todos os DA_Drink_* (GetDrinkData 0x144e09f50 = TMap DrinkID -> asset) */
/* ate max arquivos por chamada; 1 = ainda falta */
static int drinks_load(PkGlassSys *gs, int max)
{
    for (uint32_t i = gs->ld_file; i < gs->ios->file_count && gs->ndrinks < PKG_MAX_DRINKS; i++) {
        const char *fp = gs->ios->files[i].path;
        if (strncmp(fp, DRINK_DIR, sizeof(DRINK_DIR) - 1)) continue;
        if (max-- <= 0) { gs->ld_file = i; return 1; }
        uint8_t *b = NULL;
        size_t n = 0;
        if (pk_ios_read_all(gs->ios, gs->ios->files[i].toc_index, &b, &n) != 0) continue;
        Pkg p;
        memset(&p, 0, sizeof(p));
        p.b = b;
        p.n = n;
        if (pk_zen_parse(&p.z, b, n) == 0) {
            int e = find_export(gs->s, &p, "BCS_DrinkDataAsset");
            PkPropVal v[32];
            int cnt = e >= 0 ? read_export(gs->s, gs->ios, &p, (uint32_t)e, "BCS_DrinkDataAsset", v, 32) : -1;
            const PkPropVal *x;
            if (cnt > 0 && (x = pk_uprops_find(v, cnt, "DrinkID"))) {
                PkDrinkInfo *d = &gs->drinks[gs->ndrinks++];
                memset(d, 0, sizeof(*d));
                d->id = pk_prop_i32(x);
                d->alcohol = (x = pk_uprops_find(v, cnt, "Alcohol")) ? pk_prop_i32(x) : 0;
                d->tp = (x = pk_uprops_find(v, cnt, "TP")) ? pk_prop_i32(x) : 0;
                d->follows_fam = (x = pk_uprops_find(v, cnt, "bAlcoholFollowsBartender")) ? pk_prop_bool(x) : 0;
                d->special = (x = pk_uprops_find(v, cnt, "bIsSpecial")) ? pk_prop_bool(x) : 0;
                if ((x = pk_uprops_find(v, cnt, "Icon"))) pk_zen_import_package(&p.z, pk_prop_i32(x), d->icon, sizeof(d->icon));
                if ((x = pk_uprops_find(v, cnt, "AdditionalSpecialSkill")))
                    pk_zen_import_package(&p.z, pk_prop_i32(x), d->add_special, sizeof(d->add_special));
                if ((x = pk_uprops_find(v, cnt, "AdditionalSkills")) && x->p->nkids > 0) {
                    const uint8_t *el[PKG_MAX_ADD_SKILLS];
                    int na = pk_prop_array(gs->s, x, el, PKG_MAX_ADD_SKILLS);
                    for (int k = 0; k < na; k++) {
                        PkPropVal av[4];
                        int ac = 0;
                        const char *aerr = NULL;
                        if (!pk_uprops_read(gs->s, x->p->kids[0].stype, el[k], x->data + x->size, av, 4, &ac, &aerr))
                            continue;
                        const PkPropVal *sk = pk_uprops_find(av, ac, "Skill");
                        const PkPropVal *wt = pk_uprops_find(av, ac, "Weight");
                        char sp[128] = { 0 };
                        if (sk && pk_zen_import_package(&p.z, pk_prop_i32(sk), sp, sizeof(sp)) == 0 && sp[0]) {
                            snprintf(d->add_skill[d->n_add_skill], sizeof(d->add_skill[0]), "%s", sp);
                            d->add_weight[d->n_add_skill] = wt ? pk_prop_i32(wt) : 1;
                            d->n_add_skill++;
                        }
                    }
                }
                if ((x = pk_uprops_find(v, cnt, "DrinkName")) && !x->zero && x->size > 4) {
                    /* FText de tabela: u32 flags, i8 11, FName tabela, FString chave */
                    const uint8_t *q = x->data + 4 + 1 + 8;
                    int32_t len;
                    memcpy(&len, q, 4);
                    if (len > 0 && len < (int32_t)sizeof(d->name_key) && q + 4 + len <= x->data + x->size)
                        snprintf(d->name_key, sizeof(d->name_key), "%.*s", (int)len - 1, (const char *)q + 4);
                }
                /* caminho do pacote: PUKEY_GODDESS_SHOT_TRICK/Content/X.uasset -> /Game/X */
                const char *r = strstr(fp, "/Content/");
                if (r) {
                    snprintf(d->path, sizeof(d->path), "/Game/%s", r + 9);
                    char *dot = strrchr(d->path, '.');
                    if (dot) *dot = 0;
                }
            }
            pk_zen_free(&p.z);
        }
        free(b);
    }
    GL_LOG("[GLASS] %d bebidas no catalogo", gs->ndrinks);
    return 0;
}

const PkDrinkInfo *pk_glass_drink(const PkGlassSys *gs, int drink_id)
{
    for (int i = 0; i < gs->ndrinks; i++)
        if (gs->drinks[i].id == drink_id) return &gs->drinks[i];
    return NULL;
}

int pk_glass_drink_index(const PkGlassSys *gs, const char *da_path)
{
    for (int i = 0; i < gs->ndrinks; i++)
        if (!strcmp(gs->drinks[i].path, da_path)) return i;
    return -1;
}

static void play(PkGlass *g, int fb, int loop)
{
    g->fb = fb;
    g->fb_t = 0.0f;
    g->fb_loop = loop;
    g->fb_done = 0;
}

int pk_glass_add(PkGlassSys *gs, int drink_id, int placed_by)
{
    if (!gs->ok || gs->n >= PKG_MAX) { GL_LOG("[GLASS] AddGlass %d ignorado (sistema %d, %d copos)", drink_id, gs->ok, gs->n); return -1; }
    int n = 0;
    for (int i = 0; i < gs->n; i++) n += gs->g[i].alive;
    PkGlass *g = &gs->g[gs->n];
    memset(g, 0, sizeof(*g));
    g->alive = 1;
    g->drink_id = drink_id;
    g->placed_by = placed_by;
    const PkDrinkInfo *di = pk_glass_drink(gs, drink_id);
    g->alcohol = di ? di->alcohol : 0;
    g->mult = 1.0f;
    if (!di) GL_LOG("[GLASS] DrinkID %d sem DA_Drink (GetDrinkData nulo)", drink_id);
    float sign = (n & 1) ? 1.0f : -1.0f, k = (float)((n + 1) / 2);
    for (int c = 0; c < 3; c++) g->pos[c] = gs->handler[c] + (n > 0 ? sign * k * gs->offset[c] : 0.0f);
    memcpy(g->color, g->alcohol < 0 ? gs->col_minus : gs->col_default, sizeof(g->color));
    g->wob_t = frand(0.0f, 2.0f);
    g->wob_rate = frand(0.3f, 0.8f);
    g->slide_t = -1.0f;
    if (placed_by == 2) {
        play(g, PKG_FB_LOOP, 1);
        g->slide_t = 0.0f;
        gs->events |= PKG_EV_PUT;
    } else {
        play(g, PKG_FB_START, 0);
    }
    GL_LOG("[GLASS] AddGlass DrinkID %d (alcool %d) por %d em (%.0f %.0f %.0f)", drink_id, g->alcohol, placed_by, g->pos[0],
           g->pos[1], g->pos[2]);
    return gs->n++;
}

void pk_glass_open(PkGlassSys *gs, int idx)
{
    /* BCS_Glass.OpenToPlayer: bIsOpenedToPlayer = 1 -> numero aparece e o circulo acende (Active Effect; nada muda se o
     * Timeline_1 ja esta tocando) */
    if (idx < 0 || idx >= gs->n) return;
    if (!gs->g[idx].opened || gs->g[idx].ring_dir <= 0) { gs->g[idx].ring = 0.0f; gs->g[idx].ring_dir = 1; }
    gs->g[idx].opened = 1;
}

void pk_glass_label(PkGlassSys *gs, int drink_id, const char *text)
{
    int d = text && text[0] >= '0' && text[0] <= '9' && !text[1] ? text[0] - '0' + 1 : 0, n = 0;
    if (text && text[0] && !d) GL_LOG("[UNIMPLEMENTED] WB_GlassLabel com texto \"%s\" (LabelText)", text);
    for (int i = 0; i < gs->n; i++)
        if (gs->g[i].alive && gs->g[i].drink_id == drink_id) { gs->g[i].label = d; n++; }
    GL_LOG("[GLASS] SetGlassLabel %d: %d copo(s)", drink_id, n);
}

void pk_glass_remove_all(PkGlassSys *gs)
{
    GL_LOG("[GLASS] RemoveAllGlasses (%d)", gs->n);
    gs->n = 0;
    gs->waiting = 0;
    gs->picked = -1;
}

void pk_glass_reset(PkGlassSys *gs)
{
    /* BCS_GlassPlacementHandler::Reset (0x144dc6b10): DestroyActor em todos os GlassesOnBoard e zera o array */
    GL_LOG("[GLASS] Reset (%d copos)", gs->n);
    gs->n = 0;
    gs->waiting = 0;
    gs->picked = -1;
}

int pk_glass_take_selected(PkGlassSys *gs, int by, int *drink_id, int *alcohol)
{
    /* BCS_GlassPlacementHandler::TakeSelectedGlass (0x144dc7250): busca 1o copo com SelectedBy == by, remove e destroi */
    for (int i = 0; i < gs->n; i++) {
        if (!gs->g[i].alive || gs->g[i].selected_by != by) continue;
        if (drink_id) *drink_id = gs->g[i].drink_id;
        if (alcohol) *alcohol = pk_glass_value(&gs->g[i]);
        for (int j = i + 1; j < gs->n; j++) gs->g[j - 1] = gs->g[j];
        gs->n--;
        return 1;
    }
    return 0;
}

int pk_glass_value(const PkGlass *g)
{
    int v = (int)((float)g->alcohol * g->mult);
    return v < -99 ? -99 : v > 99 ? 99 : v;
}

void pk_glass_remove(PkGlassSys *gs, int idx)
{
    if (idx < 0 || idx >= gs->n) return;
    for (int j = idx + 1; j < gs->n; j++) gs->g[j - 1] = gs->g[j];
    gs->n--;
    GL_LOG("[GLASS] RemoveGlassFromBoard %d (restam %d)", idx, gs->n);
}

/* PF_TRICKEFFECT_*: escala e posicao dos GA_SkillEffect_SelectGlass_* (martelo: copo + (0,0,20), 0,06; os outros sao o
 * PaperFlipbook_OpenToPlayer do BP_Glass) */
void pk_glass_fx(PkGlassSys *gs, int idx, int fx)
{
    static const char *const k_n[4] = { "FIRE_A", "THUNDER_A", "HAMMER_A", "SMOKE_A" };
    if (idx < 0 || idx >= gs->n || fx < 0 || fx > 3) return;
    if (!gs->fx_fb[fx].nframes) {
        char p[128];
        snprintf(p, sizeof(p), "/Game/Bacchus/Art/Effect/TrickEffect/Animation/PF_TRICKEFFECT_%s", k_n[fx]);
        if (flipbook_load(gs->s, gs->ios, p, &gs->fx_fb[fx]) != 0) { GL_LOG("[GLASS] %s nao carregou", p); return; }
    }
    int k = 0;
    while (k < 3 && gs->fx[k].id) k++;
    gs->fx[k].id = fx + 1;
    gs->fx[k].t = 0.0f;
    memcpy(gs->fx[k].pos, gs->g[idx].pos, sizeof(gs->fx[k].pos));
}

int pk_glass_location_offset(const PkGlassSys *gs, int idx, float out[3])
{
    /* BCS_GlassPlacementHandler::GetGlassLocationOffset (0x144dc62a0): glass_pos - handler_pos */
    if (!gs || idx < 0 || idx >= gs->n || !gs->g[idx].alive) {
        out[0] = out[1] = out[2] = 0.0f;
        return -1;
    }
    for (int k = 0; k < 3; k++) out[k] = gs->g[idx].pos[k] - gs->handler[k];
    return 0;
}

void pk_glass_set_pos(PkGlassSys *gs, int idx, const float pos[3])
{
    if (!gs || idx < 0 || idx >= gs->n || !gs->g[idx].alive) return;
    for (int k = 0; k < 3; k++) gs->g[idx].pos[k] = pos[k];
}

float pk_glass_eval_center_curve(const PkGlassSys *gs, float t)
{
    if (!gs || gs->center_curve.n <= 0) return t >= 0.3f ? 1.0f : (t <= 0.0f ? 0.0f : t / 0.3f);
    return pk_curve_eval(&gs->center_curve, t);
}

static void set_focus(PkGlassSys *gs, int idx)
{
    for (int i = 0; i < gs->n; i++) {
        PkGlass *g = &gs->g[i];
        int f = i == idx;
        if (g->focused == f || g->selected) continue;
        g->focused = f;
        if (f) gs->events |= PKG_EV_FOCUS;
    }
}

void pk_glass_wait_skill(PkGlassSys *gs)
{
    pk_glass_wait_select(gs);
    gs->skill_sel = 1;
}

void pk_glass_wait_select(PkGlassSys *gs)
{
    gs->waiting = 1;
    gs->skill_sel = 0;
    set_focus(gs, -1);
    gs->picked = -1;
    /* APROXIMACAO: no PC o foco vem do cursor/ActorSelectionSubsystem; aqui o 1o copo livre ja comeca focado */
    for (int i = 0; i < gs->n; i++)
        if (gs->g[i].alive && !gs->g[i].selected && !gs->g[i].hidden && !gs->g[i].locked) { set_focus(gs, i); break; }
}

void pk_glass_wait_script(PkGlassSys *gs, int in_battle)
{
    if (!in_battle) pk_glass_wait_select(gs);
}

void pk_glass_select(PkGlassSys *gs, int idx, int by)
{
    if (idx < 0 || idx >= gs->n) return;
    PkGlass *g = &gs->g[idx];
    g->selected = 1;
    g->selected_by = by;
    g->focused = 1;
    play(g, PKG_FB_PICK, 0);
    gs->events |= PKG_EV_SELECT;
    GL_LOG("[GLASS] copo %d escolhido por %s", idx, by == 2 ? "Fam" : "jogador");
}

void pk_glass_hide_after_pick(PkGlassSys *gs, int idx, const float off[3])
{
    if (idx < 0 || idx >= gs->n) return;
    PkGlass *g = &gs->g[idx];
    for (int k = 0; k < 3; k++) g->hide_off[k] = off[k];
    if (g->fb == PKG_FB_PICK && !g->fb_done) g->hide_pick = 1;
    else {   /* Pick ja acabou: HideNow direto */
        for (int k = 0; k < 3; k++) g->pos[k] += off[k];
        g->hidden = 1;
        g->focused = 0;
    }
}

float pk_glass_pick_duration(const PkGlassSys *gs)
{
    const PkFlipbook *fb = &gs->fb[PKG_FB_PICK];
    return fb->fps > 0.0f ? (float)fb->nframes / fb->fps : 0.0f;
}

void pk_glass_input(PkGlassSys *gs, int dir, int confirm)
{
    if (!gs->waiting || gs->n <= 0) return;
    /* APROXIMACAO: sem escolha enquanto o LS_GlassShuffle toca (o SelectGlassPlayer pode comecar antes do fim) */
    if (gs->sh_active) return;
    int cur = -1;
    for (int i = 0; i < gs->n; i++)
        if (gs->g[i].focused) cur = i;
    if (dir) {
        /* vizinho na direcao (eixo X do mundo = direita da camera do jogador) */
        int best = -1;
        float bx = 0.0f, cx = cur >= 0 ? gs->g[cur].pos[0] : (dir > 0 ? -1e9f : 1e9f);
        for (int i = 0; i < gs->n; i++) {
            const PkGlass *g = &gs->g[i];
            if (!g->alive || g->selected || g->locked || g->hidden || i == cur) continue;
            float d = (g->pos[0] - cx) * (float)dir;
            if (d > 0.0f && (best < 0 || d < bx)) { best = i; bx = d; }
        }
        if (best >= 0) set_focus(gs, best);
    }
    if (confirm && gs->skill_sel) {
        if (cur < 0 || gs->g[cur].locked) return;
        gs->events |= PKG_EV_SELECT;
        gs->picked = cur;
        gs->waiting = 0;
        set_focus(gs, -1);
        return;
    }
    if (confirm && cur >= 0 && !gs->g[cur].selected) {
        pk_glass_select(gs, cur, 1);
        gs->picked = cur;
        gs->waiting = 0;
    }
}

void pk_glass_update(PkGlassSys *gs, float dt)
{
    board_update(gs, dt);
    gs->ring_rot = fmodf(gs->ring_rot + 1.257f * dt, 6.2831853f);
    shuffle_update(gs, dt);
    for (int k = 0; k < 4; k++) {
        if (!gs->fx[k].id) continue;
        const PkFlipbook *fb = &gs->fx_fb[gs->fx[k].id - 1];
        gs->fx[k].t += dt;
        if (fb->fps <= 0.0f || gs->fx[k].t >= (float)fb->nframes / fb->fps) gs->fx[k].id = 0;
    }
    for (int i = 0; i < gs->n; i++) {
        PkGlass *g = &gs->g[i];
        if (!g->alive) continue;
        const PkFlipbook *fb = &gs->fb[g->fb];
        g->fb_t += dt;
        if (!g->fb_loop && !g->fb_done && fb->fps > 0.0f && g->fb_t >= (float)fb->nframes / fb->fps) {
            g->fb_done = 1;
            if (g->fb == PKG_FB_START) play(g, PKG_FB_LOOP, 1);                     /* Finished Start Animation */
            else if (g->fb == PKG_FB_PICK) {   /* FinishedPickAnimation (4731): bHideWhenPickFinished -> HideNow */
                if (g->hide_pick) {
                    g->hide_pick = 0;
                    for (int k = 0; k < 3; k++) g->pos[k] += g->hide_off[k];
                    g->hidden = 1;
                    g->focused = 0;
                }
                if (gs->fb[PKG_FB_SELECTED].nspr) play(g, PKG_FB_SELECTED, 1);
            }
        }
        if (gs->wob_len > 0.0f) g->wob_t = fmodf(g->wob_t + dt * g->wob_rate, gs->wob_len);
        if (g->ring_dir > 0 && g->ring < gs->ring_len[0]) g->ring = fminf(g->ring + dt, gs->ring_len[0]);
        if (g->ring_dir < 0 && (g->ring -= dt) <= 0.0f) { g->ring = 0.0f; g->ring_dir = 0; }
        if (g->slide_t >= 0.0f) {
            g->slide_t += dt;
            float a = pk_curve_eval(&gs->slide, g->slide_t);
            g->pos[1] = (gs->handler[1] - 20.0f) + 20.0f * a;
            if (g->slide_t >= gs->slide_len) g->slide_t = -1.0f;
        }
    }
}

/* ---- BP_DrinkBoard / BP_Drink ----
 * BP_DrinkBoard (bytecode assets_test/kismet_drinkboard.txt): componentes Board (SM_ChainShelf01, relativo (0,0,150))
 * com Point00 (-15,0.1,0), Point01 (0,0,0), Point02 (15,-0.1,0); SM_GodRays/SM_GodRaysDepth no root. Show: destroi as
 * garrafas, DrinkOptions = GetSortedDrinks(DrinkDeck[0..2]), spawna BP_Drink em cada Point (SE SpecialBottleApper se
 * bIsSpecial), Timeline.PlayFromStart (0,25 s, curva 0->1 linear): Board.RelativeLocation = VEase((0,0,150), 0, a,
 * Linear); SE RackDown. Fim para frente: god rays visiveis. Hide = Reverse. BeginPlay: god rays escondidos.
 * BP_Drink: Plane (SM_DrinkPlane 100x100, x -50..50, y -100..0, UV v = (y+100)/100, roll 90, escala 0,6) com a textura
 * Icon do DrinkData (BaseM_UnLitMasked); Plane1 (0,-1,0), mesma malha e escala: aura M_BOTTLE_Aura (translucida, sem luz) so se bIsSpecial; componente Scale em
 * (0,0,35) + Location*0,5 e pitch*8 do Timeline (1,95 s em loop, SetNewTime(0..2), SetPlayRate(0,3..0,8)); escala
 * 1,3 com foco / 1,0. Numero (UpdateNumber): 0..9 = SM_DrinkPlane (0,1,10) fatia alcool%10 (+11 foco); >= 10 ou < 0 =
 * SM_DrinkPlane0/1 em (-4,1,10)/(4,1,10) (foco -3/3) com dezena (negativo: 22, foco 23) e unidade. Planos Shape_Plane
 * escala (0.075,0.1). Foco (ReceiveActorBegin/EndCursorOver 1607/1591; no controle vem dos proxies de garrafa do WB_Choise, 0x144e53790 e
 * 0x144e53470, ver pk_help.h): IsFocused muda a escala, o numero e a posicao dos algarismos; o comeco toca Timeline_Popup do inicio se nao
 * estiver tocando (0,5 s: z do Plane 0, 5, 0, 5, 0 cm a cada 0,1 s). */
#define DRINK_BP   "/Game/Bacchus/Gameplay/MainGame/Drink/BP_Drink"
#define BOARD_BP   "/Game/Bacchus/Gameplay/Prop/DrinkBoard/BP_DrinkBoard"
#define BOARD_HIDE_Z 150.0f

int pk_glass_board_init(PkGlassSys *gs, const float root[3])
{
    memcpy(gs->board_root, root, sizeof(gs->board_root));
    gs->board_len = 0.25f;
    Pkg p;
    int fe, ve;
    if (pkg_open(gs->ios, BOARD_BP, &p) == 0) {
        float l = timeline_read(gs->s, gs->ios, &p, "Timeline", &fe, &ve);
        if (l > 0.0f) gs->board_len = l;
        pkg_close(&p);
    }
    if (pkg_open(gs->ios, DRINK_BP, &p) != 0) return -1;
    gs->b_wob_len = timeline_read(gs->s, gs->ios, &p, "Timeline", &fe, &ve);
    curve_export(gs->s, gs->ios, &p, fe, -1, &gs->b_pitch);
    curve_export(gs->s, gs->ios, &p, ve, 0, &gs->b_loc);
    gs->b_pop_len = timeline_read(gs->s, gs->ios, &p, "Timeline_Popup", &fe, &ve);
    curve_export(gs->s, gs->ios, &p, ve, 2, &gs->b_pop);
    gs->b_last = -1;
    pkg_close(&p);
    gs->board_ok = 1;
    gs->board_a = 0.0f;
    GL_LOG("[GLASS] DrinkBoard em (%.0f %.0f %.0f): descida %.2f s, balanco das garrafas %.2f s (%d+%d chaves), salto %.2f s (%d)", root[0],
           root[1], root[2], gs->board_len, gs->b_wob_len, gs->b_pitch.n, gs->b_loc.n, gs->b_pop_len, gs->b_pop.n);
    return 0;
}

void pk_glass_board_show(PkGlassSys *gs, const int *drink_ids, int n)
{
    static const float pts[3][3] = { { -15.0f, 0.1f, 0.0f }, { 0.0f, 0.0f, 0.0f }, { 15.0f, -0.1f, 0.0f } };
    memset(gs->b, 0, sizeof(gs->b));
    gs->b_last = -1;
    for (int i = 0; i < n && i < 3; i++) {
        PkBottle *b = &gs->b[i];
        const PkDrinkInfo *d = pk_glass_drink(gs, drink_ids[i]);
        if (!d) { GL_LOG("[GLASS] garrafa %d sem DA_Drink", drink_ids[i]); continue; }
        b->alive = 1;
        b->drink = (int)(d - gs->drinks);
        memcpy(b->rel, pts[i], sizeof(b->rel));
        b->wob_t = frand(0.0f, 2.0f);
        b->wob_rate = frand(0.3f, 0.8f);
    }
    gs->board_a = 0.0f;
    gs->board_dir = 1;
    gs->board_hidden = 0;
    gs->events |= PKG_EV_RACK_DOWN;
}

void pk_glass_board_hide(PkGlassSys *gs)
{
    gs->board_dir = -1;
    gs->board_rays = 0;
}

float pk_glass_board_offset(const PkGlassSys *gs) { return -BOARD_HIDE_Z * gs->board_a; }

int pk_glass_board_count(const PkGlassSys *gs)
{
    int n = 0;
    if (!gs->board_ok || gs->board_hidden || gs->board_dir || gs->board_a < 1.0f) return 0;
    while (n < 3 && gs->b[n].alive) n++;
    return n;
}

int pk_glass_board_focused(const PkGlassSys *gs)
{
    for (int i = 0; i < 3; i++) if (gs->b[i].alive && gs->b[i].focus) return i;
    return -1;
}

void pk_glass_board_focus(PkGlassSys *gs, int i)
{
    for (int k = 0; k < 3; k++) {
        PkBottle *b = &gs->b[k];
        int on = k == i && b->alive;
        if (on == b->focus) continue;
        b->focus = on;
        if (!on) continue;
        gs->b_last = k;
        if (!b->pop_on) { b->pop_on = 1; b->pop_t = 0.0f; }
    }
}

static void board_update(PkGlassSys *gs, float dt)
{
    for (int i = 0; i < 3; i++) {
        PkBottle *b = &gs->b[i];
        if (b->pop_on && (b->pop_t += dt) >= gs->b_pop_len) { b->pop_t = gs->b_pop_len; b->pop_on = 0; }
    }
    if (gs->board_dir && gs->board_len > 0.0f) {
        gs->board_a += (float)gs->board_dir * dt / gs->board_len;
        if (gs->board_a >= 1.0f) { gs->board_a = 1.0f; gs->board_dir = 0; gs->board_rays = 1; }
        if (gs->board_a <= 0.0f) { gs->board_a = 0.0f; gs->board_dir = 0; gs->board_hidden = 1; }
    }
    for (int i = 0; i < 3; i++)
        if (gs->b[i].alive && gs->b_wob_len > 0.0f)
            gs->b[i].wob_t = fmodf(gs->b[i].wob_t + dt * gs->b[i].wob_rate, gs->b_wob_len);
}

/* ---- LS_GlassShuffle (GA_MainGameState_ShuffleDrinksOnBoard) ----
 * LevelSequence: Possessables BP_Glass_L/_C/_R + Root (BindingGroups Left/Center/Right/Root; o GA liga Root =
 * GlassPlacementHandler e os papeis = GetGlassLeft/Center/Right 0x144dc6180/0x144dc6080/0x144dc63e0: x relativo ao
 * handler < -1e-4 (o menor), |x| < 1e-4, > 1e-4 (o maior)). Cada copo: MovieScene3DAttachTrack (preso ao Root) +
 * MovieScene3DTransformTrack (Translation relativa, canais Double cubicos) + MovieSceneDoubleTrack ShuffleBrightness
 * (BP_Glass.SetShuffleBrightness: sprite = lerp(preto, Default Color, b), numeros com parametro Brightness).
 * TickResolution 24000, PlaybackRange 0..28000 (1,17 s). Eventos (diretor LS_GlassShuffle_DirectorBP): 0 PlaySE_ShuffleGlass
 * (vazio), 12800 SequenceEvent = para cada copo ChangeColor(branco) e, sem a tag
 * Bacchus.SkillEffect.Glass.All.Alcohol..., CloseFromPlayer; 16800 e 18300 PlaySE_PutGlass. */
#define SHUFFLE_LS "/Game/Bacchus/Art/LevelSequence/LS_GlassShuffle"

/* MovieSceneDoubleChannel binario -> PkCurve em segundos (tick = TickResolution da sequencia) */
static void chan_to_curve_w(const PkPropVal *v, PkCurve *c, float tick, int w)
{
    memset(c, 0, sizeof(*c));
    if (!v || v->zero || v->size < 10) return;
    const uint8_t *p = v->data, *end = p + v->size;
    int32_t n;
    memcpy(&n, p + 6, 4);
    if (n < 0 || n > PK_CURVE_MAX) { GL_LOG("[GLASS] canal com %d chaves (max %d)", n, PK_CURVE_MAX); return; }
    p += 10;
    for (int i = 0; i < n; i++) { int32_t t; memcpy(&t, p + 4 * i, 4); c->t[i] = (float)t / tick; }
    p += 4 * (size_t)n;
    int32_t es, m;
    memcpy(&es, p, 4);
    memcpy(&m, p + 4, 4);
    p += 8;
    if (m != n || es < 24 + w || p + (size_t)es * (size_t)n + 12 > end) return;
    for (int i = 0; i < n; i++, p += es) {
        c->v[i] = w == 8 ? (float)rdd(p) : rdf(p);
        c->at[i] = rdf(p + w) * tick;    /* tangentes: valor por tick -> por segundo */
        c->lt[i] = rdf(p + w + 4) * tick;
        if (p[w + 16]) GL_LOG("[UNIMPLEMENTED] LS: tangente com peso; usando sem peso");
        c->interp[i] = p[w + 20];
    }
    double def = w == 8 ? rdd(p) : (double)rdf(p);
    int32_t has;
    memcpy(&has, p + w, 4);
    if (n == 0 && has) { c->n = 1; c->v[0] = (float)def; c->interp[0] = 1; return; }
    c->n = n;
}

static void chan_to_curve(const PkPropVal *v, PkCurve *c, float tick) { chan_to_curve_w(v, c, tick, 8); }

static int fstr_eq_suffix(const uint8_t *d, const char *suf)
{
    int32_t l;
    memcpy(&l, d, 4);
    size_t sl = strlen(suf);
    if (l <= 0 || (size_t)l - 1 < sl) return 0;
    return !memcmp(d + 4 + (size_t)l - 1 - sl, suf, sl);
}

/* Sections[0] de um export de trilha */
static int track_section(PkSchema *s, PkIoStore *ios, Pkg *p, uint32_t e, const char *cls)
{
    PkPropVal v[16];
    int cnt = read_export(s, ios, p, e, cls, v, 16);
    const PkPropVal *x = pk_uprops_find(v, cnt, "Sections");
    const uint8_t *el[1];
    if (!x || pk_prop_array(s, x, el, 1) < 1) return -1;
    int32_t o;
    memcpy(&o, el[0], 4);
    return o > 0 ? o - 1 : -1;
}

static void shuffle_load(PkGlassSys *gs)
{
    Pkg p;
    if (pkg_open(gs->ios, SHUFFLE_LS, &p) != 0) return;
    int me = find_export(gs->s, &p, "MovieScene");
    static PkPropVal v[32];
    int cnt = me >= 0 ? read_export(gs->s, gs->ios, &p, (uint32_t)me, "MovieScene", v, 32) : -1;
    float tick = 24000.0f;
    const PkPropVal *x = pk_uprops_find(v, cnt, "TickResolution");
    if (x && !x->zero && x->size >= 8) { int32_t a, b; memcpy(&a, x->data, 4); memcpy(&b, x->data + 4, 4); if (a > 0) tick = (float)a / (float)(b > 0 ? b : 1); }
    x = pk_uprops_find(v, cnt, "PlaybackRange");
    gs->sh_len = 28000.0f / tick;
    if (x && !x->zero && x->size >= 10) { int32_t up; memcpy(&up, x->data + 6, 4); gs->sh_len = (float)up / tick; }
    const PkPropVal *pos = pk_uprops_find(v, cnt, "Possessables"), *bin = pk_uprops_find(v, cnt, "ObjectBindings");
    const uint8_t *pe[8], *be[8];
    int np = pos ? pk_prop_array(gs->s, pos, pe, 8) : 0, nb = bin ? pk_prop_array(gs->s, bin, be, 8) : 0;
    int roles = 0;
    for (int i = 0; i < nb && i < 8; i++) {
        PkPropVal bv[8];
        int bc = 0;
        const char *err = NULL;
        if (!pk_uprops_read(gs->s, bin->p->kids[0].stype, be[i], bin->data + bin->size, bv, 8, &bc, &err)) continue;
        const PkPropVal *g = pk_uprops_find(bv, bc, "ObjectGuid"), *tr = pk_uprops_find(bv, bc, "Tracks");
        if (!g || g->zero || !tr) continue;
        int role = 3;   /* Root */
        for (int k = 0; k < np && k < 8; k++) {
            PkPropVal pv[8];
            int pc = 0;
            if (!pk_uprops_read(gs->s, pos->p->kids[0].stype, pe[k], pos->data + pos->size, pv, 8, &pc, &err)) continue;
            const PkPropVal *pg = pk_uprops_find(pv, pc, "Guid"), *pn = pk_uprops_find(pv, pc, "Name");
            if (!pg || pg->zero || !pn || pn->zero || memcmp(pg->data, g->data, 16)) continue;
            role = fstr_eq_suffix(pn->data, "_L") ? 0 : fstr_eq_suffix(pn->data, "_C") ? 1 : fstr_eq_suffix(pn->data, "_R") ? 2 : 3;
        }
        const uint8_t *te[8];
        int nt = pk_prop_array(gs->s, tr, te, 8);
        for (int k = 0; k < nt && k < 8; k++) {
            int32_t o;
            memcpy(&o, te[k], 4);
            if (o <= 0 || (uint32_t)o > p.z.export_count) continue;
            const char *c = pk_schema_script_name(gs->s, p.z.exports[o - 1].class_index);
            if (!c) continue;
            PkPropVal sv[24];
            if (!strcmp(c, "MovieScene3DTransformTrack")) {
                int se = track_section(gs->s, gs->ios, &p, (uint32_t)(o - 1), c);
                int sc = se >= 0 ? read_export(gs->s, gs->ios, &p, (uint32_t)se, "MovieScene3DTransformSection", sv, 24) : -1;
                for (int a = 0; a < sc; a++) {
                    if (strcmp(sv[a].p->name, "Translation") || sv[a].elem > 2) continue;
                    if (role < 3) chan_to_curve(&sv[a], &gs->sh_tr[role][sv[a].elem], tick);
                    else { PkCurve rc; chan_to_curve(&sv[a], &rc, tick); gs->sh_root[sv[a].elem] = rc.n ? rc.v[0] : 0.0f; }
                }
                if (role < 3) roles |= 1 << role;
            } else if (!strcmp(c, "MovieSceneDoubleTrack") && role < 3 && !gs->sh_curve_b.n) {
                int se = track_section(gs->s, gs->ios, &p, (uint32_t)(o - 1), c);
                int sc = se >= 0 ? read_export(gs->s, gs->ios, &p, (uint32_t)se, "MovieSceneDoubleSection", sv, 24) : -1;
                chan_to_curve(pk_uprops_find(sv, sc, "DoubleCurve"), &gs->sh_curve_b, tick);
            }
        }
    }
    pkg_close(&p);
    gs->sh_ok = roles == 7;
    GL_LOG("[GLASS] LS_GlassShuffle: %.2f s, papeis %d, brilho %d chaves, root (%.0f %.0f %.0f)", gs->sh_len, roles,
           gs->sh_curve_b.n, gs->sh_root[0], gs->sh_root[1], gs->sh_root[2]);
}

void pk_glass_close_all(PkGlassSys *gs)
{
    for (int i = 0; i < gs->n; i++) {   /* CloseFromPlayer: bIsOpenedToPlayer = 0 + Deactive Effect */
        if (gs->g[i].opened && gs->g[i].ring_dir > 0) { gs->g[i].ring = gs->ring_len[1]; gs->g[i].ring_dir = -1; }
        gs->g[i].opened = 0;
    }
}

int pk_glass_shuffle_play(PkGlassSys *gs)
{
    gs->sh_done = 0;
    gs->sh_ev = 0;
    gs->sh_t = 0.0f;
    gs->sh_bright = 1.0f;
    if (!gs->sh_ok) { GL_LOG("[UNIMPLEMENTED] LS_GlassShuffle nao carregado: embaralha sem animacao"); gs->sh_done = 1; return -1; }
    float best[3] = { 0.0f, 0.0f, 0.0f };
    for (int r = 0; r < 3; r++) gs->sh_glass[r] = -1;
    for (int i = 0; i < gs->n; i++) {
        if (!gs->g[i].alive) continue;
        float dx = gs->g[i].pos[0] - gs->handler[0];
        if (dx < -1e-4f && (gs->sh_glass[0] < 0 || dx < best[0])) { gs->sh_glass[0] = i; best[0] = dx; }
        if (fabsf(dx) < 1e-4f && gs->sh_glass[1] < 0) gs->sh_glass[1] = i;
        if (dx > 1e-4f && (gs->sh_glass[2] < 0 || dx > best[2])) { gs->sh_glass[2] = i; best[2] = dx; }
    }
    for (int r = 0; r < 3; r++)
        if (gs->sh_glass[r] >= 0) memcpy(gs->sh_home[r], gs->g[gs->sh_glass[r]].pos, sizeof(gs->sh_home[r]));
    gs->sh_active = 1;
    return 0;
}

static void shuffle_update(PkGlassSys *gs, float dt)
{
    if (!gs->sh_active) return;
    gs->sh_t += dt;
    float t = gs->sh_t;
    static const float ev_t[3] = { 12800.0f / 24000.0f, 16800.0f / 24000.0f, 18300.0f / 24000.0f };
    for (int k = 0; k < 3; k++) {
        if ((gs->sh_ev & (1 << k)) || t < ev_t[k]) continue;
        gs->sh_ev |= 1 << k;
        if (k == 0) {
            for (int i = 0; i < gs->n; i++) gs->g[i].color[0] = gs->g[i].color[1] = gs->g[i].color[2] = gs->g[i].color[3] = 1.0f;
            pk_glass_close_all(gs);
        } else {
            gs->events |= PKG_EV_PUT;
        }
    }
    gs->sh_bright = gs->sh_curve_b.n ? pk_curve_eval(&gs->sh_curve_b, t) : 1.0f;
    for (int r = 0; r < 3; r++) {
        int i = gs->sh_glass[r];
        if (i < 0) continue;
        for (int c = 0; c < 3; c++) gs->g[i].pos[c] = gs->handler[c] + pk_curve_eval(&gs->sh_tr[r][c], t);
    }
    if (t >= gs->sh_len) {
        /* fim: os copos voltam aos lugares (a diferenca e so o y de -1/-0,5 cm das chaves) */
        for (int r = 0; r < 3; r++)
            if (gs->sh_glass[r] >= 0) memcpy(gs->g[gs->sh_glass[r]].pos, gs->sh_home[r], sizeof(gs->sh_home[r]));
        gs->sh_bright = 1.0f;
        gs->sh_active = 0;
        gs->sh_done = 1;
    }
}

void pk_glass_permute(PkGlassSys *gs, const int *perm)
{
    PkGlass old[PKG_MAX];
    memcpy(old, gs->g, sizeof(old));
    for (int i = 0; i < gs->n; i++) {
        const PkGlass *o = &old[perm[i]];
        PkGlass *g = &gs->g[i];
        g->drink_id = o->drink_id;
        g->alcohol = o->alcohol;
        g->mult = o->mult;
        g->placed_by = o->placed_by;
        g->known_p = o->known_p;
        g->known_b = o->known_b;
    }
}

/* plano Shape_Plane (100x100 centrado, roll 90) com escala (sx, sz) em 'c' (x, z) dentro do Scale (sc, pitch) */
static void num_quad(PkGlassQuad *q, int slice, const float base[3], float cx, float cy, float cz, float sx, float sz,
                     float sc, float wl, float cp, float spn)
{
    memset(q, 0, sizeof(*q));
    q->slice = slice;
    q->translucent = 1;
    q->color[0] = q->color[1] = q->color[2] = q->color[3] = 1.0f;
    static const int corner[6][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 0 }, { 1, 1 }, { 0, 1 } };
    for (int k = 0; k < 6; k++) {
        float u = (float)corner[k][0], v = (float)corner[k][1];
        float lx = (u * 100.0f - 50.0f) * sx, ly = (v * 100.0f - 50.0f) * sz;
        float px = (cx + lx) * sc, pz = (cz - ly) * sc;
        float rx = px * cp - pz * spn, rz = px * spn + pz * cp;
        q->xyz[k][0] = base[0] + wl + rx;
        q->xyz[k][1] = base[1] + wl + cy * sc;
        q->xyz[k][2] = base[2] + wl + rz;
        q->uv[k][0] = u;
        q->uv[k][1] = v;
    }
}

static int bottles_draw(const PkGlassSys *gs, PkGlassQuad *out, int max)
{
    int n = 0;
    if (!gs->board_ok || gs->board_hidden) return 0;
    float bz = BOARD_HIDE_Z * (1.0f - gs->board_a);
    for (int i = 0; i < 3 && n + 4 <= max; i++) {
        const PkBottle *b = &gs->b[i];
        if (!b->alive) continue;
        const PkDrinkInfo *d = &gs->drinks[b->drink];
        float o[3] = { gs->board_root[0] + b->rel[0], gs->board_root[1] + b->rel[1], gs->board_root[2] + bz + b->rel[2] };
        if (d->icon[0]) {
            PkGlassQuad *q = &out[n++];
            memset(q, 0, sizeof(*q));
            q->tex = d->icon;
            q->slice = -1;
            q->color[0] = q->color[1] = q->color[2] = q->color[3] = 1.0f;
            static const int corner[6][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 0 }, { 1, 1 }, { 0, 1 } };
            for (int k = 0; k < 6; k++) {
                float u = (float)corner[k][0], v = (float)corner[k][1];
                q->xyz[k][0] = o[0] + (u * 100.0f - 50.0f) * 0.6f;
                q->xyz[k][1] = o[1];
                q->xyz[k][2] = o[2] + (1.0f - v) * 100.0f * 0.6f;   /* Plane; a aura (Plane1) nao salta */
                q->uv[k][0] = u;
                q->uv[k][1] = v;
            }
            if (d->special) {
                PkGlassQuad *a = &out[n++];
                *a = *q;
                a->tex = PK_BOTTLE_AURA_TEX;
                a->translucent = 1;
                for (int k = 0; k < 6; k++) a->xyz[k][1] -= 1.0f;
            }
            if (b->pop_on) for (int k = 0; k < 6; k++) q->xyz[k][2] += pk_curve_eval(&gs->b_pop, b->pop_t);
        }
        float wl = pk_curve_eval(&gs->b_loc, b->wob_t) * 0.5f;
        float pr = pk_curve_eval(&gs->b_pitch, b->wob_t) * 8.0f * 3.14159265f / 180.0f;
        float cp = cosf(pr), spn = sinf(pr);
        float sb[3] = { o[0], o[1], o[2] + 35.0f };
        int a = d->alcohol, foc = b->focus;
        if (a >= 10 || a < 0) {
            int s0 = a < 0 ? (foc ? 23 : 22) : (a / 10 + (foc ? 11 : 0)), s1 = (a < 0 ? -a : a) % 10 + (foc ? 11 : 0);
            num_quad(&out[n++], s0, sb, foc ? -3.0f : -4.0f, 1.0f, 10.0f, 0.075f, 0.1f, foc ? 1.3f : 1.0f, wl, cp, spn);
            num_quad(&out[n++], s1, sb, foc ? 3.0f : 4.0f, 1.0f, 10.0f, 0.075f, 0.1f, foc ? 1.3f : 1.0f, wl, cp, spn);
        } else {
            num_quad(&out[n++], a % 10 + (foc ? 11 : 0), sb, 0.0f, 1.0f, 10.0f, 0.075f, 0.1f, foc ? 1.3f : 1.0f, wl, cp, spn);
        }
    }
    return n;
}

static float srgb(float c) { return c > 0.0f ? powf(c, 1.0f / 2.2f) : 0.0f; }

/* NS_Glass: circulo deitado sob o copo */
static int ring_quad(const PkGlassSys *gs, const PkGlass *g, PkGlassQuad *q)
{
    if (!g->ring_dir) return 0;
    float s = 10.5f * pk_curve_eval(&gs->ring_c[g->ring_dir < 0], g->ring), c = cosf(gs->ring_rot), n = sinf(gs->ring_rot);
    if (s <= 0.0f) return 0;
    static const float cn[6][2] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, -1 }, { 1, 1 }, { -1, 1 } };
    memset(q, 0, sizeof(*q));
    q->slice = PK_GLASS_RING_SLICE;
    q->translucent = 1;
    q->color[0] = q->color[1] = q->color[2] = 1.0f;
    q->color[3] = 0.7144f;
    for (int k = 0; k < 6; k++) {
        q->xyz[k][0] = g->pos[0] + s * (cn[k][0] * c - cn[k][1] * n);
        q->xyz[k][1] = g->pos[1] + s * (cn[k][0] * n + cn[k][1] * c);
        q->xyz[k][2] = g->pos[2] - 20.0f;
        q->uv[k][0] = cn[k][0] * 0.5f + 0.5f;
        q->uv[k][1] = cn[k][1] * 0.5f + 0.5f;
    }
    return 1;
}

int pk_glass_draw_list(const PkGlassSys *gs, PkGlassQuad *out, int max)
{
    int n = bottles_draw(gs, out, max);
    for (int i = 0; i < gs->n && n + 3 <= max; i++) {
        const PkGlass *g = &gs->g[i];
        if (!g->alive || g->hidden) continue;
        n += ring_quad(gs, g, &out[n]);
        const PkSprite *sp = flipbook_sprite(&gs->fb[g->fb], g->fb_t, g->fb_loop);
        if (sp) {
            PkGlassQuad *q = &out[n++];
            memset(q, 0, sizeof(*q));
            q->tex = sp->tex;
            q->slice = -1;
            for (int k = 0; k < 6; k++) {
                q->xyz[k][0] = g->pos[0] + 0.025f * sp->v[k][0];
                q->xyz[k][1] = g->pos[1];
                q->xyz[k][2] = g->pos[2] - 10.0f + 0.025f * sp->v[k][1];
                q->uv[k][0] = sp->v[k][2];
                q->uv[k][1] = sp->v[k][3];
            }
            /* foco: Default Color * 2; SetShuffleBrightness: lerp(preto, Default Color, b) */
            float m = (g->focused ? 2.0f : 1.0f) * (gs->sh_active ? gs->sh_bright : 1.0f);
            for (int k = 0; k < 3; k++) q->color[k] = srgb(g->color[k] * m);
            q->color[3] = 1.0f;
        }
        /* numero (Update Text V2): um digito no Plane1 em (0,0,9); ApplyWideNumber abaixo */
        int val = pk_glass_value(g);
        /* WB_GlassLabel (LabelWidget em (0,0,12), 0,105 cm/px; DigitBox 126x168 deslocado 28,6 px): mesmo lugar e tamanho
         * do plano do numero */
        float sc = g->focused ? 0.8f : 0.6f;
        float wl = pk_curve_eval(&gs->loc, g->wob_t) * 0.5f;
        float pr = pk_curve_eval(&gs->pitch, g->wob_t) * 8.0f * 3.14159265f / 180.0f;
        float cp = cosf(pr), spn = sinf(pr), br = srgb(gs->sh_active ? gs->sh_bright : 1.0f);   /* parametro Brightness */
        int fo = g->focused ? 11 : 0, sl[3], ns = 0;
        float cx[3] = { 0.0f, 0.0f, 0.0f };
        if (g->label || !g->opened) {
            sl[ns++] = (g->label ? g->label - 1 : 10) + fo;
        } else if (val >= 0 && val < 10) {
            sl[ns++] = val + fo;
        } else if (val <= -10) {
            /* ApplyWideNumber 0x144dc4120 (so <= -10 ou >= 100): 3 planos em -k, 0, +k; WideNumberSpacing 12, com foco 9 */
            float k = g->focused ? 9.0f : 12.0f;
            sl[ns++] = g->focused ? 23 : 22;
            sl[ns++] = -val / 10 + fo;
            sl[ns++] = -val % 10 + fo;
            cx[0] = -k;
            cx[2] = k;
        } else {
            /* 2 planos: -7/+7 (foco -5/+5); negativo: 22/23 e a unidade */
            float k = g->focused ? 5.0f : 7.0f;
            sl[ns++] = val < 0 ? (g->focused ? 23 : 22) : val / 10 + fo;
            sl[ns++] = (val < 0 ? -val : val) % 10 + fo;
            cx[0] = -k;
            cx[1] = k;
        }
        for (int d = 0; d < ns && n < max; d++) {
            PkGlassQuad *q = &out[n++];
            num_quad(q, sl[d], g->pos, cx[d], 0.0f, 9.0f, 0.13125f, 0.175f, sc, wl, cp, spn);
            q->color[0] = q->color[1] = q->color[2] = br;
        }
    }
    /* PF_TRICKEFFECT_*: PaperFlipbook_OpenToPlayer do BP_Glass (0,0,16) x 0,06, MI_SpriteMaterialMask */
    for (int i = 0; i < 4 && n < max; i++) {
        if (!gs->fx[i].id) continue;
        int ham = gs->fx[i].id - 1 == PKG_FX_HAMMER;
        const PkSprite *sp = flipbook_sprite(&gs->fx_fb[gs->fx[i].id - 1], gs->fx[i].t, 0);
        if (!sp) continue;
        PkGlassQuad *q = &out[n++];
        memset(q, 0, sizeof(*q));
        q->tex = sp->tex;
        q->slice = -1;
        q->color[0] = q->color[1] = q->color[2] = q->color[3] = 1.0f;
        float sc = 0.06f;
        for (int k = 0; k < 6; k++) {
            q->xyz[k][0] = gs->fx[i].pos[0] + sc * sp->v[k][0];
            q->xyz[k][1] = gs->fx[i].pos[1];
            q->xyz[k][2] = gs->fx[i].pos[2] + (ham ? 20.0f : 16.0f) + sc * sp->v[k][1];
            q->uv[k][0] = sp->v[k][2];
            q->uv[k][1] = sp->v[k][3];
        }
    }
    return n;
}

/* toque: foca e escolhe o copo i (clique no BP_Glass) */
void pk_glass_tap(PkGlassSys *gs, int i)
{
    if (!gs->waiting || gs->sh_active || i < 0 || i >= gs->n) return;
    const PkGlass *g = &gs->g[i];
    if (!g->alive || g->selected || g->locked || g->hidden) return;
    set_focus(gs, i);
    pk_glass_input(gs, 0, 1);
}

int pk_ls_camera_load(PkSchema *s, PkIoStore *ios, const char *path, PkCurve loc[3], PkCurve rot[3], PkCurve *fade)
{
    Pkg p;
    if (pkg_open(ios, path, &p) != 0) return -1;
    PkPropVal v[24];
    float tick = 24000.0f;   /* TickResolution do LS_PukePlayer */
    memset(loc, 0, 3 * sizeof(*loc));
    memset(rot, 0, 3 * sizeof(*rot));
    memset(fade, 0, sizeof(*fade));
    int e = find_export(s, &p, "MovieScene3DTransformSection");
    int n = e >= 0 ? read_export(s, ios, &p, (uint32_t)e, "MovieScene3DTransformSection", v, 24) : -1;
    for (int i = 0; i < n; i++) {
        if (v[i].elem > 2) continue;
        if (!strcmp(v[i].p->name, "Translation")) chan_to_curve(&v[i], &loc[v[i].elem], tick);
        else if (!strcmp(v[i].p->name, "Rotation")) chan_to_curve(&v[i], &rot[v[i].elem], tick);
    }
    e = find_export(s, &p, "MovieSceneFadeSection");
    int m = e >= 0 ? read_export(s, ios, &p, (uint32_t)e, "MovieSceneFadeSection", v, 24) : -1;
    if (m > 0) chan_to_curve_w(pk_uprops_find(v, m, "FloatCurve"), fade, tick, 4);
    pkg_close(&p);
    return n > 0 && loc[0].n && rot[1].n && fade->n ? 0 : -1;
}
