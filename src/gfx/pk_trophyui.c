#include "pk_trophyui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vitaGL.h>

#include "pk_file.h"
#include "pk_log.h"
#include "pk_trophy.h"

#define N (PK_TROPHIES + 1)
#define N_UI 5
enum { T_TITLE = 0, T_NEW, T_HIDDEN, T_HIDDEN_TEXT, T_ALL };
#define CELL 128
#define ROW 74.0f
#define TOP 72.0f
#define BOTTOM 536.0f
#define X0 70.0f
#define X1 890.0f
#define NOTE_S 5.0f

static struct {
    char     path[96];
    uint32_t side, tex_off, tex_size, nlang;
    uint8_t  hidden[N], cc[N], cg[N];
    char    *str;                      /* bloco do idioma */
    const char *s[N_UI + 2 * N];
    GLuint   atlas, note;
    int      open, note_id, drag;
    float    note_t, sel_t, rep, pos, last_y, tap_y, moved;
    int      sel;
} g;

static uint32_t rd(PkFile *f, int64_t off)
{
    uint32_t v = 0;
    pk_file_read_at(f, off, &v, 4);
    return v;
}

int pk_trophyui_init(const char *bin)
{
    char m[4] = { 0 };
    PkFile *f = pk_file_open(bin);
    if (f) pk_file_read_at(f, 0, m, 4);
    if (!f || memcmp(m, "PKTY", 4) || rd(f, 4) != 1) {
        pk_logf("[TROFEU] sem %s: conquistas sem lista nem aviso do port (tools/make_trophies.py)", bin);
        if (f) pk_file_close(f);
        return -1;
    }
    snprintf(g.path, sizeof(g.path), "%s", bin);
    g.nlang = rd(f, 8);
    g.side = rd(f, 12);
    g.tex_off = rd(f, 16);
    g.tex_size = rd(f, 20);
    pk_file_read_at(f, 24, g.hidden, N);
    pk_file_read_at(f, 24 + N, g.cc, N);
    pk_file_read_at(f, 24 + 2 * N, g.cg, N);
    pk_file_close(f);
    return 0;
}

void pk_trophyui_set_lang(int lang)
{
    if (!g.path[0]) return;
    if (lang < 0 || (uint32_t)lang >= g.nlang) lang = 0;
    PkFile *f = pk_file_open(g.path);
    if (!f) return;
    uint32_t off = rd(f, 24 + 3 * N + 8 * lang), size = rd(f, 28 + 3 * N + 8 * lang);
    char *b = size && size < 65536 ? malloc(size + 1) : NULL;
    if (b && pk_file_read_at(f, off, b, size) == 0) {
        b[size] = 0;
        free(g.str);
        g.str = b;
        const char *p = b;
        for (int i = 0; i < N_UI + 2 * N; i++) {
            g.s[i] = p < b + size ? p : "";
            p += strlen(g.s[i]) + 1;
        }
    } else free(b);
    pk_file_close(f);
}

int pk_trophyui_ready(void) { return g.str != NULL; }
int pk_trophyui_is_open(void) { return g.open; }

static GLuint upload(int w, int h, const void *px, uint32_t n)
{
    GLuint t = 0;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glCompressedTexImage2D(GL_TEXTURE_2D, 0, GL_COMPRESSED_RGB_S3TC_DXT1_EXT, w, h, 0, (GLsizei)n, px);
    return t;
}

int pk_trophyui_open(void)
{
    if (!g.str || g.open) return -1;
    uint8_t *b = malloc(g.tex_size);
    PkFile *f = b ? pk_file_open(g.path) : NULL;
    if (f && pk_file_read_at(f, g.tex_off, b, g.tex_size) == 0) {
        g.atlas = upload((int)g.side, (int)g.side, b, g.tex_size);
        glFinish();   /* o vitaGL reordena na GPU, lendo de b */
    } else pk_logf("[TROFEU] icones da lista nao carregaram");
    if (f) pk_file_close(f);
    free(b);
    g.open = 1;
    g.sel = 1;
    g.pos = g.rep = 0.0f;
    g.drag = 1;   /* o dedo que abriu nao conta */
    g.moved = 99.0f;
    return 0;
}

void pk_trophyui_close(void)
{
    if (!g.open) return;
    g.open = 0;
    if (g.atlas) { glFinish(); glDeleteTextures(1, &g.atlas); }
    g.atlas = 0;
}

static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }

