/* Imagens e textos avulsos dos scripts: ver pk_overlay.h */
#include "pk_overlay.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pk_chobi.h"   /* pk_chobi_tex_size */
#include "pk_smesh.h"   /* pk_game_path_to_ios */

#ifdef __vita__
#include "pk_log.h"
#define OV_LOG pk_logf
#else
#define OV_LOG(...) (fprintf(stderr, __VA_ARGS__), fputc('\n', stderr))
#endif

#define FONT_HEAD "/Game/Bacchus/Gameplay/Font/Composite/Font_Heading"
#define FONT_MAIN "/Game/Bacchus/Gameplay/Font/Composite/Font_Main"
#define KILL_BAND "/Game/Bacchus/Art/UI/Daialogue/Bacchus_GUI_01_DaialogueBASE-02_psd/Bacchus_GUI_01_DaialogueBASE-02_Fam_Obi"
#define ROLL_GAP  60.0f
#define ROLL_DELAY 1.0f

PkOverlay *pk_overlay_new(PkSchema *s, PkIoStore *ios, const PkText *txt, const PkWHost *host)
{
    PkOverlay *o = (PkOverlay *)calloc(1, sizeof(*o));
    if (!o) return NULL;
    o->ws.draws = o->d;
    o->s = s;
    o->ios = ios;
    o->txt = txt;
    o->host = *host;
    return o;
}

void pk_overlay_free(PkOverlay *o)
{
    if (!o) return;
    free(o->nz);
    pk_flipbook_free(&o->fb);
    free(o->rows);
    free(o);
}

static PkOvItem *begin(PkOverlay *o, int slot, float fade)
{
    PkOvItem *it = &o->it[slot];
    memset(it, 0, sizeof(*it));
    it->on = 1;
    it->fade_in = fade;
    it->opacity = 1.0f;
    it->scale = 1.0f;
    it->cx = it->cy = 50.0f;
    memset(it->rgb, 255, 4);
    return it;
}

int pk_overlay_image(PkOverlay *o, int slot, const char *path, float cx, float cy, float h, float angle, float fade, float pulse)
{
    float w = 0.0f, hh = 0.0f;
    if (slot == PK_OV_GLOW) {
        while (slot < PK_OV_DEATH && o->it[slot].on) slot++;
        if (slot == PK_OV_DEATH) { OV_LOG("[OVERLAY] ShowGlowImage: 8 imagens abertas"); return -1; }
    }
    if (!path[0] || pk_chobi_tex_size(o->ios, path, &w, &hh) != 0 || hh <= 0.0f) {
        OV_LOG("[OVERLAY] imagem nao encontrada: %s", path);
        return -1;
    }
    PkOvItem *it = begin(o, slot, fade);
    snprintf(it->path, sizeof(it->path), "%s", path);
    it->asp = w / hh;
    it->cx = cx;
    it->cy = cy;
    it->h = h;
    it->angle = angle;
    it->pulse = pulse;
    return 0;
}

int pk_overlay_death(PkOverlay *o, const char *text, const uint8_t rgba[4], float size, float fade, float scale, float scale_s,
                     int band, const uint8_t band_rgba[4], float band_h)
{
    PkOvItem *it = begin(o, PK_OV_DEATH, fade);
    snprintf(it->text, sizeof(it->text), "%s", text);
    memcpy(it->rgb, rgba, 4);
    it->h = size;
    it->scale = scale;
    it->scale_s = scale_s;
    it->band = (uint8_t)band;
    memcpy(it->band_rgb, band_rgba, 4);
    it->band_h = band_h;
    return 0;
}

int pk_overlay_flipbook(PkOverlay *o, const char *path, int loop, float opacity, float fin, float fout, float h)
{
    pk_flipbook_free(&o->fb);
    o->it[PK_OV_FLIP].on = 0;
    if (pk_flipbook_load(o->s, o->ios, path, &o->fb) != 0 || !o->fb.nframes) { OV_LOG("[OVERLAY] Flipbook nao carregou: %s", path); return -1; }
    PkOvItem *it = begin(o, PK_OV_FLIP, fin);
    it->fade_out = fout;
    it->opacity = opacity;
    it->h = h;
    o->loop = loop;
    o->autoclose = 0;
    return 0;
}

#define NZ_W 320
#define NZ_H 180

