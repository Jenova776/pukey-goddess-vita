#ifndef PK_WIDGET_H
#define PK_WIDGET_H

/* UMG (WidgetBlueprint WB_*) sem GL: monta a arvore de widgets a partir dos pacotes cozidos, resolve as propriedades
 * pela cadeia de arquetipos (o export so guarda o delta do template: CDO do BP ou da classe nativa, recursivo
 * dentro de structs), faz o layout como o Slate (desired size + arrange) num espaco de 1920x1080 e gera uma lista
 * de comandos de desenho. O host (pk_ui no Vita, umap_test no PC) mede texto e executa os comandos.
 * Formato e conferencia: tools/widget_tree.py, tools/bpschema.py. */

#include <stdint.h>

#include "pk_iostore.h"
#include "pk_text.h"
#include "pk_uprops.h"
#include "pk_zen.h"

#define PK_W_LAYOUT_W 1920.0f
#define PK_W_LAYOUT_H 1080.0f

enum {
    PKW_UNKNOWN = 0, PKW_CANVAS, PKW_OVERLAY, PKW_VBOX, PKW_HBOX, PKW_SIZEBOX, PKW_BUTTON, PKW_BORDER, PKW_IMAGE,
    PKW_TEXT, PKW_SWITCHER, PKW_USER, PKW_SPACER, PKW_SCALEBOX, PKW_CONTENT /* conteudo unico sem efeito (Blur...) */,
    PKW_PROGRESS, PKW_SLIDER, PKW_UGRID /* UniformGridPanel */
};

/* recurso de um brush */
enum { PKW_RES_NONE = 0, PKW_RES_TEXTURE, PKW_RES_MEDIA, PKW_RES_OTHER };

typedef struct {
    const char *res;            /* /Game/... do pacote do ResourceObject (ou NULL) */
    uint8_t     res_kind;       /* PKW_RES_* */
    uint8_t     draw_as;        /* ESlateBrushDrawType: 0 nada, 1 Box, 2 Border, 3 Image, 4 RoundedBox */
    float       size[2];        /* ImageSize */
    float       tint[4];        /* TintColor (linear) */
    float       margin[4];      /* Margin (fracao da imagem) */
    float       uv[4];          /* regiao da textura (u0,v0,u1,v1); PaperSprite = sub-retangulo */
    uint8_t     has_uv;
} PkWBrush;

typedef struct PkWNode {
    uint8_t  kind, vis;         /* ESlateVisibility: 0 Visible 1 Collapsed 2 Hidden 3/4 HitTestInvisible */
    char     name[64];
    const char *cls;            /* nome da classe (nativa ou "BP:...") */
    /* slot */
    float    off[4], anc[4], align[2];
    uint8_t  autosize, ha, va, size_rule;
    int      zorder;
    uint8_t  grid_row, grid_col;   /* UniformGridSlot */
    float    pad[4], size_val;
    /* render */
    float    rt_t[2], rt_s[2], rt_pivot[2], opacity, rt_angle, rt_shear[2];
    const uint8_t *burn_px;     /* Image queimando (pk_cardburn.h) */
    float    burn[3];
    /* conteudo */
    PkWBrush brush;             /* Image / Border */
    float    color[4];          /* Image/TextBlock ColorAndOpacity, Border BrushColor */
    const char *text, *font;    /* TextBlock: UTF-8, pacote da fonte */
    char    *tbuf;              /* texto trocado por codigo (reusado: o HUD e as falas trocam o tempo todo) */
    int      tcap;
    float    skew, glow, glow_col[4];   /* Font.SkewAmount; halo do MI_FontGlow_Outline (largura, cor linear) */
    float    font_size, shadow[2], shadow_col[4];
    float    letter;            /* Font.LetterSpacing (1/1000 em), ver pk_widget_letter */
    uint8_t  justify, fit;      /* ETextJustify 0 esq 1 centro 2 dir; fit = BCS_FitTextBlock (bFitToBox) */
    uint8_t  fit_va;            /* FitVerticalAlignment (padrao 2 = centro) */
    float    fit_nowrap, fit_min;   /* NoWrapMinScale, MinScale */
    uint32_t fit_key;           /* resultado guardado do ajuste */
    float    fit_box[3], fit_sz, fit_wrap;
    float    tmargin[4];        /* TextBlock: Margin */
    uint8_t  autowrap;          /* AutoWrapText: quebra por palavras na largura alocada */
    float    line_pct;          /* LineHeightPercentage */
    float    wrap_w;            /* largura de quebra (do arrange anterior) */
    float    wrap_at;           /* WrapTextAt (0 = nao) */
    float    wo, ho, minw, minh, maxw, maxh;     /* SizeBox (<0 = sem override) */
    PkWBrush bstyle[4];         /* Button: Normal, Hovered, Pressed, Disabled */
    float    bpad[4];           /* Button: NormalPadding do estilo */
    int      active;            /* WidgetSwitcher */
    uint8_t  stretch;           /* ScaleBox EStretch */
    float    user_scale;
    uint8_t  hovered;           /* foco/navegacao (definido pelo jogo): Button usa Hovered, texto hover_col */
    uint8_t  has_hover_col;
    float    hover_col[4];
    uint8_t  disabled;          /* bIsEnabled = false (ou definido pelo jogo): Button usa Disabled */
    float    disabled_fg[4];    /* Button: DisabledForeground do estilo (multiplica o texto do conteudo) */
    struct PkWNode **kids;
    int      nkids;
    float    percent;           /* ProgressBar: Percent (bstyle[0] fundo, bstyle[1] preenchimento, hover_col = cor);
                                 * Slider: valor normalizado 0..1 (color = SliderBarColor, hover_col = SliderHandleColor) */
    uint8_t  fill_type;         /* ProgressBar: BarFillType (0 LeftToRight) */
    float    blur;              /* BackgroundBlur: BlurStrength */
    float    dw, dh;            /* desired size */
    float    ax, ay, aw, ah;    /* retangulo final na tela (espaco 1920x1080, com transformacoes); aw=0 nao desenhado */
} PkWNode;

