// Camada de compatibilidade para compilar o kraken.cpp do ooz (powzix, GPL-3) fora do MSVC.
// Usada por src/ooz/kraken_port.cpp (gerado por tools/ooz_port.py).
#pragma once

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <stddef.h>
#include <assert.h>

typedef unsigned char byte;
typedef unsigned char uint8;
typedef uint32_t uint32;
typedef uint64_t uint64;
typedef int64_t int64;
typedef int32_t int32;
typedef uint16_t uint16;
typedef int16_t int16;
typedef unsigned int uint;

// Tipos para acesso desalinhado (o codigo original faz *(uint64*)p em qualquer endereco).
typedef uint64_t __attribute__((aligned(1), may_alias)) uint64_u;
typedef int64_t  __attribute__((aligned(1), may_alias)) int64_u;
typedef uint32_t __attribute__((aligned(1), may_alias)) uint32_u;
typedef int32_t  __attribute__((aligned(1), may_alias)) int32_u;
typedef uint16_t __attribute__((aligned(1), may_alias)) uint16_u;
typedef int16_t  __attribute__((aligned(1), may_alias)) int16_u;

#ifndef __forceinline
#define __forceinline inline __attribute__((always_inline))
#endif

static inline unsigned char ooz_bsr(unsigned long *index, uint32 x) {
    *index = 31u - (unsigned long)__builtin_clz(x);
    return x != 0;
}
static inline unsigned char ooz_bsf(unsigned long *index, uint32 x) {
    *index = (unsigned long)__builtin_ctz(x);
    return x != 0;
}
#define _BitScanReverse(pidx, x) ooz_bsr((unsigned long *)(pidx), (uint32)(x))
#define _BitScanForward(pidx, x) ooz_bsf((unsigned long *)(pidx), (uint32)(x))

static inline uint32 ooz_rotl(uint32 v, int n) {
    n &= 31;
    return n ? (v << n) | (v >> (32 - n)) : v;
}
#undef _rotl
#define _rotl(v, n) ooz_rotl((uint32)(v), (int)(n))

#define _byteswap_ushort(x) __builtin_bswap16((uint16)(x))
#define _byteswap_ulong(x)  __builtin_bswap32((uint32)(x))
#define _byteswap_uint64(x) __builtin_bswap64((uint64)(x))

static inline void ooz_copy64_add(uint8 *d, const uint8 *s, const uint8 *t) {
    uint8 tmp[8];
    for (int i = 0; i < 8; i++) tmp[i] = (uint8)(s[i] + t[i]);
    memcpy(d, tmp, 8);
}

static inline int ooz_bitrev11(int i) {
    int r = 0;
    for (int b = 0; b < 11; b++) r |= ((i >> b) & 1) << (10 - b);
    return r;
}