void pk_overlay_noise(PkOverlay *o, float opacity, float fps, float fade)
{
    if (opacity > 0.0f && !o->nz) {
        o->nz = (uint8_t *)malloc(NZ_W * NZ_H);
        if (!o->nz) { OV_LOG("[OVERLAY] ShowNoise: sem memoria"); return; }
    }
    o->nz_from = o->nz_a;
    o->nz_to = opacity > 1.0f ? 1.0f : opacity;
    o->nz_t = 0.0f;
    o->nz_dur = fade;
    if (opacity > 0.0f) { o->nz_fps = fps < 1.0f ? 1.0f : fps; o->nz_acc = 1.0f; }
}

/* 0x144e57840: linha r0 = rand 0..50; ponto = (rand 0..155 + r0 + 65) x vinheta (minimo 0,08) */
static void noise_fill(uint8_t *px)
{
    static uint32_t s_r = 1;
    for (int y = 0; y < NZ_H; y++) {
        float dy = (float)y - 89.5f, vy = 1.0f - dy * dy * 9.2592592e-5f;
        s_r = s_r * 214013u + 2531011u;
        float r0 = (float)(s_r >> 16 & 0x7fff) * 0.0015259255f + 65.0f;
        for (int x = 0; x < NZ_W; x++) {
            float dx = (float)x - 159.5f, v = vy - dx * dx * 2.9296876e-5f;
            s_r = s_r * 214013u + 2531011u;
            v = ((float)(s_r >> 16 & 0x7fff) * 0.004730369f + r0) * (v < 0.08f ? 0.08f : v);
            *px++ = (uint8_t)(v > 255.0f ? 255.0f : v);
        }
    }
}

static PkWDraw *add(PkOverlay *o);

static void noise_draw(PkOverlay *o, float dt)
{
    if (!o->nz) return;
    o->nz_t += dt;
    o->nz_a = o->nz_t >= o->nz_dur ? o->nz_to : o->nz_from + (o->nz_to - o->nz_from) * o->nz_t / o->nz_dur;
    if (o->nz_a <= 0.0f) {
        if (o->nz_to <= 0.0f) { free(o->nz); o->nz = NULL; }
        return;
    }
    o->nz_acc += dt * o->nz_fps;
    if (o->nz_acc >= 1.0f) { o->nz_acc = fmodf(o->nz_acc, 1.0f); noise_fill(o->nz); o->nz_gen++; }
    PkWDraw *d = add(o);
    if (!d) return;
    d->px = o->nz;
    d->px_w = NZ_W;
    d->px_h = NZ_H;
    d->px_gen = o->nz_gen;
    d->draw_as = 3;
    d->w = PK_W_LAYOUT_W;
    d->y = -4.0f;
    d->h = PK_W_LAYOUT_H + 8.0f;
    d->rgba[3] = (uint8_t)(o->nz_a * 255.0f + 0.5f);
}

int pk_overlay_overkill(PkOverlay *o, const char *text)
{
    PkOvItem *it = begin(o, PK_OV_KILL, 0.15f);
    snprintf(it->text, sizeof(it->text), "%s", text);
    it->fade_out = 0.2f;
    return 0;
}

/* ---------------------------------------------------------------- creditos */

static int32_t rdi(const uint8_t *p) { int32_t v; memcpy(&v, p, 4); return v; }

/* FString ANSI ou UTF-16 -> UTF-8 */
static void fstr(const PkPropVal *v, char *out, size_t cap)
{
    out[0] = 0;
    if (!v || v->zero || v->size < 5) return;
    int32_t n = rdi(v->data);
    const uint8_t *p = v->data + 4;
    size_t o = 0;
    if (n >= 0) { snprintf(out, cap, "%.*s", (int)n, (const char *)p); return; }
    for (int32_t i = 0; i < -n && 4u + 2u * (uint32_t)(i + 1) <= v->size; i++) {
        unsigned c = p[2 * i] | (unsigned)p[2 * i + 1] << 8;
        if (!c) break;
        if (c < 0x80) { if (o + 1 >= cap) break; out[o++] = (char)c; }
        else if (c < 0x800) { if (o + 2 >= cap) break; out[o++] = (char)(0xc0 | c >> 6); out[o++] = (char)(0x80 | (c & 63)); }
        else { if (o + 3 >= cap) break; out[o++] = (char)(0xe0 | c >> 12); out[o++] = (char)(0x80 | (c >> 6 & 63)); out[o++] = (char)(0x80 | (c & 63)); }
    }
    out[o] = 0;
}

