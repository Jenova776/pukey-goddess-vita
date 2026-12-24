#include "pk_linebreak.h"

#include <stdlib.h>
#include <string.h>

#include "pk_font.h"      /* pk_utf8_next */

/* ---- quebra de linha (o Slate usa o iterador da ICU = UAX #14; aqui as regras que os textos do jogo exercitam) */
typedef enum { LB_AL = 0, LB_SP, LB_ID, LB_NS /* nao comeca linha */, LB_OP /* nao termina linha */, LB_HY, LB_TH, LB_QU /* aspas curvas */, LB_B2 /* travessao */ } LbClass;

static LbClass lb_class(uint32_t c)
{
    if (c == ' ' || c == 0x3000 || c == 0x200B) return LB_SP;
    if (c == '-') return LB_HY;
    if (c >= 0x2018 && c <= 0x201F) return LB_QU;
    if (c == 0x2014) return LB_B2;
    if (c < 0x2010) return c >= 0x0E00 && c < 0x0E80 ? LB_TH : LB_AL;
    if ((c >= 0x2024 && c <= 0x2026) || c == 0x203C || (c >= 0x2047 && c <= 0x2049)) return LB_NS;   /* reticencias (IN), !! ?! */
    if (c < 0x2E80) return LB_AL;
    if (c >= 0x3001 && c <= 0x3002) return LB_NS;
    if (c >= 0x3008 && c <= 0x3011) return c & 1 ? LB_NS : LB_OP;      /* pares de colchetes: par = abre */
    if (c >= 0x3014 && c <= 0x301B) return c & 1 ? LB_NS : LB_OP;
    if (c == 0x3005 || c == 0x301C || c == 0x303B || c == 0x309B || c == 0x309C || c == 0x309D || c == 0x309E ||
        c == 0x30A0 || (c >= 0x30FB && c <= 0x30FE)) return LB_NS;
    /* kana pequeno e o traco de prolongamento (CJ -> NS, LB1) */
    if (c == 0x3041 || c == 0x3043 || c == 0x3045 || c == 0x3047 || c == 0x3049 || c == 0x3063 || c == 0x3083 ||
        c == 0x3085 || c == 0x3087 || c == 0x308E || c == 0x3095 || c == 0x3096) return LB_NS;
    if (c == 0x30A1 || c == 0x30A3 || c == 0x30A5 || c == 0x30A7 || c == 0x30A9 || c == 0x30C3 || c == 0x30E3 ||
        c == 0x30E5 || c == 0x30E7 || c == 0x30EE || c == 0x30F5 || c == 0x30F6) return LB_NS;
    if (c >= 0xAC00 && c < 0xD7B0) return LB_AL;                       /* hangul por palavra (UE: HangulTextWrappingMethod PerWord) */
    if (c == 0xFF08 || c == 0xFF3B || c == 0xFF5B || c == 0xFF5F || c == 0xFF62) return LB_OP;
    if (c == 0xFF01 || c == 0xFF09 || c == 0xFF0C || c == 0xFF0E || c == 0xFF1A || c == 0xFF1B || c == 0xFF1F ||
        c == 0xFF3D || c == 0xFF5D || (c >= 0xFF60 && c <= 0xFF65 && c != 0xFF62)) return LB_NS;
    return LB_ID;
}

/* sinais combinados do tailandes (ficam com a consoante) e vogais que vem antes dela */
static int thai_mark(uint32_t c) { return c == 0x0E31 || (c >= 0x0E33 && c <= 0x0E3A) || (c >= 0x0E45 && c <= 0x0E4E) || c == 0x0E30 || c == 0x0E32; }
static int thai_lead(uint32_t c) { return c >= 0x0E40 && c <= 0x0E44; }