void pk_trophyui_input(const PkTrophyIn *in, float dt)
{
    const float view = BOTTOM - TOP, max = ROW * PK_TROPHIES - view;
    if (in->close) { pk_trophyui_close(); return; }
    int d = in->down - in->up, page = (int)(view / ROW);
    if (in->held) {   /* repete depois de 0,35 s, 11 por segundo */
        g.rep += dt;
        if (!d && g.rep > 0.35f) { g.rep -= 0.09f; d = in->held; }
    } else g.rep = 0.0f;
    d += (in->right - in->left) * page;
    if (d) {
        g.sel = (int)clampf((float)(g.sel + d), 1.0f, PK_TROPHIES);
        float y = (float)(g.sel - 1) * ROW;
        if (y < g.pos) g.pos = y;
        if (y + ROW > g.pos + view) g.pos = y + ROW - view;
    }
    if (in->touch) {
        if (!g.drag) { g.moved = 0.0f; g.tap_y = in->ty; }
        else if (g.moved < 90.0f) {
            float dy = in->ty - g.last_y;
            g.pos -= dy;
            g.moved += dy < 0.0f ? -dy : dy;
            if (g.moved > 8.0f && g.moved < 90.0f) g.moved = 8.5f;
        }
        g.last_y = in->ty;
        g.drag = 1;
    } else {
        if (g.drag && g.moved < 8.0f && g.tap_y > TOP) g.sel = (int)clampf((g.tap_y - TOP + g.pos) / ROW + 1.0f, 1.0f, PK_TROPHIES);
        g.drag = 0;
    }
    g.pos = clampf(g.pos, 0.0f, max);
}

/* ate 2 linhas; encolhe para caber na largura */
static void lines(const PkUiFamily *fam, float px, float x, float y, float w, float lh, uint32_t c, const char *s, int middle)
{
    char a[256], *nl;
    snprintf(a, sizeof(a), "%s", s);
    for (char *p = a; *p; p++) if (*p == '\r') *p = ' ';
    nl = strchr(a, '\n');
    if (nl) *nl++ = 0;
    if (!nl && middle) y += lh * 0.5f;
    for (int i = 0; i < 2; i++) {
        char *t = i ? nl : a;
        if (!t || !*t) continue;
        for (char *p = t; *p; p++) if (*p == '\n') *p = ' ';
        float tw = pk_ui_text_width(fam, px, t), k = tw > w ? w / tw : 1.0f;
        pk_ui_text(fam, px * k, x, y + (i ? lh : 0.0f), c, t);
    }
}

static void icon(int cell, float x, float y, float s, uint32_t rgba)
{
    if (cell == 255 || !g.atlas) return;
    float k = (float)CELL / (float)g.side, e = 0.5f / (float)g.side, u = (float)(cell % 8) * k, v = (float)(cell / 8) * k;
    pk_ui_image(g.atlas, x, y, s, s, u + e, v + e, u + k - e, v + k - e, rgba);
}

static void draw_list(const PkUiFamily *fm, const PkUiFamily *fh)
{
    char b[48];
    int n = pk_trophy_total();
    pk_ui_begin();
    pk_ui_rect(0, 0, 960, 544, 0x0C0612F4u);
    for (int i = 1; i <= PK_TROPHIES; i++) {
        float y = TOP + (float)(i - 1) * ROW - g.pos;
        if (y + ROW <= TOP || y >= BOTTOM) continue;
        int has = pk_trophy_has(i), secret = g.hidden[i] && !has;
        pk_ui_rect(X0, y + 2.0f, X1 - X0, ROW - 4.0f, i == g.sel ? 0x4A1636FFu : has ? 0x24122CFFu : 0x1A1420FFu);
        if (i == g.sel) pk_ui_rect(X0, y + 2.0f, 4.0f, ROW - 4.0f, 0xFF4F92FFu);
        float ix = X0 + 12.0f, iy = y + 7.0f;
        pk_ui_rect(ix, iy, 60, 60, 0x2C2434FFu);
        if (secret) pk_ui_text(fh, 40.0f, ix + 30.0f - pk_ui_text_width(fh, 40.0f, "?") * 0.5f, iy + 45.0f, 0x8A7C94FFu, "?");
        else icon(has ? g.cc[i] : g.cg[i], ix, iy, 60.0f, 0xFFFFFFFFu);
        uint32_t d = pk_trophy_date(i);
        float wr = 0.0f;
        if (d > 1) {
            snprintf(b, sizeof(b), "%04u-%02u-%02u", (unsigned)(d >> 16), (unsigned)(d >> 8 & 255), (unsigned)(d & 255));
            wr = pk_ui_text_width(fm, 16.0f, b);
            pk_ui_text(fm, 16.0f, X1 - 16.0f - wr, y + 28.0f, 0xC8B4D0FFu, b);
            wr += 16.0f;
        }
        const float tx = ix + 74.0f, tw = X1 - 16.0f - tx;
        lines(fm, 22.0f, tx, y + 28.0f, tw - wr, 0.0f, has ? 0xFFFFFFFFu : 0xA79CB0FFu, secret ? g.s[T_HIDDEN] : g.s[N_UI + 2 * i], 0);
        lines(fm, 15.0f, tx, y + 47.0f, tw, 17.0f, has ? 0xE4C9DCFFu : 0x8A7F93FFu, secret ? g.s[T_HIDDEN_TEXT] : g.s[N_UI + 2 * i + 1], 1);
    }
    /* cabecalho e rodape por cima das linhas cortadas */
    pk_ui_rect(0, 0, 960, TOP, 0x0C0612FFu);
    pk_ui_rect(0, BOTTOM, 960, 544.0f - BOTTOM, 0x0C0612FFu);
    pk_ui_text(fh, 32.0f, X0, 46.0f, 0xFFFFFFFFu, g.s[T_TITLE]);
    snprintf(b, sizeof(b), "%d / %d", n, PK_TROPHIES);
    pk_ui_text(fm, 24.0f, X1 - pk_ui_text_width(fm, 24.0f, b), 44.0f, 0xFF8AB6FFu, b);
    pk_ui_rect(X0, 58.0f, X1 - X0, 4.0f, 0x2C2434FFu);
    pk_ui_rect(X0, 58.0f, (X1 - X0) * (float)n / PK_TROPHIES, 4.0f, 0xFF4F92FFu);
    const float view = BOTTOM - TOP, all = ROW * PK_TROPHIES;
    pk_ui_rect(X1 + 10.0f, TOP, 4.0f, view, 0x2C2434FFu);
    pk_ui_rect(X1 + 10.0f, TOP + view * g.pos / all, 4.0f, view * view / all, 0xC8B4D0FFu);
    pk_ui_end();
}

