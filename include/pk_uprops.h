#ifndef PK_UPROPS_H
#define PK_UPROPS_H

/* Propriedades nao versionadas (UE5) de exports de pacotes zen.
 * - Schema das classes/structs nativas: conv/schema.bin, gerado no PC a partir do executavel do jogo
 *   (tools/exe_reflect.py + tools/schema_pack.py).
 * - Nome das classes nativas: tabela ScriptObjects do global.utoc (hash FPackageObjectIndex -> nome).
 * Formato e regras em tools/uprops.py (referencia em Python, validada nos 21 mapas). */

#include <stddef.h>
#include <stdint.h>

#include "pk_iostore.h"
#include "pk_zen.h"

/* tipos (EPropertyGenFlags & 0x3F) */
enum {
    PKP_BYTE = 0, PKP_INT8, PKP_INT16, PKP_INT, PKP_INT64, PKP_UINT16, PKP_UINT32, PKP_UINT64, PKP_UNSIZED_INT,
    PKP_UNSIZED_UINT, PKP_FLOAT, PKP_DOUBLE, PKP_BOOL, PKP_SOFT_CLASS, PKP_WEAK_OBJECT, PKP_LAZY_OBJECT,
    PKP_SOFT_OBJECT, PKP_CLASS, PKP_OBJECT, PKP_INTERFACE, PKP_NAME, PKP_STR, PKP_ARRAY, PKP_MAP, PKP_SET,
    PKP_STRUCT, PKP_DELEGATE, PKP_INLINE_MULTICAST, PKP_SPARSE_MULTICAST, PKP_TEXT, PKP_ENUM, PKP_FIELD_PATH,
    PKP_LWC_REAL, PKP_OPTIONAL, PKP_VERSE_VALUE, PKP_UTF8_STR, PKP_ANSI_STR
};

typedef struct PkSProp {
    const char     *name;
    uint8_t         type, dim, nkids, underlying;
    int32_t         stype;     /* struct: indice do tipo */
    struct PkSProp *kids;      /* Array/Set/Optional: 1; Map: chave, valor */
} PkSProp;

typedef struct {
    const char *name;
    int32_t     super;
    uint8_t     kind;          /* 0 classe, 1 struct */
    uint8_t     binary;        /* struct com Serialize nativo conhecido (ver pk_uprops.c) */
    uint16_t    bsize;         /* tamanho fixo do binario */
    uint16_t    nprops;
    PkSProp    *props;
    uint32_t    nflat;         /* posicoes no indice do schema (com super e ArrayDim) */
} PkSType;

typedef struct {
    uint8_t  *file;
    char    **str;
    uint32_t  nstr;
    PkSType  *types;
    uint32_t  ntypes;
    PkSProp  *pool;
    int32_t  *hash;            /* tabela aberta nome -> tipo (classe e struct separados pelo kind) */
    uint32_t  hash_cap;
    /* ScriptObjects: hash ordenado -> nome curto */
    uint64_t *so_hash;
    char    **so_name;
    char     *so_pool;
    uint32_t  so_count;
    /* tipos registrados em tempo de execucao (classes Blueprint, pk_bpclass.c) */
    uint32_t  types_cap;
    void    **dyn;             /* blocos a liberar */
    uint32_t  ndyn, dyn_cap;
} PkSchema;

int  pk_schema_load(PkSchema *s, const char *schema_path, PkIoStore *global_ios);
void pk_schema_free(PkSchema *s);
int  pk_schema_find(const PkSchema *s, const char *name, int is_struct);
/* nome curto de uma classe nativa a partir do class_index do export (ou NULL) */
const char *pk_schema_script_name(const PkSchema *s, uint64_t global_index);
/* Registra um tipo novo (ex. classe Blueprint). 'props' (e os filhos) e 'name' passam a ser do schema: blocos de
 * memoria a liberar no pk_schema_free vao em pk_schema_own. Retorna o indice do tipo ou <0. */
int  pk_schema_add_type(PkSchema *s, const char *name, int kind, int super, PkSProp *props, int nprops);
void pk_schema_own(PkSchema *s, void *block);

typedef struct {
    const PkSProp *p;
    uint16_t       elem;
    uint8_t        zero;       /* valor zero (nao serializado) */
    const uint8_t *data;
    uint32_t       size;
} PkPropVal;

/* Le o bloco de propriedades de 'type' em [p, end). Retorna o ponteiro depois do bloco ou NULL (erro em *err). */
const uint8_t *pk_uprops_read(const PkSchema *s, int type, const uint8_t *p, const uint8_t *end,
                              PkPropVal *out, int max, int *count, const char **err);
const PkPropVal *pk_uprops_find(const PkPropVal *v, int n, const char *name);
/* Pula um valor de 'prop'; NULL em erro */
const uint8_t *pk_uprops_skip(const PkSchema *s, const PkSProp *prop, const uint8_t *p, const uint8_t *end);

/* conversores (valor zero = 0) */
int32_t pk_prop_i32(const PkPropVal *v);
float   pk_prop_f32(const PkPropVal *v);       /* Float, Double ou LWC */
int     pk_prop_bool(const PkPropVal *v);
void    pk_prop_vec3(const PkPropVal *v, float out[3]);   /* Vector/Rotator (3 doubles) */
const char *pk_prop_name(const PkPropVal *v, const PkZenPackage *pkg, char *buf, size_t cap);
/* Array: numero de elementos e ponteiros para cada um (ate max). Retorna n ou <0. */
int     pk_prop_array(const PkSchema *s, const PkPropVal *v, const uint8_t **elems, int max);
/* Map: numero de pares (chave, valor) e ponteiros para cada um (ate max). Retorna n ou <0. */
int     pk_prop_map(const PkSchema *s, const PkPropVal *v, const uint8_t **keys, const uint8_t **vals, int max);

#endif /* PK_UPROPS_H */
