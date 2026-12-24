#include "pk_mp4.h"

#include <stdlib.h>
#include <string.h>

static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static uint32_t be16(const uint8_t *p) { return (uint32_t)p[0] << 8 | p[1]; }

typedef struct { const uint8_t *p; uint32_t n; } Box;   /* conteudo da caixa */

/* k-esima caixa "type" dentro de b */
static int find_box(Box b, const char *type, int k, Box *out)
{
    uint32_t o = 0;
    while (b.n - o >= 8) {
        uint32_t sz = be32(b.p + o);
        if (sz == 0) sz = b.n - o;
        if (sz < 8 || sz > b.n - o) return -1;   /* tamanho de 64 bits (1) nao aparece nos videos convertidos */
        if (!memcmp(b.p + o + 4, type, 4) && k-- == 0) {
            out->p = b.p + o + 8;
            out->n = sz - 8;
            return 0;
        }
        o += sz;
    }
    return -1;
}

typedef struct { const uint8_t *p; uint32_t n, bit; } Bits;   /* RBSP: pula os bytes 03 de emulacao */

static uint32_t bit1(Bits *b)
{
    uint32_t i = b->bit >> 3;
    if (i >= b->n) return 0;
    uint32_t v = b->p[i] >> (7 - (b->bit & 7)) & 1;
    b->bit++;
    if (!(b->bit & 7)) {
        i = b->bit >> 3;
        if (i >= 2 && i < b->n && b->p[i] == 3 && !b->p[i - 1] && !b->p[i - 2]) b->bit += 8;
    }
    return v;
}

static uint32_t bitsn(Bits *b, int n) { uint32_t v = 0; while (n--) v = v << 1 | bit1(b); return v; }

static uint32_t ue(Bits *b)
{
    int z = 0;
    while (z < 32 && b->bit < b->n * 8 && !bit1(b)) z++;
    return z >= 32 ? 0 : (1u << z) - 1 + bitsn(b, z);
}

/* seq_parameter_set (H.264 7.3.2.1.1). Perfis High (com matrizes) nao sao usados pelo conversor. */
static int parse_sps(PkMp4 *m, const uint8_t *p, uint32_t n)
{
    if (n < 5) return -1;
    if (p[1] != 66 && p[1] != 77 && p[1] != 88) return -2;
    Bits b = { p, n, 32 };
    ue(&b);                                    /* seq_parameter_set_id */
    ue(&b);                                    /* log2_max_frame_num_minus4 */
    uint32_t t = ue(&b);                       /* pic_order_cnt_type */
    if (t == 0) ue(&b);
    else if (t == 1) {
        bit1(&b); ue(&b); ue(&b);
        for (uint32_t k = ue(&b); k && k < 256; k--) ue(&b);
    }
    m->refs = (int)ue(&b);
    bit1(&b);
    uint32_t mw = ue(&b) + 1, mh = ue(&b) + 1;
    if (!bit1(&b)) mh *= 2;                    /* frame_mbs_only_flag */
    if (mw > 256 || mh > 256) return -3;
    m->w = (int)mw * 16;
    m->h = (int)mh * 16;
    return 0;
}

static uint32_t put_nal(uint8_t *dst, uint32_t o, const uint8_t *p, uint32_t n)
{
    static const uint8_t sc[4] = { 0, 0, 0, 1 };
    memcpy(dst + o, sc, 4);
    memcpy(dst + o + 4, p, n);
    return o + 4 + n;
}