/* estilos: 0 Name 32, 1 Role 26, 2 Heading 44, 3.. CenterOverrides dos dois DA (iguais): texto -> tamanho/cor */
static const struct { const char *text; float size; } k_center[] = {
    { "DEMON'S SHOT", 40 }, { "PRODUCER & DIRECTOR", 26 }, { "WHO YOU(Fuyuki Hayashi)", 48 }, { "CHEERS, DARLING!", 64 } };
#define ROLL_LOGO_TEXT "\xe3\x82\xa2\xe3\x83\xa9\xe3\x82\xa4\xe3\x82\xa2\xe3\x83\xb3\xe3\x82\xb9\xe3\x83\xbb\xe3\x82\xa2\xe3\x83\xbc\xe3\x83\x84\xe3\x81\xae\xe3\x83\xad\xe3\x82\xb4"
#define ROLL_LOGO "/Game/Bacchus/Art/UI/Boot/AA_logo"
#define STYLE_LOGO 100

static float style_size(int st)
{
    if (st >= 3 && st < STYLE_LOGO) return k_center[st - 3].size;
    return st == 2 ? 44.0f : st == 1 ? 26.0f : 32.0f;
}

int pk_overlay_roll(PkOverlay *o, const char *path, float fade)
{
    char ip[256], dt_path[200];
    PkZenPackage z;
    size_t n = 0;
    uint8_t *b = NULL;
    /* RowsTable: DA_StaffRoll_END020 e DA_StaffRoll_Ending usam a tabela DT_StaffRoll_Ending; DA_StaffRoll (titulo), a DT_StaffRoll
     * e o MaxConsecutiveBlankRows do ctor (4, 0x144d312eb) */
    int title = strlen(path) > 13 && !strcmp(path + strlen(path) - 13, "/DA_StaffRoll"), max_blank = title ? 4 : 30;
    snprintf(dt_path, sizeof(dt_path), "/Game/Bacchus/EventScript/StaffRoll/DT_StaffRoll%s", title ? "" : "_Ending");
    pk_game_path_to_ios(dt_path, ip, sizeof(ip));
    int e = pk_ios_find(o->ios, ip);
    if (e >= 0 && pk_ios_read_all(o->ios, (uint32_t)e, &b, &n) != 0) b = NULL;
    free(o->rows);
    o->rows = NULL;
    o->nrows = 0;
    if (!b) { OV_LOG("[OVERLAY] creditos: %s nao encontrado", dt_path); return -1; }
    if (pk_zen_parse(&z, b, n) == 0) {
        const PkZenExport *x = &z.exports[0];
        const uint8_t *q = b + z.header_size + x->serial_offset, *end = q + x->serial_size;
        int dt = pk_schema_find(o->s, "DataTable", 0), rt = pk_schema_find(o->s, "BCS_StaffRollRow", 1), cnt = 0;
        const char *err = NULL;
        q = dt >= 0 && rt >= 0 ? pk_uprops_read(o->s, dt, q, end, NULL, 0, &cnt, &err) : NULL;
        int32_t rows = q && q + 8 <= end ? rdi(q + 4) : 0;
        if (rows > 0 && rows < 2000) o->rows = (PkRollRow *)calloc((size_t)rows, sizeof(PkRollRow));
        if (q) q += 8;
        float y = 0.0f;
        int blanks = 0;
        for (int i = 0; o->rows && i < rows && q && q + 8 <= end; i++) {
            PkPropVal v[4];
            q = pk_uprops_read(o->s, rt, q + 8, end, v, 4, &cnt, &err);
            if (!q) break;
            PkRollRow *r = &o->rows[o->nrows];
            fstr(pk_uprops_find(v, cnt, "Left"), r->col[0], sizeof(r->col[0]));
            fstr(pk_uprops_find(v, cnt, "Center"), r->col[1], sizeof(r->col[1]));
            fstr(pk_uprops_find(v, cnt, "Right"), r->col[2], sizeof(r->col[2]));
            if (!r->col[0][0] && !r->col[1][0] && !r->col[2][0]) {
                if (blanks++ < max_blank) y += 32.0f;   /* BlankRowHeight, MaxConsecutiveBlankRows */
                continue;
            }
            blanks = 0;
            r->style = r->col[1][0] ? 2 : 0;
            for (unsigned k = 0; k < sizeof(k_center) / sizeof(k_center[0]); k++)
                if (!strcmp(r->col[1], k_center[k].text)) r->style = (uint8_t)(3 + k);
            float lh = style_size(r->style) * 96.0f / 72.0f * 1.2f, w, bl;
            if (!strcmp(r->col[1], ROLL_LOGO_TEXT)) { r->style = STYLE_LOGO; lh = 160.0f; }
            else if (o->host.measure) o->host.measure(o->host.user, FONT_MAIN, style_size(r->style), "A", &w, &lh, &bl);
            r->y = y;
            y += lh + 10.0f;   /* LineSpacing */
            o->roll_end = r->y + lh * 0.5f;
            o->roll_h = r->y + lh;
            o->nrows++;
        }
        pk_zen_free(&z);
    }
    free(b);
    if (!o->nrows) { OV_LOG("[OVERLAY] creditos vazios"); return -1; }
    PkOvItem *it = begin(o, PK_OV_ROLL, fade);
    it->fade_out = fade;
    o->roll_dur = strstr(path, "END020") ? 115.9f : 135.74f;       /* TargetDurationSeconds */
    o->roll_len = PK_W_LAYOUT_H * 0.5f + o->roll_end;              /* 0x144e84b10: ultima linha no centro */
    OV_LOG("[OVERLAY] creditos: %d linhas, %.0f px em %.1f s", o->nrows, (double)o->roll_len, (double)o->roll_dur);
    return 0;
}

