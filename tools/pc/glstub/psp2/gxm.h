#ifndef GLSTUB_GXM_H
#define GLSTUB_GXM_H
typedef struct { unsigned id; } SceGxmTexture;
typedef unsigned SceGxmTextureFormat;
enum { SCE_GXM_TEXTURE_FORMAT_U8_1RRR = 1, SCE_GXM_TEXTURE_FILTER_LINEAR = 1, SCE_GXM_TEXTURE_ADDR_CLAMP = 0, SCE_GXM_TEXTURE_MIP_FILTER_DISABLED = 0 };
int sceGxmTextureInitLinear(SceGxmTexture *t, const void *d, SceGxmTextureFormat f, unsigned w, unsigned h, unsigned mips);
int sceGxmTextureInitSwizzled(SceGxmTexture *t, const void *d, SceGxmTextureFormat f, unsigned w, unsigned h, unsigned mips);
SceGxmTextureFormat sceGxmTextureGetFormat(const SceGxmTexture *t);
#define sceGxmTextureSetMinFilter(t, v) ((void)(t))
#define sceGxmTextureSetMagFilter(t, v) ((void)(t))
#define sceGxmTextureSetMipFilter(t, v) ((void)(t))
#define sceGxmTextureSetUAddrMode(t, v) ((void)(t))
#define sceGxmTextureSetVAddrMode(t, v) ((void)(t))
#define sceGxmTransferFinish() ((void)0)
#endif