typedef struct {
    uint8_t     kind;           /* 0 brush/retangulo, 1 texto */
    uint8_t     res_kind, draw_as, justify;
    float       x, y, w, h;     /* no layout 1920x1080 (ja com render transform) */
    float       img[2];         /* tamanho da imagem do brush no layout (fatias de Box/Border) */
    float       margin[4];
    float       uv[4];          /* regiao da textura (0,0,1,1 = inteira) */
    uint8_t     rgba[4];        /* sRGB */
    const char *res;
    const char *text, *font;
    float       size_pt;        /* texto: tamanho da fonte (pontos UE) ja com escala */
    float       baseline;       /* texto: linha de base a partir do topo (layout) */
    float       ls;             /* texto: espaco a mais entre as letras (layout, ja com escala) */
    float       shadow[2];
    uint8_t     shadow_rgba[4];
    float       glow;           /* texto: halo em volta (0 = sem) */
    uint8_t     glow_rgba[4];
    uint8_t     has_rot;        /* RenderTransform.Angle/Shear, no layout 1920x1080: 1 = rotacao pura (rot[0..3] = c, s, tx, ty);
                                 * 2 = geral: x' = rot0 x + rot4 y + rot2; y' = rot1 x + rot5 y + rot3 */
    float       rot[6];
    const uint8_t *px;          /* imagem gerada: L8 px_w x px_h (ruido) ou, com burn_on, o padrao RGBA do pk_cardburn.h */
    short       px_w, px_h;
    uint32_t    px_gen;         /* mudou = reenvia */
    uint8_t     burn_on;
    float       burn[3];        /* Dissolve, Preheat, fase */
    uint8_t     native;         /* texto: 1 = tamanho da fonte sem escala (rasteriza no tamanho exato na hora) */
} PkWDraw;

typedef struct {
    void *user;
    /* mede uma linha de texto: largura, altura de linha e linha de base (do topo), em unidades do layout 1080p,
     * para uma fonte de 'size_pt' pontos UE (px = pt*96/72) */
    void (*measure)(void *user, const char *font_pkg, float size_pt, const char *utf8, float *w, float *line_h,
                    float *baseline);
} PkWHost;

/* espaco entre letras do Slate (0x14163a305..0x14163a31b): trunc(LetterSpacing * Size * 0,001), somado ao avanco da letra anterior */
float pk_widget_letter(float spacing, float size_pt);
/* letras de uma linha (UTF-8), para somar pk_widget_letter * (letras - 1) a largura medida */
int   pk_widget_letters(const char *s);

#define PKW_MAX_PKGS 64

typedef struct {
    char         path[160];
    uint8_t     *data;
    size_t       size;
    PkZenPackage z;
    int          ok, partial;   /* partial = so o comeco (textura) */
} PkWPkg;

typedef struct {
    PkSchema    *s;
    PkIoStore   *ios;
    const PkText *text;
    PkWHost      host;
    PkWPkg       pkgs[PKW_MAX_PKGS];
    int          npkgs;
    void       **blocks;        /* strings e nos a liberar */
    int          nblocks, blocks_cap;
    PkWNode     *root;
    PkWDraw     *draws;
    int          ndraws, draws_cap;
    int          nnodes, nunimpl;
    int          root_pkg;      /* indice em pkgs do WidgetBlueprint raiz */
    char        *lines;         /* linhas de texto do ultimo layout (draws[].text aponta para ca) */
    size_t       lines_cap, lines_used;
    float        blur;          /* maior BlurStrength visivel no ultimo layout (bApplyAlphaToBlur: x opacidade) */
    int          wrap_changed;  /* layout: largura de quebra mudou -> refaz */
    float       lay_w, lay_h;   /* tamanho do ultimo layout (o placar usa 512x512) */
} PkWidgetSys;

