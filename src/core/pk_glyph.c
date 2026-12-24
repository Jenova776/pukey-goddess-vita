#include "pk_glyph.h"

#include <math.h>
#include <string.h>

void pk_glyph_clear(PkGlyphCache *c)
{
    if (c->pix) {
        memset(c->pix, 0, PK_GLYPH_ATLAS * PK_GLYPH_ATLAS);
        for (int y = 0; y < 4; y++) memset(c->pix + y * PK_GLYPH_ATLAS, 255, 4);
    }
    memset(c->hash, 0, sizeof(c->hash));
    c->cx = 6;
    c->cy = 0;
    c->row_h = 6;
    c->nglyphs = 0;
}

void pk_glyph_reset(PkGlyphCache *c)
{
    pk_glyph_clear(c);
    memset(c->metr, 0, sizeof(c->metr));
    memset(c->kern, 0, sizeof(c->kern));
    memset(c->size, 0, sizeof(c->size));
}

/* degraus de 2^(1/4) a partir de 8 px, em 1/4 de pixel; o texto movel e sempre reduzido (no maximo a 84%) */
static int bucket(int px4)
{
    static const int k[] = { 32, 38, 45, 54, 64, 76, 91, 108, 128, 152, 181, 215, 256, 304, 362 };
    for (unsigned i = 0; i < sizeof(k) / sizeof(k[0]); i++)
        if (px4 <= k[i]) return k[i];
    return 362;   /* acima de 90 px so amplia: glifos maiores enchem o atlas */
}

int pk_glyph_raster_size(PkGlyphCache *c, float px, int native, uint64_t now)
{
    int px4 = (int)(px * 4.0f + 0.5f);
    if (px4 < 1) px4 = 1;
    if (native) return px4;
    PkGlyphSize *old = &c->size[0];
    for (int i = 0; i < PK_GLYPH_SIZES; i++) {
        PkGlyphSize *s = &c->size[i];
        if (s->px4 == px4) {
            if (now - s->last > PK_GLYPH_GAP_US) s->first = now;
            s->last = now;
            return now - s->first >= PK_GLYPH_STABLE_US ? px4 : bucket(px4);
        }
        if (s->last < old->last) old = s;
    }
    old->px4 = px4;
    old->first = old->last = now;
    return bucket(px4);
}

const PkGlyphMetr *pk_glyph_metric(PkGlyphCache *c, const PkUiFamily *fam, uint32_t cp)
{
    uint32_t h = (cp * 2654435761u) ^ ((uint32_t)(uintptr_t)fam >> 4) * 40503u;
    PkGlyphMetr *m = &c->metr[(h >> 7) & (PK_GLYPH_METR - 1)];
    if (m->fam == fam && m->cp == cp) return m;
    m->fam = fam;
    m->cp = cp;
    m->face = NULL;
    m->gi = 0;
    m->adv = 0.0f;
    for (int i = 0; i < fam->nfaces; i++) {
        const PkFont *f = fam->faces[i];
        uint32_t gi = f ? pk_font_glyph_index(f, cp) : 0;
        if (!gi) continue;
        m->face = f;
        m->gi = gi;
        m->adv = pk_font_advance_gi(f, gi);
        break;
    }
    if (!m->face && cp >= 0xF700 && cp < 0xF900) {   /* forma tailandesa que o subconjunto nao tem: a normal */
        PkGlyphMetr n = *pk_glyph_metric(c, fam, 0x0E00 + (cp & 0x7F));
        m->fam = fam;
        m->cp = cp;
        m->face = n.face;
        m->gi = n.gi;
        m->adv = n.adv;
    }
    return m;
}

float pk_glyph_kern(PkGlyphCache *c, const PkFont *f, uint32_t a, uint32_t b)
{
    uint32_t h = (a * 2654435761u) ^ (b * 40503u) ^ (uint32_t)((uintptr_t)f >> 4);
    PkGlyphKern *k = &c->kern[(h >> 5) & (PK_GLYPH_KERN - 1)];
    if (k->face == f && k->a == a && k->b == b) return k->k;
    k->face = f;
    k->a = a;
    k->b = b;
    k->k = pk_font_kern_gi(f, a, b);
    return k->k;
}

