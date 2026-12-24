#include "pk_font.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pk_pak.h"

#ifdef __vita__
#include "pk_log.h"
#define FONT_LOG pk_logf
#else
#define FONT_LOG(...) (fprintf(stderr, __VA_ARGS__), fputc('\n', stderr))
#endif

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#endif
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "../../third_party/stb/stb_truetype.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

#define FONT_PAK_DIR "PUKEY_GODDESS_SHOT_TRICK/Content/Bacchus/Gameplay/Font/"

int pk_font_load_mem(PkFont *f, uint8_t *ufont, size_t size, const char *name)
{
    memset(f, 0, sizeof(*f));
    snprintf(f->name, sizeof(f->name), "%s", name ? name : "?");
    if (!ufont || size < 16) { free(ufont); return -1; }
    /* .ufont: u32 tamanho do sfnt + sfnt (pode haver lixo depois) */
    uint32_t n = (uint32_t)ufont[0] | (uint32_t)ufont[1] << 8 | (uint32_t)ufont[2] << 16 | (uint32_t)ufont[3] << 24;
    if (n + 4u > size) { FONT_LOG("[FONT] %s: tamanho do sfnt invalido (%u > %u)", f->name, n, (unsigned)size - 4); free(ufont); return -2; }
    stbtt_fontinfo *info = (stbtt_fontinfo *)calloc(1, sizeof(*info));
    if (!info || !stbtt_InitFont(info, ufont + 4, 0)) {
        FONT_LOG("[FONT] %s: stbtt_InitFont falhou", f->name);
        free(info);
        free(ufont);
        return -3;
    }
    f->info = info;
    f->data = ufont;
    stbtt_GetFontVMetrics(info, &f->ascent, &f->descent, &f->line_gap);
    f->units_per_em = (int)(1.0f / stbtt_ScaleForMappingEmToPixels(info, 1.0f) + 0.5f);
    FONT_LOG("[FONT] %s: %u B, em=%d, asc=%d desc=%d gap=%d", f->name, n, f->units_per_em, f->ascent, f->descent,
            f->line_gap);
    return 0;
}

static int read_file(const char *path, uint8_t **out, size_t *size)
{
    FILE *fp = fopen(path, "rb");
    if (!fp) return -1;
    fseek(fp, 0, SEEK_END);
    long n = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    uint8_t *b = n > 0 ? (uint8_t *)malloc((size_t)n) : NULL;
    if (!b || fread(b, 1, (size_t)n, fp) != (size_t)n) { free(b); fclose(fp); return -2; }
    fclose(fp);
    *out = b;
    *size = (size_t)n;
    return 0;
}

int pk_font_load(PkFont *f, const char *face, const char *pak_path, const char *conv_dir)
{
    char p[512];
    const char *base = strrchr(face, '/');
    base = base ? base + 1 : face;
    uint8_t *b = NULL;
    size_t n = 0;
    if (pak_path) {
        PkPak pak;
        if (pk_pak_open(&pak, pak_path) == 0) {
            snprintf(p, sizeof(p), FONT_PAK_DIR "%s.ufont", face);
            int i = pk_pak_find(&pak, p);
            if (i < 0 || pk_pak_read_all(&pak, (uint32_t)i, &b, &n) != 0) b = NULL;
            pk_pak_close(&pak);
            if (b) return pk_font_load_mem(f, b, n, base);
        }
    }
    snprintf(p, sizeof(p), "%s/%s.ufont", conv_dir, face);
    if (read_file(p, &b, &n) == 0) return pk_font_load_mem(f, b, n, base);
    memset(f, 0, sizeof(*f));
    FONT_LOG("[FONT] %s nao encontrada (nem no .pak nem em %s): rode tools/convert_all.py --only font", face, p);
    return -10;
}

void pk_font_free(PkFont *f)
{
    free(f->info);
    free(f->data);
    memset(f, 0, sizeof(*f));
}

float pk_font_scale_for_points(const PkFont *f, float points)
{
    return stbtt_ScaleForMappingEmToPixels((const stbtt_fontinfo *)f->info, points * 96.0f / 72.0f);
}

int pk_font_has_glyph(const PkFont *f, uint32_t cp)
{
    return f->info && stbtt_FindGlyphIndex((const stbtt_fontinfo *)f->info, (int)cp) != 0;
}

uint32_t pk_font_glyph_index(const PkFont *f, uint32_t cp)
{
    return f->info ? (uint32_t)stbtt_FindGlyphIndex((const stbtt_fontinfo *)f->info, (int)cp) : 0;
}

float pk_font_advance_gi(const PkFont *f, uint32_t gi)
{
    int adv, lsb;
    stbtt_GetGlyphHMetrics((const stbtt_fontinfo *)f->info, (int)gi, &adv, &lsb);
    return (float)adv;
}

float pk_font_kern_gi(const PkFont *f, uint32_t a, uint32_t b)
{
    return (float)stbtt_GetGlyphKernAdvance((const stbtt_fontinfo *)f->info, (int)a, (int)b);
}

int pk_font_glyph_gi(const PkFont *f, uint32_t gi, float scale, PkGlyph *g)
{
    memset(g, 0, sizeof(*g));
    if (!gi) return -1;
    g->advance = pk_font_advance_gi(f, gi) * scale;
    g->bitmap = stbtt_GetGlyphBitmap((const stbtt_fontinfo *)f->info, scale, scale, (int)gi, &g->w, &g->h, &g->xoff, &g->yoff);
    return 0;
}

int pk_font_glyph(const PkFont *f, uint32_t cp, float scale, PkGlyph *g)
{
    return pk_font_glyph_gi(f, pk_font_glyph_index(f, cp), scale, g);
}

void pk_font_glyph_free(PkGlyph *g)
{
    if (g->bitmap) stbtt_FreeBitmap(g->bitmap, NULL);
    g->bitmap = NULL;
}

float pk_font_kern(const PkFont *f, uint32_t a, uint32_t b, float scale)
{
    return (float)stbtt_GetCodepointKernAdvance((const stbtt_fontinfo *)f->info, (int)a, (int)b) * scale;
}

uint32_t pk_utf8_next(const char **s)
{
    const uint8_t *p = (const uint8_t *)*s;
    uint32_t c = *p++;
    int extra = 0;
    if (c < 0x80) extra = 0;
    else if ((c & 0xE0) == 0xC0) { c &= 0x1F; extra = 1; }
    else if ((c & 0xF0) == 0xE0) { c &= 0x0F; extra = 2; }
    else if ((c & 0xF8) == 0xF0) { c &= 0x07; extra = 3; }
    else { *s = (const char *)p; return 0xFFFD; }
    for (int i = 0; i < extra; i++) {
        if ((*p & 0xC0) != 0x80) { *s = (const char *)p; return 0xFFFD; }
        c = (c << 6) | (*p++ & 0x3F);
    }
    *s = (const char *)p;
    return c;
}
