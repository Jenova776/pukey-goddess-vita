// Ponte C para o decodificador Oodle do ooz (kraken_port.cpp) + stubs de LZNA/Bitknit,
// que a UE5 nao usa (so Kraken/Mermaid/Selkie/Leviathan).
#include "ooz_compat.h"
#include "pk_oodle.h"

#ifdef __vita__
#include "pk_log.h"
#define OOZ_UNIMPL(feat) PK_LOG_UNIMPL(feat)
#else
#define OOZ_UNIMPL(feat) fprintf(stderr, "[UNIMPLEMENTED] %s (%s:%d)\n", (feat), __FILE__, __LINE__)
#endif

int Kraken_Decompress(const byte *src, size_t src_len, byte *dst, size_t dst_len);

struct LznaState;
struct BitknitState;

int LZNA_DecodeQuantum(byte *, byte *, byte *, const byte *, const byte *, struct LznaState *) {
    OOZ_UNIMPL("Oodle LZNA");
    return -1;
}
void LZNA_InitLookup(LznaState *) {}
void BitknitState_Init(BitknitState *) {}
size_t Bitknit_Decode(const byte *, const byte *, byte *, byte *, byte *, BitknitState *) {
    OOZ_UNIMPL("Oodle Bitknit");
    return (size_t)-1;
}

extern "C" int pk_oodle_decompress(const void *src, size_t src_len, void *dst, size_t dst_len) {
    return Kraken_Decompress((const byte *)src, src_len, (byte *)dst, dst_len);
}
