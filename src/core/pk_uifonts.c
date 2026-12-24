#include "pk_uifonts.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pk_linebreak.h"
#ifdef __vita__
#include "pk_log.h"
#define UF_LOG(...) pk_logf(__VA_ARGS__)
#else
#define UF_LOG(...) do { fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } while (0)
#endif

static const char *const k_need[] = { "ja", "zh-Hans", "zh-Hant", "ko", "th" };

static int needs_faces(const char *culture)
{
    for (int i = 0; i < (int)(sizeof(k_need) / sizeof(k_need[0])); i++)
        if (!strcmp(k_need[i], culture)) return 1;
    return 0;
}

static char *read_text(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *s = n > 0 ? (char *)malloc((size_t)n + 1) : NULL;
    if (s && fread(s, 1, (size_t)n, f) != (size_t)n) { free(s); s = NULL; }
    fclose(f);
    if (s) s[n] = 0;
    return s;
}

static void add(PkUiFamily *fam, const PkFont *f)
{
    if (!f->info) return;
    if (fam->nfaces < PK_UI_MAX_FACES) fam->faces[fam->nfaces++] = f;
    else UF_LOG("[FONT] familia cheia: %s ficou de fora", f->name);
}

static void build(PkUiFonts *u)
{
    PkUiFamily *fam[2] = { &u->main, &u->head };
    const PkFont *base[2] = { &u->f_main, &u->f_head };
    for (int k = 0; k < 2; k++) {
        memset(fam[k], 0, sizeof(*fam[k]));
        for (int i = 0; i < u->nlang; i++)
            if (u->lang_role[i] == (k ? 'h' : 'm')) add(fam[k], &u->lang[i]);
        fam[k]->metric = base[k]->info ? fam[k]->nfaces : 0;   /* a altura da linha e sempre a da face padrao */
        add(fam[k], base[k]);
        add(fam[k], &u->f_scsym);
        add(fam[k], &u->f_sym);
    }
}

int pk_uifonts_init(PkUiFonts *u, const char *pak, const char *conv_dir)
{
    memset(u, 0, sizeof(*u));
    snprintf(u->conv, sizeof(u->conv), "%s", conv_dir);
    int r = pk_font_load(&u->f_main, "Oswald-Medium/Oswald-Medium", pak, conv_dir);
    pk_font_load(&u->f_head, "NotoSerif/NotoSerif-Black", pak, conv_dir);
    /* FallbackTypeface "SC" do Font_Main = NotoSerifSC-Black: so os simbolos (subconjunto do conversor) */
    pk_font_load(&u->f_scsym, "NotoSerifSC-Black/NotoSerifSC-Symbols", NULL, conv_dir);
    pk_font_load(&u->f_sym, "NotoSansSymbols/NotoSansSymbols", pak, conv_dir);
    build(u);
    return r;
}

int pk_uifonts_available(const PkUiFonts *u, const char *culture)
{
    if (!needs_faces(culture)) return 1;
    char p[256];
    snprintf(p, sizeof(p), "%s/Lang/%s.txt", u->conv, culture);
    FILE *f = fopen(p, "rb");
    if (!f) return 0;
    fclose(f);
    return 1;
}

static void free_lang(PkUiFonts *u)
{
    for (int i = 0; i < u->nlang; i++) pk_font_free(&u->lang[i]);
    u->nlang = 0;
    pk_lb_set_thai_words(NULL);
}

int pk_uifonts_set_lang(PkUiFonts *u, const char *culture)
{
    const char *want = needs_faces(culture) ? culture : "names";
    if (!strcmp(want, u->culture)) return 0;
    char p[256];
    free_lang(u);
    snprintf(u->culture, sizeof(u->culture), "%s", want);
    snprintf(p, sizeof(p), "%s/Lang/%s.txt", u->conv, want);
    char *m = read_text(p);
    if (!m) UF_LOG("[FONT] sem %s: rode tools/convert_all.py --only lang", p);
    for (char *l = m ? strtok(m, "\r\n") : NULL; l; l = strtok(NULL, "\r\n")) {
        char role[8], face[96];
        if (sscanf(l, "%7s %95s", role, face) != 2) continue;
        if (u->nlang >= PK_UIFONTS_LANG) { UF_LOG("[FONT] %s: faces demais", p); break; }
        if (pk_font_load(&u->lang[u->nlang], face, NULL, u->conv) != 0) continue;
        u->lang_role[u->nlang++] = role[0];
    }
    free(m);
    if (!strcmp(want, "th")) {
        snprintf(p, sizeof(p), "%s/Lang/th.words", u->conv);
        char *w = read_text(p);
        if (!w) UF_LOG("[FONT] sem %s: quebra de linha tailandesa por silaba", p);
        pk_lb_set_thai_words(w);
    }
    build(u);
    return 1;
}

void pk_uifonts_free(PkUiFonts *u)
{
    free_lang(u);
    pk_font_free(&u->f_main);
    pk_font_free(&u->f_head);
    pk_font_free(&u->f_scsym);
    pk_font_free(&u->f_sym);
    memset(u, 0, sizeof(*u));
}
