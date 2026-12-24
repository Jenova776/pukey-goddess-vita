#ifndef PK_UIFONTS_H
#define PK_UIFONTS_H

/* Faces das familias da UI (Font_Main, Font_Heading) para o idioma escolhido (sem GL).
 * Basicas: Oswald / NotoSerif-Black + simbolos. ja, zh-Hans, zh-Hant, ko e th usam subconjuntos feitos por
 * tools/convert_fonts_lang.py (<conv>/Lang/<cultura>.txt), carregados so com o idioma; cada um so tem os caracteres que a
 * regra do CompositeFont da UE tira da face padrao, por isso vem antes dela na procura. */

#include "pk_font.h"
#include "pk_glyph.h"

#define PK_UIFONTS_LANG 10   /* faces por idioma */

typedef struct {
    char       conv[128];
    PkFont     f_main, f_head, f_scsym, f_sym;
    PkFont     lang[PK_UIFONTS_LANG];
    char       lang_role[PK_UIFONTS_LANG];   /* 'm' ou 'h' */
    int        nlang;
    char       culture[16];                  /* manifesto carregado ("names" = so os nomes dos idiomas) */
    PkUiFamily main, head;
} PkUiFonts;

/* 0 = ao menos o Oswald carregou. pak pode ser NULL. */
int  pk_uifonts_init(PkUiFonts *u, const char *pak, const char *conv_dir);
/* Idioma que so o Oswald/NotoSerif cobrem, ou que tem o manifesto do conversor. */
int  pk_uifonts_available(const PkUiFonts *u, const char *culture);
/* Troca as faces do idioma; 1 = mudou (o chamador avisa pk_ui_fonts_changed), 0 = ja eram essas. */
int  pk_uifonts_set_lang(PkUiFonts *u, const char *culture);
void pk_uifonts_free(PkUiFonts *u);

#endif /* PK_UIFONTS_H */