/* ---------------------------------------------------------------- vida */

void pk_overlay_hide(PkOverlay *o, int slot, float fade)
{
    PkOvItem *it = &o->it[slot];
    if (!it->on || it->closing) return;
    it->closing = 1;
    if (fade >= 0.0f) it->fade_out = fade;
    it->a0 = it->a;
    it->out_t = 0.0f;
}

void pk_overlay_hide_glow(PkOverlay *o, float fade)
{
    for (int i = PK_OV_GLOW; i < PK_OV_DEATH; i++) pk_overlay_hide(o, i, fade);
}

int pk_overlay_ended(const PkOverlay *o, int slot)
{
    const PkOvItem *it = &o->it[slot];
    if (!it->on) return 1;
    if (slot == PK_OV_FLIP) return !o->loop && it->t * o->fb.fps >= (float)o->fb.nframes;
    if (slot == PK_OV_ROLL) return it->t >= ROLL_DELAY + o->roll_dur + 3.0f;   /* EndHoldSeconds */
    return 0;
}

int pk_overlay_shown(const PkOverlay *o, int slot) { return !o->it[slot].on || o->it[slot].t >= o->it[slot].fade_in; }

static PkWDraw *add(PkOverlay *o)
{
    if (o->ws.ndraws >= PK_OV_DRAWS) return NULL;
    PkWDraw *d = &o->d[o->ws.ndraws++];
    memset(d, 0, sizeof(*d));
    memset(d->rgba, 255, 4);
    d->uv[2] = d->uv[3] = 1.0f;
    return d;
}

static void rect(PkOverlay *o, float x, float y, float w, float h, const uint8_t c[4], float a)
{
    PkWDraw *d = add(o);
    if (!d) return;
    d->draw_as = 3;
    d->x = x; d->y = y; d->w = w; d->h = h;
    memcpy(d->rgba, c, 4);
    d->rgba[3] = (uint8_t)((float)c[3] * a + 0.5f);
}

static PkWDraw *image(PkOverlay *o, const char *res, float cx, float cy, float w, float h, float angle, float a)
{
    PkWDraw *d = add(o);
    if (!d) return NULL;
    d->res = res;
    d->res_kind = PKW_RES_TEXTURE;
    d->draw_as = 3;
    d->x = cx - w * 0.5f;
    d->y = cy - h * 0.5f;
    d->w = d->img[0] = w;
    d->h = d->img[1] = h;
    d->rgba[3] = (uint8_t)(a * 255.0f + 0.5f);
    if (angle != 0.0f) {
        float r = angle * 0.0174532925f, c = cosf(r), s = sinf(r);
        d->has_rot = 1;
        d->rot[0] = c;
        d->rot[1] = s;
        d->rot[2] = cx - (c * cx - s * cy);
        d->rot[3] = cy - (s * cx + c * cy);
    }
    return d;
}