int pk_mp4_parse(PkMp4 *m, const uint8_t *d, size_t len)
{
    memset(m, 0, sizeof(*m));
    if (len > 0x7FFFFFFF) return -1;
    Box file = { d, (uint32_t)len }, moov, trak, mdia, x, stbl, stsd, stsz, stsc, stco, stts, mdhd, c;
    if (find_box(file, "moov", 0, &moov)) return -2;
    int found = 0;
    for (int k = 0; !found && !find_box(moov, "trak", k, &trak); k++)
        found = !find_box(trak, "mdia", 0, &mdia) && !find_box(mdia, "hdlr", 0, &x) && x.n >= 12 && !memcmp(x.p + 8, "vide", 4);
    if (!found || find_box(mdia, "mdhd", 0, &mdhd) || mdhd.n < 24 || find_box(mdia, "minf", 0, &x) || find_box(x, "stbl", 0, &stbl)) return -3;
    if (find_box(stbl, "stsd", 0, &stsd) || find_box(stbl, "stsz", 0, &stsz) || find_box(stbl, "stsc", 0, &stsc) ||
        find_box(stbl, "stco", 0, &stco) || find_box(stbl, "stts", 0, &stts)) return -4;
    m->reorder = !find_box(stbl, "ctts", 0, &x);
    /* stsd: 8 B (versao, n) + entrada avc1 (8 + 78 B) + caixas filhas */
    if (stsd.n < 94 || memcmp(stsd.p + 12, "avc1", 4)) return -5;
    Box ent = { stsd.p + 94, stsd.n - 94 }, avcc;
    if (find_box(ent, "avcC", 0, &avcc) || avcc.n < 7) return -5;
    if ((avcc.p[4] & 3) != 3) return -6;   /* tamanho das NAL em 4 bytes */

    uint32_t n = stsz.n >= 12 ? be32(stsz.p + 8) : 0, fixed = stsz.n >= 12 ? be32(stsz.p + 4) : 0;
    uint32_t nchunk = stco.n >= 8 ? be32(stco.p + 4) : 0, nsc = stsc.n >= 8 ? be32(stsc.p + 4) : 0;
    if (!n || n > 100000 || (!fixed && (stsz.n - 12) / 4 < n) || (stco.n - 8) / 4 < nchunk || !nsc || (stsc.n - 8) / 12 < nsc) return -7;
    uint32_t scale = be32(mdhd.p + (mdhd.p[0] == 1 ? 20 : 12));
    if (stts.n < 16 || !scale) return -7;
    m->frame_s = (float)be32(stts.p + 12) / (float)scale;

    m->es = malloc(len + avcc.n + 64);     /* prefixo de 4 B = codigo de inicio de 4 B: nunca cresce */
    m->off = malloc((n + 1) * sizeof(uint32_t));
    if (!m->es || !m->off) { pk_mp4_free(m); return -8; }
    uint32_t o = 0, i = 0, ph = 5;
    m->off[0] = 0;
    for (int set = 0; set < 2; set++) {    /* SPS (contagem nos 5 bits baixos), depois PPS */
        uint32_t cnt = ph < avcc.n ? avcc.p[ph++] & (set ? 0xFF : 0x1F) : 0;
        while (cnt--) {
            uint32_t sz = avcc.n - ph >= 2 && ph < avcc.n ? be16(avcc.p + ph) : 0;
            if (!sz || sz > avcc.n - ph - 2) { pk_mp4_free(m); return -9; }
            if (!set && !m->w && parse_sps(m, avcc.p + ph + 2, sz) != 0) { pk_mp4_free(m); return -10; }
            o = put_nal(m->es, o, avcc.p + ph + 2, sz);
            ph += 2 + sz;
        }
    }
    uint32_t sc = 0;
    for (uint32_t ch = 0; ch < nchunk && i < n; ch++) {
        while (sc + 1 < nsc && be32(stsc.p + 8 + 12 * (sc + 1)) <= ch + 1) sc++;
        uint32_t per = be32(stsc.p + 8 + 12 * sc + 4), pos = be32(stco.p + 8 + 4 * ch);
        for (uint32_t k = 0; k < per && i < n; k++) {
            uint32_t sz = fixed ? fixed : be32(stsz.p + 12 + 4 * i);
            if (pos > len || sz > len - pos) { pk_mp4_free(m); return -11; }
            c.p = d + pos;
            c.n = sz;
            for (uint32_t q = 0; c.n - q >= 4 && q < c.n;) {
                uint32_t nal = be32(c.p + q);
                if (nal > c.n - q - 4) { pk_mp4_free(m); return -12; }
                o = put_nal(m->es, o, c.p + q + 4, nal);
                q += 4 + nal;
            }
            pos += sz;
            m->off[++i] = o;
        }
    }
    if (i != n || !m->w) { pk_mp4_free(m); return -13; }
    m->n = (int)n;
    return 0;
}

void pk_mp4_free(PkMp4 *m)
{
    free(m->es);
    free(m->off);
    m->es = NULL;
    m->off = NULL;
    m->n = 0;
}
