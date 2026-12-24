#include "pk_bpclass.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pk_smesh.h"   /* pk_game_path_to_ios */

#ifdef __vita__
#include "pk_log.h"
#define BP_LOG pk_logf
#else
#define BP_LOG(...) (fprintf(stderr, __VA_ARGS__), fputc('\n', stderr))
#endif

static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

typedef struct {
    const uint8_t      *p, *end;
    const PkZenPackage *z;
    PkSchema           *s;
    PkIoStore          *ios;
    PkSProp            *arena;
    int                 used, cap;
    int                 bad;
    char                err[128];
} Ctx;

static const char *fname(Ctx *c, char *buf, size_t cap)
{
    if (c->p + 8 > c->end) { c->bad = 1; buf[0] = 0; return buf; }
    uint32_t i = rd32(c->p), n = rd32(c->p + 4);
    c->p += 8;
    const char *s = i < c->z->name_count ? c->z->names[i] : "?";
    if (n) snprintf(buf, cap, "%s_%u", s, n - 1);
    else snprintf(buf, cap, "%s", s);
    return buf;
}

static int32_t i32(Ctx *c)
{
    if (c->p + 4 > c->end) { c->bad = 1; return 0; }
    int32_t v = (int32_t)rd32(c->p);
    c->p += 4;
    return v;
}

static int struct_type(Ctx *c, int32_t idx)
{
    if (idx >= 0 || (uint32_t)(-idx - 1) >= c->z->import_count) return -1;
    uint64_t v = c->z->imports[-idx - 1];
    if (PK_ZEN_IMPORT_TYPE(v) != 1) {
        snprintf(c->err, sizeof(c->err), "struct nao nativo (UserDefinedStruct)");
        return -1;
    }
    const char *nm = pk_schema_script_name(c->s, v);
    int t = nm ? pk_schema_find(c->s, nm, 1) : -1;
    if (t < 0) snprintf(c->err, sizeof(c->err), "struct sem schema: %s", nm ? nm : "?");
    return t;
}

static const struct { const char *n; uint8_t t; } k_types[] = {
    { "ByteProperty", PKP_BYTE }, { "Int8Property", PKP_INT8 }, { "Int16Property", PKP_INT16 }, { "IntProperty", PKP_INT },
    { "Int64Property", PKP_INT64 }, { "UInt16Property", PKP_UINT16 }, { "UInt32Property", PKP_UINT32 },
    { "UInt64Property", PKP_UINT64 }, { "FloatProperty", PKP_FLOAT }, { "DoubleProperty", PKP_DOUBLE },
    { "BoolProperty", PKP_BOOL }, { "SoftClassProperty", PKP_SOFT_CLASS }, { "WeakObjectProperty", PKP_WEAK_OBJECT },
    { "LazyObjectProperty", PKP_LAZY_OBJECT }, { "SoftObjectProperty", PKP_SOFT_OBJECT }, { "ClassProperty", PKP_CLASS },
    { "ClassPtrProperty", PKP_CLASS }, { "ObjectProperty", PKP_OBJECT }, { "ObjectPtrProperty", PKP_OBJECT },
    { "InterfaceProperty", PKP_INTERFACE }, { "NameProperty", PKP_NAME }, { "StrProperty", PKP_STR },
    { "ArrayProperty", PKP_ARRAY }, { "MapProperty", PKP_MAP }, { "SetProperty", PKP_SET }, { "StructProperty", PKP_STRUCT },
    { "DelegateProperty", PKP_DELEGATE }, { "MulticastInlineDelegateProperty", PKP_INLINE_MULTICAST },
    { "MulticastDelegateProperty", PKP_INLINE_MULTICAST }, { "MulticastSparseDelegateProperty", PKP_SPARSE_MULTICAST },
    { "TextProperty", PKP_TEXT }, { "EnumProperty", PKP_ENUM }, { "FieldPathProperty", PKP_FIELD_PATH },
    { "OptionalProperty", PKP_OPTIONAL }, { "Utf8StrProperty", PKP_UTF8_STR }, { "AnsiStrProperty", PKP_ANSI_STR },
};

static PkSProp *alloc_nodes(Ctx *c, int n)
{
    if (c->used + n > c->cap) { c->bad = 1; snprintf(c->err, sizeof(c->err), "arena cheia"); return NULL; }
    PkSProp *r = &c->arena[c->used];
    c->used += n;
    memset(r, 0, sizeof(PkSProp) * (size_t)n);
    return r;
}

