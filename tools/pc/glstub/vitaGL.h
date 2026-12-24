/* GL por software para os testes de PC (tools/pc/glsoft.c): so o que o pk_ui, o pk_uiw e o pk_texture usam. */
#ifndef GLSTUB_VITAGL_H
#define GLSTUB_VITAGL_H
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <psp2/gxm.h>
typedef unsigned int GLuint, GLenum, GLbitfield;
typedef int GLint, GLsizei;
typedef float GLfloat;
typedef unsigned char GLboolean, GLubyte;
typedef void GLvoid;
enum { GL_FALSE = 0, GL_TRUE = 1, GL_TRIANGLES = 4, GL_DEPTH_TEST = 0x0B71, GL_CULL_FACE = 0x0B44, GL_BLEND = 0x0BE2, GL_SRC_ALPHA = 0x0302,
       GL_ONE_MINUS_SRC_ALPHA = 0x0303, GL_TEXTURE_2D = 0x0DE1, GL_UNSIGNED_BYTE = 0x1401, GL_UNSIGNED_SHORT = 0x1403, GL_FLOAT = 0x1406,
       GL_RGBA = 0x1908, GL_LUMINANCE = 0x1909, GL_NEAREST = 0x2600, GL_LINEAR = 0x2601, GL_TEXTURE_MAG_FILTER = 0x2800, GL_TEXTURE_MIN_FILTER = 0x2801,
       GL_TEXTURE_WRAP_S = 0x2802, GL_TEXTURE_WRAP_T = 0x2803, GL_REPEAT = 0x2901, GL_CLAMP_TO_EDGE = 0x812F, GL_TEXTURE0 = 0x84C0, GL_TEXTURE1 = 0x84C1,
       GL_ARRAY_BUFFER = 0x8892, GL_FRAMEBUFFER = 0x8D40, GL_COLOR_ATTACHMENT0 = 0x8CE0, GL_COLOR_BUFFER_BIT = 0x4000, GL_DEPTH_BUFFER_BIT = 0x100,
       GL_COMPILE_STATUS = 0x8B81, GL_CG_VERTEX_SHADER_EXT = 0x8B31, GL_CG_FRAGMENT_SHADER_EXT = 0x8B30,
       GL_COMPRESSED_RGB_S3TC_DXT1_EXT = 0x83F0, GL_COMPRESSED_RGBA_S3TC_DXT5_EXT = 0x83F3 };
void glGenTextures(GLsizei n, GLuint *t);
void glDeleteTextures(GLsizei n, const GLuint *t);
void glBindTexture(GLenum target, GLuint t);
void glActiveTexture(GLenum u);
void glTexParameteri(GLenum target, GLenum p, GLint v);
void glTexImage2D(GLenum target, GLint lv, GLint ifmt, GLsizei w, GLsizei h, GLint b, GLenum f, GLenum ty, const void *d);
void glTexSubImage2D(GLenum target, GLint lv, GLint x, GLint y, GLsizei w, GLsizei h, GLenum f, GLenum ty, const void *d);
void glCompressedTexImage2D(GLenum target, GLint lv, GLenum f, GLsizei w, GLsizei h, GLint b, GLsizei sz, const void *d);
GLuint glCreateShader(GLenum ty);
void glGetShaderiv(GLuint s, GLenum p, GLint *v);
void glGetShaderInfoLog(GLuint s, GLsizei n, GLsizei *l, char *o);
GLuint glCreateProgram(void);
void glAttachShader(GLuint p, GLuint s);
void glBindAttribLocation(GLuint p, GLuint i, const char *n);
void glLinkProgram(GLuint p);
void glUseProgram(GLuint p);
GLint glGetUniformLocation(GLuint p, const char *n);
void glUniformMatrix4fv(GLint l, GLsizei n, GLboolean t, const GLfloat *m);
void glEnable(GLenum c);
void glDisable(GLenum c);
void glBlendFunc(GLenum a, GLenum b);
void glBindBuffer(GLenum t, GLuint b);
void glEnableVertexAttribArray(GLuint i);
void glDisableVertexAttribArray(GLuint i);
void glVertexAttribPointer(GLuint i, GLint n, GLenum t, GLboolean norm, GLsizei st, const void *p);
void glDrawArrays(GLenum m, GLint first, GLsizei n);
void glDrawElements(GLenum m, GLsizei n, GLenum t, const void *idx);
void glFinish(void);
void glClear(GLbitfield b);
void glViewport(GLint x, GLint y, GLsizei w, GLsizei h);
void glGenFramebuffers(GLsizei n, GLuint *f);
void glBindFramebuffer(GLenum t, GLuint f);
void glFramebufferTexture2D(GLenum t, GLenum a, GLenum tt, GLuint x, GLint lv);
GLenum glCheckFramebufferStatus(GLenum t);
SceGxmTexture *vglGetGxmTexture(GLenum t);
void *vglGetTexDataPointer(GLenum t);
void vglOverloadTexDataPointer(GLenum t, void *d);
void *vglMemalign(uint32_t a, uint32_t n);
void vglFree(void *p);
FILE *uigl_fopen(const char *path, const char *mode);   /* ux0:data/pukey/conv -> data_out */
#ifndef GLSOFT_IMPL
#define fopen uigl_fopen
#endif
#endif
