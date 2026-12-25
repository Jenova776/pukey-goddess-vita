#ifndef PK_OVERLAY_H
#define PK_OVERLAY_H

/* Camada de imagens e textos avulsos dos scripts, por cima dos quadrinhos (sem GL; lista de desenho em ov->ws).
 *  - ShowComicImageOverlay 0x144d852b0 / 0x144d97ac0: imagem centrada em Center %, altura Height %, some no EndComic;
 *  - ShowGlowImage 0x144d86c60 / 0x144e588b0: ate 8 imagens. APROXIMACAO: o brilho do material e um halo (copia 6% maior na
 *    cor GlowColor) com opacidade em cosseno no periodo PulseSeconds;
 *  - ShowDeathCall 0x144d85c10 / 0x144e557d0: texto com fade, escala 1 -> Scale em ScaleSeconds, faixa BandHeight %.
 *    APROXIMACAO: a escala muda o tamanho da letra em vez de esticar o desenho;
 *  - Play/StopFullscreenFlipbook 0x144d809c0 / 0x144d8c290: PaperFlipbook centrado, altura Height %;
 *  - PlayStaffRoll 0x144d82ad0 (BCS_StaffRollWidget 0x144e84b10): linhas do RowsTable em 3 colunas; ctor do DA 0x144d312d7:
 *    ColumnGap 60, StartDelay 1, EndHold 2, SkipBGMFade 1; rola ate a ultima linha ficar no centro em TargetDurationSeconds;
 *  - Show/HideOverkillBonus (WB_OverkillBonus, ctor 0x144d0f480, tick 0x144e76130): entra em 0,15 s de -120 px, sai em
 *    0,2 s; faixa 430x34 em (36,290), fonte Font_Heading 20. */

#include "pk_glass.h"
#include "pk_widget.h"

#define PK_OV_DRAWS 64
enum { PK_OV_IMAGE = 0, PK_OV_GLOW, PK_OV_DEATH = 9, PK_OV_FLIP, PK_OV_ROLL, PK_OV_KILL, PK_OV_ITEMS };

typedef struct {
    uint8_t on, closing;
    char    path[160];
    char    text[96];
    float   cx, cy, h, angle, asp;     /* % da tela; asp = largura/altura */
    float   fade_in, fade_out, a, a0, t, out_t, opacity;
    float   scale, scale_s, pulse;
    uint8_t rgb[4], band_rgb[4], band;
    float   band_h;
} PkOvItem;

typedef struct { char col[3][72]; uint8_t style, blank; float y; } PkRollRow;

typedef struct {
    PkWidgetSys ws;                    /* so draws/ndraws */
    PkWDraw     d[PK_OV_DRAWS];
    PkSchema   *s;
    PkIoStore  *ios;
    const PkText *txt;
    PkWHost     host;
    PkOvItem    it[PK_OV_ITEMS];
    PkFlipbook  fb;
    int         loop, autoclose;       /* autoclose: some sozinho no fim (PlayFamTrickCutIn nao espera) */
    /* ShowNoise 0x144d8a090 / 0x144e58bf0 */
    uint8_t    *nz;
    uint32_t    nz_gen;
    float       nz_a, nz_from, nz_to, nz_t, nz_dur, nz_fps, nz_acc;
    PkRollRow  *rows;
    int         nrows;
    float       roll_len, roll_dur, roll_end, roll_h;   /* roll_h = altura de todas as linhas */
} PkOverlay;

PkOverlay *pk_overlay_new(PkSchema *s, PkIoStore *ios, const PkText *txt, const PkWHost *host);
void pk_overlay_free(PkOverlay *o);
/* slot = PK_OV_IMAGE ou PK_OV_GLOW (procura vaga) */
int  pk_overlay_image(PkOverlay *o, int slot, const char *path, float cx, float cy, float h, float angle, float fade, float pulse);
int  pk_overlay_death(PkOverlay *o, const char *text, const uint8_t rgba[4], float size, float fade, float scale, float scale_s,
                      int band, const uint8_t band_rgba[4], float band_h);
int  pk_overlay_flipbook(PkOverlay *o, const char *path, int loop, float opacity, float fin, float fout, float h);
int  pk_overlay_roll(PkOverlay *o, const char *path, float fade);
/* creditos do titulo: desenha so a rolagem, sem fundo, na area (x, y, w, h) a partir de pos; barra vertical em bar_x, k = 0..1 */
void pk_overlay_roll_view(PkOverlay *o, const float area[4], float pos, float bar_x, float bar_y, float bar_h, float k);
int  pk_overlay_overkill(PkOverlay *o, const char *text);
/* chuvisco de TV: L8 320x180 refeito 'fps' vezes por segundo (0x144e57840), tela toda, sem filtro; opacidade 0 = apaga */
void pk_overlay_noise(PkOverlay *o, float opacity, float fps, float fade);
/* fade < 0 = o do proprio item */
void pk_overlay_hide(PkOverlay *o, int slot, float fade);
void pk_overlay_hide_glow(PkOverlay *o, float fade);
int  pk_overlay_ended(const PkOverlay *o, int slot);    /* 1 = sumiu ou terminou de tocar */
int  pk_overlay_shown(const PkOverlay *o, int slot);    /* 1 = fade de entrada completo */
void pk_overlay_update(PkOverlay *o, float dt);

#endif /* PK_OVERLAY_H */