/* FField: FName tipo, FName nome, i32 ArrayDim, i32 ElementSize, u64 PropertyFlags, u16 RepIndex, FName RepNotifyFunc,
 * u8 BlueprintReplicationCondition, dados do tipo */
static void read_field(Ctx *c, PkSProp *dst, int depth)
{
    char tn[96], nm[160];
    fname(c, tn, sizeof(tn));
    fname(c, nm, sizeof(nm));
    int32_t dim = i32(c);
    i32(c);
    if (c->p + 8 + 2 > c->end) { c->bad = 1; return; }
    c->p += 8 + 2;
    char tmp[96];
    fname(c, tmp, sizeof(tmp));
    if (c->p + 1 > c->end) { c->bad = 1; return; }
    c->p += 1;
    if (c->bad) return;
    dst->name = NULL;
    if (depth == 0) {
        char *n = (char *)malloc(strlen(nm) + 1);
        if (n) { strcpy(n, nm); pk_schema_own(c->s, n); }
        dst->name = n;
    }
    dst->dim = (uint8_t)(dim > 0 && dim < 256 ? dim : 1);
    dst->stype = -1;
    int t = -1;
    for (size_t k = 0; k < sizeof(k_types) / sizeof(k_types[0]); k++)
        if (!strcmp(tn, k_types[k].n)) { t = k_types[k].t; break; }
    if (t < 0) { c->bad = 1; snprintf(c->err, sizeof(c->err), "FProperty desconhecida: %s", tn); return; }
    dst->type = (uint8_t)t;
    switch (t) {
    case PKP_OBJECT: case PKP_WEAK_OBJECT: case PKP_LAZY_OBJECT: case PKP_SOFT_OBJECT: case PKP_INTERFACE:
    case PKP_DELEGATE: case PKP_INLINE_MULTICAST: case PKP_SPARSE_MULTICAST: case PKP_BYTE:
        i32(c);
        break;
    case PKP_CLASS: case PKP_SOFT_CLASS:
        i32(c);
        i32(c);
        break;
    case PKP_STRUCT: {
        int32_t ref = i32(c);
        dst->stype = struct_type(c, ref);
        if (dst->stype < 0) c->bad = 1;
        break;
    }
    case PKP_BOOL:
        if (c->p + 6 > c->end) c->bad = 1; else c->p += 6;
        break;
    case PKP_ENUM: {
        i32(c);
        PkSProp u;
        memset(&u, 0, sizeof(u));
        read_field(c, &u, depth + 1);
        dst->underlying = u.type;
        break;
    }
    case PKP_ARRAY: case PKP_SET: case PKP_OPTIONAL:
        dst->nkids = 1;
        dst->kids = alloc_nodes(c, 1);
        if (dst->kids) read_field(c, &dst->kids[0], depth + 1);
        break;
    case PKP_MAP:
        dst->nkids = 2;
        dst->kids = alloc_nodes(c, 2);
        if (dst->kids) { read_field(c, &dst->kids[0], depth + 1); read_field(c, &dst->kids[1], depth + 1); }
        break;
    case PKP_FIELD_PATH:
        fname(c, tmp, sizeof(tmp));
        break;
    default:
        break;
    }
}