/* ax: 0 a partir de x, 0,5 centrado em x, 1 termina em x; y = centro da linha */
static void text(PkOverlay *o, const char *s, const char *font, float pt, float x, float y, float ax, const uint8_t c[4], float a, float ls)
{
    float w = 0.0f, lh = pt * 1.6f, bl = pt * 1.2f;
    int n = ls != 0.0f ? pk_widget_letters(s) : 0;
    if (o->host.measure) o->host.measure(o->host.user, font, pt, s, &w, &lh, &bl);
    if (n > 1) w += (float)(n - 1) * ls;
    PkWDraw *d = add(o);
    if (!d) return;
    d->kind = 1;
    d->text = s;
    d->font = font;
    d->size_pt = pt;
    d->x = x - w * ax;
    d->y = y - lh * 0.5f;
    d->w = w;
    d->h = lh;
    d->baseline = bl;
    d->ls = ls;
    memcpy(d->rgba, c, 4);
    d->rgba[3] = (uint8_t)((float)c[3] * a + 0.5f);
}

static void roll_rows(PkOverlay *o, float top, float cx, float y0, float y1, float a)
{
    static const uint8_t white[4] = { 255, 255, 255, 255 }, gold[4] = { 255, 237, 203, 255 };
    for (int i = 0; i < o->nrows; i++) {
        const PkRollRow *r = &o->rows[i];
        float y = top + r->y;
        if (y < y0) continue;
        if (y > y1) break;
        if (r->style == STYLE_LOGO) { image(o, ROLL_LOGO, cx, y + 80.0f, 543.33f, 160.0f, 0.0f, a); continue; }
        float pt = style_size(r->style), mid = y + pt;
        if (r->col[0][0]) text(o, r->col[0], FONT_MAIN, 26.0f, cx - ROLL_GAP * 0.5f, mid, 1.0f, white, a, 0.0f);
        if (r->col[1][0]) text(o, r->col[1], FONT_MAIN, pt, cx, mid, 0.5f, r->style == 3 ? gold : white, a, 0.0f);
        if (r->col[2][0]) text(o, r->col[2], FONT_MAIN, 32.0f, cx + ROLL_GAP * 0.5f, mid, 0.0f, white, a, 0.0f);
    }
}

void pk_overlay_roll_view(PkOverlay *o, const float area[4], float pos, float bar_x, float bar_y, float bar_h, float k)
{
    o->ws.ndraws = 0;
    /* SliderBarColor (0,45) e SliderHandleColor (0, 0,9, 0,45) lineares -> sRGB */
    static const uint8_t bar[4] = { 180, 180, 180, 255 }, knob[4] = { 0, 243, 180, 255 };
    if (bar_h > 18.0f) {   /* WB_Credits.ScrollBar: BarThickness 4, polegar 18x18 (valor 1 = em cima) */
        rect(o, bar_x - 2.0f, bar_y + 9.0f, 4.0f, bar_h - 18.0f, bar, 1.0f);
        rect(o, bar_x - 9.0f, bar_y + (bar_h - 18.0f) * k, 18.0f, 18.0f, knob, 1.0f);
    }
    roll_rows(o, area[1] - pos, area[0] + area[2] * 0.5f, area[1] - 200.0f, area[1] + area[3], 1.0f);
}

static void draw_roll(PkOverlay *o, float a)
{
    static const uint8_t black[4] = { 0, 0, 0, 255 };
    PkOvItem *it = &o->it[PK_OV_ROLL];
    rect(o, 0.0f, -8.0f, PK_W_LAYOUT_W, PK_W_LAYOUT_H + 16.0f, black, a);
    float k = (it->t - ROLL_DELAY) / o->roll_dur;
    k = k < 0.0f ? 0.0f : k > 1.0f ? 1.0f : k;
    roll_rows(o, PK_W_LAYOUT_H - o->roll_len * k, PK_W_LAYOUT_W * 0.5f, -200.0f, PK_W_LAYOUT_H, a);
}