/* Animacao UMG (WidgetAnimation -> MovieScene -> trilhas): curvas do Sequencer avaliadas em segundos */
enum { PKW_AT_OPACITY = 0, PKW_AT_TX, PKW_AT_TY, PKW_AT_ANGLE, PKW_AT_SX, PKW_AT_SY, PKW_AT_SHX, PKW_AT_SHY, PKW_AT_VIS, PKW_AT_BLUR };

typedef struct {
    PkWNode *node;
    uint8_t  target;            /* PKW_AT_* */
    uint8_t  pre, post;         /* ERichCurveExtrapolation (4 = Constant) */
    int      n;
    float    tick;              /* TickResolution (ticks por segundo) */
    int32_t  t[16];             /* tempos em ticks */
    float    v[16], at[16], lt[16];
    uint8_t  interp[16];        /* 0 linear, 1 constante, 2 cubica */
} PkWChan;

#define PKW_MAX_CHANNELS 64

typedef struct {
    char    name[64];
    float   length;             /* segundos (PlaybackRange) */
    int     nch;
    PkWChan ch[PKW_MAX_CHANNELS];
} PkWAnim;

/* Carrega a animacao 'name' (ex. "Start") do WidgetBlueprint raiz. 0 ou <0. */
int  pk_widget_anim_load(PkWidgetSys *ws, const char *name, PkWAnim *a);
/* Idem, de outro WidgetBlueprint '/Game/...' (classe de um sub-widget), ligando os nomes dentro de 'scope'. */
int  pk_widget_anim_load_in(PkWidgetSys *ws, const char *game_path, PkWNode *scope, const char *name, PkWAnim *a);
/* Aplica o estado da animacao no tempo t (s) aos widgets; depois chame pk_widget_layout. */
void pk_widget_anim_apply(const PkWAnim *a, float t);

/* Cria uma instancia da classe WidgetBlueprint 'game_path' (CDO + arvore da classe) como no CreateWidget, sem
 * anexar. NULL se falhar. */
PkWNode *pk_widget_instantiate(PkWidgetSys *ws, const char *game_path);
/* Anexa 'kid' ao painel 'parent' (slot com os valores padrao do tipo do painel; UniformGrid: linha/coluna). */
int  pk_widget_add_child(PkWidgetSys *ws, PkWNode *parent, PkWNode *kid, int row, int col);

int  pk_widget_init(PkWidgetSys *ws, PkSchema *s, PkIoStore *ios, const PkText *text, const PkWHost *host);
void pk_widget_free(PkWidgetSys *ws);

/* Instancia o WidgetBlueprint '/Game/...' (ex. /Game/Bacchus/Art/UI/Title/WB_Title) como raiz. 0 ou <0. */
/* monta e desmonta as telas uma vez: os pacotes ficam descomprimidos na memoria (3 MB no total) */
void pk_widget_precache(PkSchema *s, PkIoStore *ios, const PkText *text, const char *const *paths, int n);
int  pk_widget_load(PkWidgetSys *ws, const char *game_path);

/* Layout em w x h (layout da UE: 1920x1080) e gera ws->draws. */
void pk_widget_layout(PkWidgetSys *ws, float w, float h);

/* No pelo nome (busca em profundidade) ou NULL */
PkWNode *pk_widget_find(PkWidgetSys *ws, const char *name);
/* busca por nome a partir de um no (subarvore) */
PkWNode *pk_widget_find_in(PkWNode *n, const char *name);
/* ponto (espaco 1920x1080) dentro do retangulo desenhado do widget no ultimo layout */
int pk_widget_hit(PkWidgetSys *ws, const char *name, float x, float y);
/* troca o texto de um TextBlock (copia a string; o layout precisa ser refeito) */
void pk_widget_set_text(PkWidgetSys *ws, PkWNode *n, const char *utf8);
/* todos os textos da arvore de um idioma para outro (pk_text_translate) + layout; retorna quantos mudaram */
int  pk_widget_translate(PkWidgetSys *ws, const PkText *from, const PkText *to);
/* Image novo (como NewObject<UImage>: brush 32x32 Image branco), sem pai; anexar com pk_widget_add_child */
PkWNode *pk_widget_new_image(PkWidgetSys *ws, const char *name);
/* painel vazio criado por codigo: PKW_OVERLAY ou PKW_SIZEBOX (w/h < 0 = sem override) */
PkWNode *pk_widget_new_box(PkWidgetSys *ws, const char *name, int kind, float w, float h);
/* SetBrushFromTexture: recurso = textura '/Game/...' (copiada); w,h > 0 = bMatchSize (tamanho da textura) */
void pk_widget_set_brush_texture(PkWidgetSys *ws, PkWNode *n, const char *game_path, float w, float h);

#endif /* PK_WIDGET_H */