/* le o export *_C (classe BP) ei de z e registra o tipo 'key' */
static int parse_class(PkSchema *s, PkIoStore *ios, const PkZenPackage *z, uint32_t ei, const char *key)
{
    const PkZenExport *e = &z->exports[ei];
    const char *cn = pk_schema_script_name(s, e->class_index);
    int ct = cn ? pk_schema_find(s, cn, 0) : -1;
    if (ct < 0) { BP_LOG("[BP] %s: classe da classe sem schema (%s)", key, cn ? cn : "?"); return -1; }
    const uint8_t *p = z->data + z->header_size + e->serial_offset, *end = p + e->serial_size;
    if (end > z->data + z->size) return -2;
    int cnt;
    const char *err;
    p = pk_uprops_read(s, ct, p, end, NULL, 0, &cnt, &err);
    if (!p) { BP_LOG("[BP] %s: propriedades da UClass ilegiveis (%s)", key, err ? err : "?"); return -3; }
    Ctx c;
    memset(&c, 0, sizeof(c));
    c.p = p; c.end = end; c.z = z; c.s = s; c.ios = ios;
    if (i32(&c)) c.p += 16;                    /* UObject: bool32 bHasGuid (+ FGuid) */
    int32_t sup = i32(&c);                     /* UStruct: SuperStruct */
    int32_t nch = i32(&c);                     /* Children (funcoes) */
    if (nch < 0 || (int64_t)nch * 4 > c.end - c.p) return -4;
    c.p += (size_t)nch * 4;
    int32_t np = i32(&c);                      /* ChildProperties */
    if (c.bad || np < 0 || np > 4096) return -5;
    /* tipo do super antes (o nflat do novo tipo depende dele) */
    int super_t = -1;
    if (sup < 0 && (uint32_t)(-sup - 1) < z->import_count) {
        super_t = pk_bp_class_type(s, ios, z, z->imports[-sup - 1]);
        if (super_t < 0) { BP_LOG("[BP] %s: super desconhecido", key); return -6; }
    }
    c.cap = np * 4 + 8;
    c.arena = (PkSProp *)malloc(sizeof(PkSProp) * (size_t)c.cap);
    if (!c.arena) return -7;
    PkSProp *top = alloc_nodes(&c, np);
    for (int i = 0; i < np && !c.bad; i++) read_field(&c, &top[i], 0);
    if (c.bad) {
        BP_LOG("[UNIMPLEMENTED] classe BP %s: %s", key, c.err[0] ? c.err : "leitura das FProperty falhou");
        free(c.arena);
        return -8;
    }
    char *kn = (char *)malloc(strlen(key) + 1);
    if (!kn) { free(c.arena); return -9; }
    strcpy(kn, key);
    pk_schema_own(s, c.arena);
    pk_schema_own(s, kn);
    return pk_schema_add_type(s, kn, 0, super_t, top, np);
}

int pk_bp_class_type(PkSchema *s, PkIoStore *ios, const PkZenPackage *z, uint64_t v)
{
    unsigned t = PK_ZEN_IMPORT_TYPE(v);
    if (t == 1) {
        const char *nm = pk_schema_script_name(s, v);
        return nm ? pk_schema_find(s, nm, 0) : -1;
    }
    char key[320];
    if (t == 0) {   /* classe exportada pelo proprio pacote */
        uint32_t ci = (uint32_t)(v & 0xFFFFFFFFu);
        if (ci >= z->export_count) return -1;
        snprintf(key, sizeof(key), "BP:%s#%016llx", z->names[z->package_name],
                 (unsigned long long)z->exports[ci].public_hash);
        int r = pk_schema_find(s, key, 0);
        return r >= 0 ? r : parse_class(s, ios, z, ci, key);
    }
    if (t != 2) return -1;
    char pkg[256];
    uint64_t hash = 0;
    if (pk_zen_resolve_object(z, v, pkg, sizeof(pkg), &hash) != 0) return -1;
    snprintf(key, sizeof(key), "BP:%s#%016llx", pkg, (unsigned long long)hash);
    int r = pk_schema_find(s, key, 0);
    if (r >= 0) return r;
    char ip[320];
    pk_game_path_to_ios(pkg, ip, sizeof(ip));
    int idx = pk_ios_find(ios, ip);
    uint8_t *b = NULL;
    size_t n = 0;
    if (idx < 0 || pk_ios_read_all(ios, (uint32_t)idx, &b, &n) != 0) {
        BP_LOG("[BP] pacote da classe nao encontrado: %s", ip);
        return -1;
    }
    PkZenPackage z2;
    r = -1;
    if (pk_zen_parse(&z2, b, n) == 0) {
        int ei = pk_zen_find_public(&z2, hash);
        if (ei >= 0) r = parse_class(s, ios, &z2, (uint32_t)ei, key);
        else BP_LOG("[BP] %s: export com o hash nao existe", key);
        pk_zen_free(&z2);
    }
    free(b);
    return r;
}

int pk_bp_export_type(PkSchema *s, PkIoStore *ios, const PkZenPackage *z, uint32_t ei)
{
    if (ei >= z->export_count) return -1;
    return pk_bp_class_type(s, ios, z, z->exports[ei].class_index);
}
