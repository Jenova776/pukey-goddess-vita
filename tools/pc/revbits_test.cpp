// Confere que a versao escalar de ReverseBitsArray2048 (ooz_compat.h) bate com a SSE original do ooz.
#include <emmintrin.h>
#include <stdio.h>
#include "ooz_compat.h"

static void ReverseBitsArray2048_sse(const byte *input, byte *output) {
  static const uint8 offsets[32] = {
    0,    0x80, 0x40, 0xC0, 0x20, 0xA0, 0x60, 0xE0, 0x10, 0x90, 0x50, 0xD0, 0x30, 0xB0, 0x70, 0xF0,
    0x08, 0x88, 0x48, 0xC8, 0x28, 0xA8, 0x68, 0xE8, 0x18, 0x98, 0x58, 0xD8, 0x38, 0xB8, 0x78, 0xF8
  };
  __m128i t0, t1, t2, t3, s0, s1, s2, s3;
  for (int i = 0; i != 32; i++) {
    int j = offsets[i];
    t0 = _mm_unpacklo_epi8(_mm_loadl_epi64((const __m128i *)&input[j]), _mm_loadl_epi64((const __m128i *)&input[j + 256]));
    t1 = _mm_unpacklo_epi8(_mm_loadl_epi64((const __m128i *)&input[j + 512]), _mm_loadl_epi64((const __m128i *)&input[j + 768]));
    t2 = _mm_unpacklo_epi8(_mm_loadl_epi64((const __m128i *)&input[j + 1024]), _mm_loadl_epi64((const __m128i *)&input[j + 1280]));
    t3 = _mm_unpacklo_epi8(_mm_loadl_epi64((const __m128i *)&input[j + 1536]), _mm_loadl_epi64((const __m128i *)&input[j + 1792]));
    s0 = _mm_unpacklo_epi8(t0, t1); s1 = _mm_unpacklo_epi8(t2, t3);
    s2 = _mm_unpackhi_epi8(t0, t1); s3 = _mm_unpackhi_epi8(t2, t3);
    t0 = _mm_unpacklo_epi8(s0, s1); t1 = _mm_unpacklo_epi8(s2, s3);
    t2 = _mm_unpackhi_epi8(s0, s1); t3 = _mm_unpackhi_epi8(s2, s3);
    _mm_storel_epi64((__m128i *)&output[0], t0);   _mm_storeh_pi((__m64*)&output[1024], _mm_castsi128_ps(t0));
    _mm_storel_epi64((__m128i *)&output[256], t1); _mm_storeh_pi((__m64*)&output[1280], _mm_castsi128_ps(t1));
    _mm_storel_epi64((__m128i *)&output[512], t2); _mm_storeh_pi((__m64*)&output[1536], _mm_castsi128_ps(t2));
    _mm_storel_epi64((__m128i *)&output[768], t3); _mm_storeh_pi((__m64*)&output[1792], _mm_castsi128_ps(t3));
    output += 8;
  }
}

int main() {
  static byte in[2048], a[2048], b[2048];
  unsigned s = 12345;
  for (int i = 0; i < 2048; i++) { s = s * 1103515245u + 12345u; in[i] = (byte)(s >> 16); }
  ReverseBitsArray2048_sse(in, a);
  for (int i = 0; i < 2048; i++) b[i] = in[ooz_bitrev11(i)];
  for (int i = 0; i < 2048; i++)
    if (a[i] != b[i]) { printf("DIFERENTE em %d\n", i); return 1; }
  printf("ReverseBitsArray2048 escalar == SSE: ok\n");
  return 0;
}