/* o icone do aviso e lido sozinho (8 KB): o atlas inteiro so existe com a lista aberta */
static void note_begin(int id)
{
    static uint8_t px[CELL * CELL / 2];
    const uint32_t row = CELL / 4 * 8, cell = g.cc[id], pitch = g.side / 4 * 8;
    PkFile *f = pk_file_open(g.path);
    int ok = f != NULL;
    for (uint32_t i = 0; ok && i < CELL / 4; i++)
        ok = pk_file_read_at(f, g.tex_off + (cell / 8 * (CELL / 4) + i) * pitch + cell % 8 * row, px + i * row, row) == 0;
    if (f) pk_file_close(f);
    if (g.note) glDeleteTextures(1, &g.note);
    g.note = ok ? upload(CELL, CELL, px, sizeof(px)) : 0;
    g.note_id = id;
    g.note_t = 0.0f;
}

static void draw_note(const PkUiFamily *fm)
{
    float a = clampf(g.note_t / 0.25f, 0.0f, 1.0f) * clampf((NOTE_S - g.note_t) / 0.35f, 0.0f, 1.0f);
    a = a * a * (3.0f - 2.0f * a);
    const char *nm = g.s[N_UI + 2 * g.note_id];
    float w1 = pk_ui_text_width(fm, 16.0f, g.s[T_NEW]), w2 = pk_ui_text_width(fm, 22.0f, nm);
    float w = clampf((w1 > w2 ? w1 : w2) + 96.0f, 260.0f, 560.0f), x = 960.0f - 16.0f - w, y = -80.0f + 96.0f * a;
    pk_ui_begin();
    pk_ui_rect(x, y, w, 72.0f, 0x1A0E22F0u);
    pk_ui_rect(x, y, 4.0f, 72.0f, 0xFF4F92FFu);
    if (g.note) pk_ui_image(g.note, x + 12.0f, y + 6.0f, 60, 60, 0, 0, 1, 1, 0xFFFFFFFFu);
    lines(fm, 16.0f, x + 82.0f, y + 27.0f, w - 96.0f, 0.0f, 0xFF8AB6FFu, g.s[T_NEW], 0);
    lines(fm, 22.0f, x + 82.0f, y + 54.0f, w - 96.0f, 0.0f, 0xFFFFFFFFu, nm, 0);
    pk_ui_end();
}

void pk_trophyui_draw(const PkUiFamily *fm, const PkUiFamily *fh, float dt)
{
    if (!g.str) return;
    if (g.open) draw_list(fm, fh);
    if (!g.note_id) {
        int id = pk_trophy_notice_pop();
        if (id) note_begin(id);
    }
    if (!g.note_id) return;
    draw_note(fm);
    g.note_t += dt > 0.1f ? 0.1f : dt;
    if (g.note_t >= NOTE_S) g.note_id = 0;
}

void pk_trophyui_hint(const PkUiFamily *fm, float x, float y)
{
    char b[96];
    if (!g.str || g.open) return;
    snprintf(b, sizeof(b), "SELECT  %s  %d/%d", g.s[T_TITLE], pk_trophy_total(), PK_TROPHIES);
    x -= pk_ui_text_width(fm, 15.0f, b);
    pk_ui_begin();
    pk_ui_text(fm, 15.0f, x + 1.0f, y + 1.0f, 0x000000C0u, b);
    pk_ui_text(fm, 15.0f, x, y, 0xE8D8E8FFu, b);
    pk_ui_end();
}
