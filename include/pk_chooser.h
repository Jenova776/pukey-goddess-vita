#ifndef PK_CHOOSER_H
#define PK_CHOOSER_H
/* ChooserTable (plugin Chooser da UE 5.6), ex. CT_MovieSource_Fam_V3: tag + estado do jogo -> DataAsset.
 * Pacote: um export ChooserTable por tabela (a raiz + as aninhadas, com RootChooser). Cada tabela:
 *   CookedResults = TArray<InstancedStruct> (AssetChooser {Asset obj} | SoftAssetChooser {Asset soft} |
 *                   NestedChooser {Chooser export}); FallbackResult = InstancedStruct (so a raiz);
 *   ColumnsStructs = TArray<InstancedStruct> de colunas, cada uma com InputValue = InstancedStruct
 *                   {Binding = ChooserPropertyBinding {PropertyBindingChain TArray<FName>, ContextIndex}} e
 *                   RowValues por linha: GameplayTagColumn (TArray<GameplayTagContainer>, TagMatchType 0 Any/1 All,
 *                   TagMatchDirection, bMatchExact, bInvertMatchingLogic), FloatRangeColumn (ChooserFloatRangeRowData
 *                   {Min, Max, bNoMin, bNoMax}), BoolColumn (RowValuesWithAny: TArray<enum> serializado como FName
 *                   EBoolColumnCellValue::MatchAny/MatchFalse/MatchTrue), OutputFloatColumn (TArray<double>; nao filtra).
 * Avaliacao: as colunas filtram as linhas; a 1a linha que passa da o resultado (aninhada = avalia a sub-tabela; se ela
 * nao der nada segue para a proxima linha); nenhuma -> FallbackResult. Python: tools/chooser_inspect.py. Sem GL. */
#include <stdint.h>
#include "pk_iostore.h"
#include "pk_uprops.h"

enum { PKCH_COL_TAG = 0, PKCH_COL_FLOAT_RANGE, PKCH_COL_BOOL, PKCH_COL_OUT_FLOAT, PKCH_COL_OTHER };

typedef struct {
    uint8_t  type;
    uint8_t  match_all, dir, exact, invert;   /* GameplayTagColumn */
    int8_t   ctx;                             /* ContextIndex */
    char     prop[40];                        /* ultimo nome da PropertyBindingChain ("" = o proprio contexto) */
    int      nrows;
    float   *fmin, *fmax;                     /* faixa (bNoMin/bNoMax -> -inf/+inf) */
    uint8_t *bval;                            /* bool: 0 qualquer, 1 falso, 2 verdadeiro */
    double  *out;                             /* OutputFloatColumn */
    char   **tags;                            /* tag: linhas com as tags separadas por '\n' */
} PkChooserCol;

typedef struct {
    char path[160];    /* '/Game/...' do asset ("" se aninhada ou vazio) */
    int  nested;       /* indice da tabela aninhada ou -1 */
} PkChooserRes;

typedef struct {
    char          name[48];
    PkChooserRes  fallback;
    int           nres, ncols;
    PkChooserRes *res;
    PkChooserCol *cols;
} PkChooserTable;

typedef struct {
    PkChooserTable *t;
    int             nt;
    char            path[160];
} PkChooser;

/* Contexto da avaliacao: tag de entrada (ContextIndex 0 no CT da Fam) e propriedades numericas pelo nome
 * (AlcoholCurrent, CurrentGameLevel, bIsMultipleOfTenRound...). 'set' recebe as OutputFloatColumn (ex. CurrentPhase). */
typedef struct {
    const char *tag;
    void       *user;
    int  (*get)(void *user, int ctx, const char *prop, double *out);   /* 0 = achou */
    void (*set)(void *user, int ctx, const char *prop, double v);
} PkChooserCtx;

int  pk_chooser_load(PkChooser *c, const PkSchema *s, PkIoStore *ios, const char *game_path);
void pk_chooser_free(PkChooser *c);
/* Avalia a tabela raiz (0). Retorna o caminho '/Game/...' do asset escolhido ou NULL. */
const char *pk_chooser_eval(const PkChooser *c, const PkChooserCtx *ctx);

#endif /* PK_CHOOSER_H */
