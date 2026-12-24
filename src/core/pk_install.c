#include "pk_install.h"

#include <stdio.h>
#include <string.h>

#include "pk_bmfont.h"
#include "pk_file.h"

#define SHACC "ur0:data/libshacccg.suprx"

/* Ver.1.0.2 do Steam, a unica com que os formatos e o schema.bin foram conferidos */
static const struct { const char *name; int64_t size; } k_paks[] = {
    { "PUKEY_GODDESS_SHOT_TRICK-Windows.pak", 592471391 },
    { "PUKEY_GODDESS_SHOT_TRICK-Windows.ucas", 390163568 },
    { "PUKEY_GODDESS_SHOT_TRICK-Windows.utoc", 849459 },
    { "global.ucas", 3485872 },
    { "global.utoc", 842 },
};
/* conv/: schema.bin e obrigatorio; das pastas confere amostras (a do meio com '+' so existe na conversao atual) */
static const struct { const char *path, *show; int hard; } k_conv[] = {
    { "conv/schema.bin", "conv/schema.bin", 1 },
    { "conv/Movie/Event/T_PRERENDER_TITLE.mp4", "conv/Movie/Event", 0 },
    { "conv/Movie/Fam/T_FAM_STANDBY_A_TYPEC_07.mp4", "conv/Movie/Fam", 0 },
    { "conv/Movie/Logo/T_PRERENDER_OP_EN.mp4", "conv/Movie/Logo", 0 },
    { "conv/Tex/Bacchus/Art/UI/Common/Number/N2_0_Number_blackborder.pktx", "conv/Tex", 0 },
};
static const char *const k_opt[] = { "light.bin", "collide.bin", "worldtex.bin", "texlz.bin", "uimask.bin", "vis.bin", "Font/Lang/ja.txt" };

#ifdef __vita__
#include <psp2/io/stat.h>
/* 0 = existe, 1 = nao existe, < 0 = outro erro do cartao */
static int probe(const char *path, int64_t *size, unsigned *err)
{
    SceIoStat st;
    memset(&st, 0, sizeof(st));
    int r = sceIoGetstat(path, &st);
    *size = r >= 0 ? (int64_t)st.st_size : 0;
    *err = (unsigned)r;
    return r >= 0 ? 0 : (unsigned)r == 0x80010002u || (unsigned)r == 0x80010014u || (unsigned)r == 0x80010013u ? 1 : -1;   /* ENOENT, ENOTDIR, ENODEV */
}
#else
static int probe(const char *path, int64_t *size, unsigned *err)
{
    PkFile *f = pk_file_open(path);
    *err = 0;
    *size = f ? pk_file_size(f) : 0;
    if (!f) return 1;
    pk_file_close(f);
    return 0;
}
#endif

static int faked(const char *path, const char *fake)
{
    char w[96];
    while (fake && *fake) {
        size_t n = strcspn(fake, " \r\n");
        if (n && n < sizeof(w)) {
            memcpy(w, fake, n);
            w[n] = 0;
            if (strstr(path, w)) return 1;
        }
        fake += n;
        fake += strspn(fake, " \r\n");
    }
    return 0;
}

static PkInstItem *add(PkInstall *in, const char *path, int kind, int hard, int group)
{
    in->groups |= group;
    if (hard) in->hard = 1;
    for (const char *s = path; *s; s++) in->sig = (in->sig ^ (uint8_t)*s) * 16777619u;
    if (in->n >= PK_INST_MAX) return NULL;
    PkInstItem *i = &in->it[in->n++];
    memset(i, 0, sizeof(*i));
    snprintf(i->path, sizeof(i->path), "%s", path);
    i->kind = kind;
    i->hard = hard;
    return i;
}

void pk_install_add(PkInstall *in, const char *path, int kind, int hard, int group) { add(in, path, kind, hard, group); }

static void check_one(PkInstall *in, const char *path, const char *show, int64_t want, int hard, int group, const char *fake)
{
    int64_t have;
    unsigned err;
    int r = faked(path, fake) ? 1 : probe(path, &have, &err);
    PkInstItem *i = NULL;
    if (r == 1) i = add(in, show, PK_INST_MISSING, hard, group);
    else if (r < 0) { if ((i = add(in, show, PK_INST_IOERR, hard, group))) i->err = err; }
    else if (have == 0 || (want && have != want)) {
        if ((i = add(in, show, PK_INST_SIZE, hard && have == 0, group))) { i->have = have; i->want = want; }
        in->sig = (in->sig ^ (uint32_t)have) * 16777619u;
    }
}