void pk_overlay_update(PkOverlay *o, float dt)
{
    o->ws.ndraws = 0;
    for (int i = 0; i < PK_OV_ITEMS; i++) {
        PkOvItem *it = &o->it[i];
        if (!it->on) continue;
        it->t += dt;
        if (it->closing) {
            it->out_t += dt;
            it->a = it->out_t >= it->fade_out ? 0.0f : it->a0 * (1.0f - it->out_t / it->fade_out);
            if (it->a <= 0.0f) {
                it->on = 0;
                if (i == PK_OV_FLIP) pk_flipbook_free(&o->fb);
                continue;
            }
        } else it->a = it->t >= it->fade_in ? 1.0f : it->t / it->fade_in;
        float a = it->a * it->opacity, cx = it->cx * 0.01f * PK_W_LAYOUT_W, cy = it->cy * 0.01f * PK_W_LAYOUT_H;
        float h = it->h * 0.01f * PK_W_LAYOUT_H;
        if (i < PK_OV_DEATH) {
            if (it->pulse > 0.0f) {
                PkWDraw *g = image(o, it->path, cx, cy, h * it->asp * 1.06f, h * 1.06f, it->angle,
                                   a * 0.5f * (0.5f - 0.5f * cosf(it->t / it->pulse * 6.2831853f)));
                if (g) { g->rgba[1] = 237; g->rgba[2] = 188; }   /* GlowColor (1; 0,85; 0,5) em sRGB */
            }
            image(o, it->path, cx, cy, h * it->asp, h, it->angle, a);
        } else if (i == PK_OV_DEATH) {
            if (it->band) {
                float bh = it->band_h * 0.01f * PK_W_LAYOUT_H;
                rect(o, 0.0f, cy - bh * 0.5f, PK_W_LAYOUT_W, bh, it->band_rgb, a);
            }
            float k = it->scale_s > 0.0f && it->t < it->scale_s ? it->t / it->scale_s : 1.0f;
            /* fonte 0x144e55522..0x144e5559a: Size = round(Size % x altura x 0,0075), LetterSpacing 150 (ctor 0x144d85a56, o unico uso nao muda) */
            float pt = fmaxf(floorf(h * 0.75f + 0.5f), 1.0f), sk = 1.0f + (it->scale - 1.0f) * k;
            text(o, it->text, FONT_HEAD, pt * sk, cx, cy, 0.5f, it->rgb, a, pk_widget_letter(150.0f, pt) * sk);
        } else if (i == PK_OV_FLIP) {
            int f = (int)(it->t * o->fb.fps);
            if (o->autoclose && f >= o->fb.nframes) { it->on = 0; pk_flipbook_free(&o->fb); continue; }
            f = o->loop ? f % o->fb.nframes : f < o->fb.nframes ? f : o->fb.nframes - 1;
            int sp = o->fb.frame[f];
            if (sp < 0 || sp >= o->fb.nspr) continue;
            const PkSprite *s = &o->fb.spr[sp];
            float x0 = s->v[0][0], x1 = x0, y0 = s->v[0][1], y1 = y0, u0 = s->v[0][2], u1 = u0, v0 = s->v[0][3], v1 = v0;
            for (int j = 1; j < 6; j++) {
                const float *q = s->v[j];
                x0 = fminf(x0, q[0]); x1 = fmaxf(x1, q[0]); y0 = fminf(y0, q[1]); y1 = fmaxf(y1, q[1]);
                u0 = fminf(u0, q[2]); u1 = fmaxf(u1, q[2]); v0 = fminf(v0, q[3]); v1 = fmaxf(v1, q[3]);
            }
            if (y1 <= y0) continue;
            PkWDraw *d = image(o, s->tex, cx, cy, h * (x1 - x0) / (y1 - y0), h, 0.0f, a);
            if (d) { d->uv[0] = u0; d->uv[1] = v0; d->uv[2] = u1; d->uv[3] = v1; }
        } else if (i == PK_OV_ROLL) draw_roll(o, it->a);
        else {
            float x = 36.0f - 120.0f * (1.0f - it->a);
            image(o, KILL_BAND, x + 215.0f, 290.0f + 17.0f, 430.0f, 34.0f, 0.0f, it->a);
            text(o, it->text, FONT_HEAD, 20.0f, x + 215.0f, 290.0f + 17.0f, 0.5f, it->rgb, it->a, 0.0f);
        }
    }
    noise_draw(o, dt);
}