const PkGlyphSlot *pk_glyph_get(PkGlyphCache *c, const PkFont *f, uint32_t gi, int px4)
{
    uint32_t h = (uint32_t)((uintptr_t)f >> 4) * 2654435761u ^ gi * 40503u ^ (uint32_t)px4 * 2246822519u;
    h ^= h >> 15;
    for (uint32_t i = 0; i < PK_GLYPH_HASH; i++) {
        PkGlyphSlot *g = &c->hash[(h + i) & (PK_GLYPH_HASH - 1)];
        if (g->face == f && g->gi == gi && g->px4 == px4) return g;
        if (g->face) continue;
        if (c->nglyphs >= PK_GLYPH_HASH * 3 / 4) return NULL;
        PkGlyph pg;
        float sc = pk_font_scale_for_points(f, (float)px4 / 4.0f * 72.0f / 96.0f);
        int r = pk_font_glyph_gi(f, gi, sc, &pg);
        c->rasters++;
        if (r == 0 && pg.w > 0 && pg.h > 0 && pg.bitmap && pg.w < PK_GLYPH_ATLAS && pg.h < PK_GLYPH_ATLAS) {
            if (c->cx + pg.w + 1 > PK_GLYPH_ATLAS) { c->cx = 0; c->cy += c->row_h + 1; c->row_h = 0; }
            if (c->cy + pg.h > PK_GLYPH_ATLAS) { pk_font_glyph_free(&pg); return NULL; }
            for (int y = 0; y < pg.h; y++)
                memcpy(c->pix + (c->cy + y) * PK_GLYPH_ATLAS + c->cx, pg.bitmap + y * pg.w, (size_t)pg.w);
            g->x = (int16_t)c->cx;
            g->y = (int16_t)c->cy;
            g->w = (int16_t)pg.w;
            g->h = (int16_t)pg.h;
            g->ok = 1;
            c->cx += pg.w + 1;
            if (pg.h > c->row_h) c->row_h = pg.h;
        } else {
            g->w = g->h = 0;
            g->ok = 0;
        }
        g->xoff = (int16_t)pg.xoff;
        g->yoff = (int16_t)pg.yoff;
        if (r == 0) pk_font_glyph_free(&pg);
        g->face = f;
        g->gi = gi;
        g->px4 = px4;
        c->nglyphs++;
        return g;
    }
    return NULL;
}

uint32_t pk_thai_shape(PkThai *st, uint32_t cp, const char *rest)
{
    if (cp < 0x0E00 || cp > 0x0E7F) { memset(st, 0, sizeof(*st)); return cp; }
    int upper = cp == 0x0E31 || (cp >= 0x0E34 && cp <= 0x0E37) || cp == 0x0E47 || cp == 0x0E4D;
    int tone = cp >= 0x0E48 && cp <= 0x0E4E && cp != 0x0E4D;
    if (upper || tone) {
        uint32_t r = cp;
        const uint8_t *n = (const uint8_t *)rest;
        if (tone && n[0] == 0xE0 && n[1] == 0xB8 && n[2] == 0xB3) r = 0xF880 + cp - 0x0E00;   /* U+0E33 (sara am) */
        else if (st->upper) r = 0xF780 + (st->tall ? 0x80u : 0u) + cp - 0x0E00;
        else if (st->tall) r = 0xF700 + cp - 0x0E00;
        st->upper |= (uint8_t)upper;
        st->tone = (uint8_t)tone;
        return r;
    }
    if (cp >= 0x0E38 && cp <= 0x0E3A) return cp;                    /* vogais de baixo: a base continua a mesma */
    if (cp == 0x0E33 && st->tone) { memset(st, 0, sizeof(*st)); return 0x0E32; }   /* o nikhahit ja veio com o tom */
    st->tall = cp == 0x0E1B || cp == 0x0E1D || cp == 0x0E1F;
    st->upper = st->tone = 0;
    return cp;
}
