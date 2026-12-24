#ifndef PK_DIRTY_H
#define PK_DIRTY_H

/* Redesenho parcial da cena guardada (sem GL): retangulos da tela onde algo mudou de um quadro para o outro. Pixels da cena,
 * y para cima (como o NDC e as texturas dos FBO). */
#define PK_DIRTY_MAX 4        /* retangulos entregues ao pk_post */
#define PK_DIRTY_RAW 96

typedef struct { short x0, y0, x1, y1; } PkRect;   /* x1, y1 fora; vazio = x0 >= x1 */

typedef struct {
    float  vp[16];            /* mundo -> clip, coluna maior */
    int    w, h;
    int    all;               /* algo nao pode ser limitado: tela inteira */
    int    n;
    PkRect r[PK_DIRTY_RAW];
} PkDirty;

void   pk_dirty_begin(PkDirty *d, const float vp[16], int w, int h);
/* retangulo dos pontos com 1 px de folga; ponto atras ou perto demais da camera = tela inteira */
PkRect pk_dirty_project(const PkDirty *d, const float (*p)[3], int n);
PkRect pk_dirty_union(PkRect a, PkRect b);
void   pk_dirty_add(PkDirty *d, PkRect r);
/* junta os que se sobrepoem ou sobram; bordas pares (metade da resolucao exata). Retorna quantos em out, 0 = nada mudou,
 * -1 = melhor a tela inteira */
int    pk_dirty_end(PkDirty *d, PkRect out[PK_DIRTY_MAX]);
int    pk_dirty_hit(const PkRect *a, int na, const PkRect *b, int nb, int grow);

/* parte do quadro 960x540 onde o clipe da Fam tem algo alem do verde (tools/fam_rect.py); fora da tabela = tudo */
void   pk_famrect(const char *path, float uv[4]);   /* u0, v0, u1, v1 com v para baixo */

#endif /* PK_DIRTY_H */