void pk_install_check(PkInstall *in, const char *dir, const char *fake)
{
    char p[256], show[160];
    memset(in, 0, sizeof(*in));
    in->sig = 2166136261u;
    for (unsigned i = 0; i < sizeof(k_paks) / sizeof(k_paks[0]); i++) {
        snprintf(p, sizeof(p), "%s/Paks/%s", dir, k_paks[i].name);
        snprintf(show, sizeof(show), "%s/Paks/%s", dir, k_paks[i].name);
        check_one(in, p, show, k_paks[i].size, 1, PK_INST_PAKS, fake);
    }
    int64_t lz = 0;
    unsigned lz_err;
    snprintf(p, sizeof(p), "%s/conv/texlz.bin", dir);
    if (faked(p, fake) || probe(p, &lz, &lz_err) != 0) lz = 0;
    for (unsigned i = 0; i < sizeof(k_conv) / sizeof(k_conv[0]); i++) {
        if (lz && !strncmp(k_conv[i].path, "conv/Tex/", 9)) continue;   /* o texlz.bin ja traz todas (pk_texlz.h) */
        snprintf(p, sizeof(p), "%s/%s", dir, k_conv[i].path);
        snprintf(show, sizeof(show), "%s/%s", dir, k_conv[i].show);
        check_one(in, p, show, 0, k_conv[i].hard, PK_INST_CONV, fake);
    }
    for (unsigned i = 0; i < sizeof(k_opt) / sizeof(k_opt[0]); i++) {
        int64_t have;
        unsigned err;
        snprintf(p, sizeof(p), "%s/conv/%s", dir, k_opt[i]);
        if (!faked(p, fake) && probe(p, &have, &err) == 0 && have) continue;
        size_t n = strlen(in->optional);
        snprintf(in->optional + n, sizeof(in->optional) - n, " %s", k_opt[i]);
    }
#ifdef __vita__
    /* os 2 lugares em que o vitaGL/vitashark procuram. Outro erro (permissao) nao impede: o vitaGL tenta */
    int64_t have;
    unsigned err;
    if (faked(SHACC, fake) || (probe(SHACC, &have, &err) == 1 && probe("ur0:data/external/libshacccg.suprx", &have, &err) == 1))
        add(in, SHACC, PK_INST_MISSING, 1, PK_INST_SHACC);
#else
    if (faked(SHACC, fake)) add(in, SHACC, PK_INST_MISSING, 1, PK_INST_SHACC);
#endif
}

#define W 960
#define H 544

void pk_install_draw(const PkInstall *in, uint32_t *fb, int stride)
{
    const uint32_t white = 0xFFFFFFFFu, gray = 0xFFB8B8B8u, pink = 0xFFA060FFu, yellow = 0xFF60D8FFu;
    char b[260];
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++) fb[y * stride + x] = 0xFF201418u;
    pk_bmfont_draw(fb, stride, W, H, 24, 8, 3, pink, in->hard ? "Instalação incompleta / Incomplete install" : "Aviso de instalação / Install warning");
    int y = 50;
    int max = in->groups & PK_INST_PAKS && in->groups & (PK_INST_CONV | PK_INST_SHACC) ? 7 : 9, shown = in->n > max ? max - 1 : in->n;
    for (int i = 0; i < shown; i++) {
        const PkInstItem *t = &in->it[i];
        if (t->kind == PK_INST_MISSING) snprintf(b, sizeof(b), "falta / missing");
        else if (t->kind == PK_INST_IOERR) snprintf(b, sizeof(b), "erro de leitura / read error 0x%08X", t->err);
        else if (t->kind == PK_INST_BAD) snprintf(b, sizeof(b), "inválido ou estragado / invalid or damaged");
        else if (!t->want) snprintf(b, sizeof(b), "vazio / empty");
        else snprintf(b, sizeof(b), "%lld bytes, esperado / expected %lld", (long long)t->have, (long long)t->want);
        pk_bmfont_draw(fb, stride, W, H, 24, y, 2, white, t->path);
        if (t->kind == PK_INST_MISSING && strlen(t->path) < 60) { pk_bmfont_draw(fb, stride, W, H, 24 + ((int)strlen(t->path) + 2) * 12, y, 2, yellow, b); y += 24; }
        else { pk_bmfont_draw(fb, stride, W, H, 48, y + 20, 2, yellow, b); y += 46; }
        if (y > 300) { shown = i + 1; break; }
    }
    if (in->n > shown) {
        snprintf(b, sizeof(b), "... e mais %d (lista em log.txt) / and %d more (see log.txt)", in->n - shown, in->n - shown);
        pk_bmfont_draw(fb, stride, W, H, 24, y, 2, gray, b);
        y += 24;
    }
    for (int en = 0; en < 2; en++) {
        y += 10;
        uint32_t c = en ? gray : white;
        if (in->groups & PK_INST_PAKS)
            y = pk_bmfont_wrap(fb, stride, W, H, 24, y, W - 48, 2, c, en ? "EN: copy the 5 files of the game's Content/Paks folder (Steam, Ver.1.0.2) to ux0:data/pukey/Paks."
                                                                         : "PT: copie os 5 arquivos da pasta Content/Paks do jogo (Steam, Ver.1.0.2) para ux0:data/pukey/Paks.");
        if (in->groups & PK_INST_CONV)
            y = pk_bmfont_wrap(fb, stride, W, H, 24, y, W - 48, 2, c, en ? "EN: copy everything the PC converter made to ux0:data/pukey/conv."
                                                                         : "PT: copie tudo o que o conversor do PC gerou para ux0:data/pukey/conv.");
        if (in->groups & PK_INST_SHACC)
            y = pk_bmfont_wrap(fb, stride, W, H, 24, y, W - 48, 2, c, en ? "EN: libshacccg.suprx (shader compiler) is not installed: put it in ur0:data (the ShaRKBR33D app does it)."
                                                                         : "PT: falta instalar o libshacccg.suprx (compilador de shaders): coloque em ur0:data (o app ShaRKBR33D faz isso).");
    }
    pk_bmfont_draw(fb, stride, W, H, 24, H - 32, 2, pink, in->hard ? "O / X: sair / exit" : "X: continuar assim mesmo / continue anyway      O: sair / exit");
}