/* pode quebrar entre a e b (sem espaco no meio)? */
static int lb_can(uint32_t a, uint32_t b)
{
    LbClass x = lb_class(a), y = lb_class(b);
    if (y == LB_SP) return 0;
    if (x == LB_SP)   /* LB13: estes ficam com o que veio antes mesmo depois de um espaco (pontuacao francesa) */
        return !(b == '!' || b == '?' || b == ':' || b == ';' || b == '.' || b == ',' || b == ')' || b == ']' || b == 0x00BB) && y != LB_NS;
    if (x == LB_QU || y == LB_QU)   /* aspas chinesas: quebra so do lado de fora */
        return (x == LB_ID && (b == 0x201C || b == 0x2018)) || (y == LB_ID && (a == 0x201D || a == 0x2019));
    if (y == LB_NS || x == LB_OP) return 0;
    if (x == LB_AL && (a == '(' || a == '[' || a == '"' || a == 0x00AB)) return 0;
    if (y == LB_AL && (b == ')' || b == ']' || b == '"' || b == ',' || b == '.' || b == '!' || b == '?' || b == ':' || b == ';' ||
                       b == '%' || b == 0x00BB)) return 0;
    if (x == LB_B2 || y == LB_B2) return x != y;
    if (x == LB_HY) return y != LB_HY && !(b >= '0' && b <= '9');
    if (y == LB_HY) return 0;
    if (x == LB_TH && y == LB_TH) return !thai_mark(b) && !thai_lead(a);   /* APROXIMACAO: por silaba escrita; a ICU usa dicionario */
    if (x == LB_AL && y == LB_OP) return 0;
    return x == LB_ID || y == LB_ID || x == LB_NS || y == LB_OP;
}

/* ---- palavras tailandesas: lista ordenada (uma por linha) gerada pela ICU sobre os textos do jogo */
static char        *g_words;
static const char **g_idx;
static int          g_nwords;

void pk_lb_set_thai_words(char *words)
{
    free(g_words);
    free(g_idx);
    g_words = NULL;
    g_idx = NULL;
    g_nwords = 0;
    if (!words) return;
    int n = 0;
    for (const char *c = words; *c; c++) n += *c == '\n';
    g_idx = (const char **)malloc(sizeof(*g_idx) * (size_t)(n + 1));
    if (!g_idx) { free(words); return; }
    for (char *c = words; *c;) {
        char *e = strchr(c, '\n');
        if (e) *e = 0;
        if (*c) g_idx[g_nwords++] = c;
        if (!e) break;
        c = e + 1;
    }
    g_words = words;
}

/* maior palavra da lista que comeca em s (bytes), sem cortar um sinal combinado; 0 = nenhuma */
static size_t thai_word(const char *s)
{
    size_t best = 0;
    int lo = 0, hi = g_nwords;
    for (size_t n = 3; lo < hi; n += 3) {   /* tailandes = 3 bytes em UTF-8 */
        const uint8_t *p = (const uint8_t *)s + n - 3;
        if (p[0] != 0xE0 || (p[1] != 0xB8 && p[1] != 0xB9) || !p[2]) break;
        /* estreita [lo, hi) para as palavras com este prefixo */
        int a = lo, b = hi;
        while (a < b) { int m = (a + b) / 2; if (strncmp(g_idx[m], s, n) < 0) a = m + 1; else b = m; }
        lo = a;
        b = hi;
        while (a < b) { int m = (a + b) / 2; if (strncmp(g_idx[m], s, n) <= 0) a = m + 1; else b = m; }
        hi = a;
        if (lo < hi && strlen(g_idx[lo]) == n) {
            const char *q = s + n;
            if (!*q || !thai_mark(pk_utf8_next(&q))) best = n;
        }
    }
    return best;
}

size_t pk_lb_segment(const char *s, size_t *vis)
{
    const char *p = s, *v = s;
    uint32_t a = 0, vis_c = 0;   /* vis_c = ultimo caractere que nao e espaco */
    while (*p) {
        const char *q = p;
        uint32_t c = pk_utf8_next(&q);
        LbClass k = lb_class(c);
        if (a && lb_can(a, c) && vis_c != 0x00AB) break;
        if (k != LB_SP) vis_c = c;
        if (k == LB_TH && (!a || lb_class(a) != LB_TH)) {
            size_t n = thai_word(p);
            if (n) {
                q = p + n;
                for (const char *t = p; t < q;) c = pk_utf8_next(&t);
                v = p = q;
                a = c;
                const char *t = p;
                if (*p && lb_class(pk_utf8_next(&t)) == LB_TH) break;
                continue;
            }
        }
        if (k != LB_SP) v = q;
        a = c;
        p = q;
    }
    *vis = (size_t)(v - s);
    return (size_t)(p - s);
}
