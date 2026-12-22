#pragma once

// One OpenGL entry-point table for every platform. Windows opengl32.dll
// exports only OpenGL 1.1, so every function the renderers use is resolved
// through SDL_GL_GetProcAddress after a context is current (SDL falls back to
// the DLL export for 1.1 names). Call gl::load() after every context creation.

// Without a calling convention the header would include windows.h, whose macros
// (near, far, min, max) break ordinary code.
#if defined(_WIN32) && !defined(APIENTRY)
#define APIENTRY __stdcall
#include <GL/glcorearb.h>
#undef APIENTRY
#undef APIENTRYP
#else
#include <GL/glcorearb.h>
#endif

#include <string>

#define MCR_GL_FUNCTIONS(X) \
    X(PFNGLACTIVETEXTUREPROC, glActiveTexture) \
    X(PFNGLATTACHSHADERPROC, glAttachShader) \
    X(PFNGLBEGINQUERYPROC, glBeginQuery) \
    X(PFNGLBINDBUFFERPROC, glBindBuffer) \
    X(PFNGLBINDBUFFERBASEPROC, glBindBufferBase) \
    X(PFNGLBINDFRAMEBUFFERPROC, glBindFramebuffer) \
    X(PFNGLBINDRENDERBUFFERPROC, glBindRenderbuffer) \
    X(PFNGLBINDTEXTUREPROC, glBindTexture) \
    X(PFNGLBINDVERTEXARRAYPROC, glBindVertexArray) \
    X(PFNGLBLENDFUNCPROC, glBlendFunc) \
    X(PFNGLBLITFRAMEBUFFERPROC, glBlitFramebuffer) \
    X(PFNGLBUFFERDATAPROC, glBufferData) \
    X(PFNGLBUFFERSUBDATAPROC, glBufferSubData) \
    X(PFNGLCHECKFRAMEBUFFERSTATUSPROC, glCheckFramebufferStatus) \
    X(PFNGLCLEARPROC, glClear) \
    X(PFNGLCLEARCOLORPROC, glClearColor) \
    X(PFNGLCOMPILESHADERPROC, glCompileShader) \
    X(PFNGLCOMPRESSEDTEXIMAGE2DPROC, glCompressedTexImage2D) \
    X(PFNGLCREATEPROGRAMPROC, glCreateProgram) \
    X(PFNGLCREATESHADERPROC, glCreateShader) \
    X(PFNGLCULLFACEPROC, glCullFace) \
    X(PFNGLDELETEBUFFERSPROC, glDeleteBuffers) \
    X(PFNGLDELETEFRAMEBUFFERSPROC, glDeleteFramebuffers) \
    X(PFNGLDELETEPROGRAMPROC, glDeleteProgram) \
    X(PFNGLDELETEQUERIESPROC, glDeleteQueries) \
    X(PFNGLDELETERENDERBUFFERSPROC, glDeleteRenderbuffers) \
    X(PFNGLDELETESHADERPROC, glDeleteShader) \
    X(PFNGLDELETETEXTURESPROC, glDeleteTextures) \
    X(PFNGLDELETEVERTEXARRAYSPROC, glDeleteVertexArrays) \
    X(PFNGLDEPTHFUNCPROC, glDepthFunc) \
    X(PFNGLDEPTHMASKPROC, glDepthMask) \
    X(PFNGLDETACHSHADERPROC, glDetachShader) \
    X(PFNGLDISABLEPROC, glDisable) \
    X(PFNGLDRAWARRAYSPROC, glDrawArrays) \
    X(PFNGLDRAWBUFFERSPROC, glDrawBuffers) \
    X(PFNGLDRAWELEMENTSPROC, glDrawElements) \
    X(PFNGLENABLEPROC, glEnable) \
    X(PFNGLENABLEVERTEXATTRIBARRAYPROC, glEnableVertexAttribArray) \
    X(PFNGLENDQUERYPROC, glEndQuery) \
    X(PFNGLFINISHPROC, glFinish) \
    X(PFNGLFLUSHPROC, glFlush) \
    X(PFNGLFRAMEBUFFERRENDERBUFFERPROC, glFramebufferRenderbuffer) \
    X(PFNGLFRAMEBUFFERTEXTURE2DPROC, glFramebufferTexture2D) \
    X(PFNGLFRAMEBUFFERTEXTURELAYERPROC, glFramebufferTextureLayer) \
    X(PFNGLGENBUFFERSPROC, glGenBuffers) \
    X(PFNGLGENFRAMEBUFFERSPROC, glGenFramebuffers) \
    X(PFNGLGENQUERIESPROC, glGenQueries) \
    X(PFNGLGENRENDERBUFFERSPROC, glGenRenderbuffers) \
    X(PFNGLGENTEXTURESPROC, glGenTextures) \
    X(PFNGLGENVERTEXARRAYSPROC, glGenVertexArrays) \
    X(PFNGLGETERRORPROC, glGetError) \
    X(PFNGLGETFLOATVPROC, glGetFloatv) \
    X(PFNGLGETINTEGERVPROC, glGetIntegerv) \
    X(PFNGLGETPROGRAMINFOLOGPROC, glGetProgramInfoLog) \
    X(PFNGLGETPROGRAMIVPROC, glGetProgramiv) \
    X(PFNGLGETQUERYOBJECTIVPROC, glGetQueryObjectiv) \
    X(PFNGLGETQUERYOBJECTUI64VPROC, glGetQueryObjectui64v) \
    X(PFNGLGETSHADERINFOLOGPROC, glGetShaderInfoLog) \
    X(PFNGLGETSHADERIVPROC, glGetShaderiv) \
    X(PFNGLGETSTRINGPROC, glGetString) \
    X(PFNGLGETSTRINGIPROC, glGetStringi) \
    X(PFNGLGETUNIFORMBLOCKINDEXPROC, glGetUniformBlockIndex) \
    X(PFNGLGETUNIFORMLOCATIONPROC, glGetUniformLocation) \
    X(PFNGLLINKPROGRAMPROC, glLinkProgram) \
    X(PFNGLPIXELSTOREIPROC, glPixelStorei) \
    X(PFNGLPOLYGONMODEPROC, glPolygonMode) \
    X(PFNGLPOLYGONOFFSETPROC, glPolygonOffset) \
    X(PFNGLREADBUFFERPROC, glReadBuffer) \
    X(PFNGLREADPIXELSPROC, glReadPixels) \
    X(PFNGLRENDERBUFFERSTORAGEMULTISAMPLEPROC, glRenderbufferStorageMultisample) \
    X(PFNGLSCISSORPROC, glScissor) \
    X(PFNGLSHADERSOURCEPROC, glShaderSource) \
    X(PFNGLTEXIMAGE2DPROC, glTexImage2D) \
    X(PFNGLTEXIMAGE3DPROC, glTexImage3D) \
    X(PFNGLTEXPARAMETERFPROC, glTexParameterf) \
    X(PFNGLTEXPARAMETERIPROC, glTexParameteri) \
    X(PFNGLTEXPARAMETERIVPROC, glTexParameteriv) \
    X(PFNGLTEXSUBIMAGE2DPROC, glTexSubImage2D) \
    X(PFNGLTEXSUBIMAGE3DPROC, glTexSubImage3D) \
    X(PFNGLUNIFORM1FPROC, glUniform1f) \
    X(PFNGLUNIFORM1IPROC, glUniform1i) \
    X(PFNGLUNIFORM1IVPROC, glUniform1iv) \
    X(PFNGLUNIFORM2FPROC, glUniform2f) \
    X(PFNGLUNIFORM2IPROC, glUniform2i) \
    X(PFNGLUNIFORM3FPROC, glUniform3f) \
    X(PFNGLUNIFORM4FPROC, glUniform4f) \
    X(PFNGLUNIFORMBLOCKBINDINGPROC, glUniformBlockBinding) \
    X(PFNGLUNIFORMMATRIX4FVPROC, glUniformMatrix4fv) \
    X(PFNGLUSEPROGRAMPROC, glUseProgram) \
    X(PFNGLVERTEXATTRIBIPOINTERPROC, glVertexAttribIPointer) \
    X(PFNGLVERTEXATTRIBPOINTERPROC, glVertexAttribPointer) \
    X(PFNGLVIEWPORTPROC, glViewport) \

namespace mcr::render::gl {
#define MCR_GL_DECLARE(type, name) extern type name;
MCR_GL_FUNCTIONS(MCR_GL_DECLARE)
#undef MCR_GL_DECLARE

// Resolves the table for the current context. Returns false and names the
// first missing entry point when the driver cannot provide one.
[[nodiscard]] bool load(std::string *missing = nullptr);
} // namespace mcr::render::gl

#ifndef MCR_GL_NO_ALIASES
#define glActiveTexture ::mcr::render::gl::glActiveTexture
#define glAttachShader ::mcr::render::gl::glAttachShader
#define glBeginQuery ::mcr::render::gl::glBeginQuery
#define glBindBufferBase ::mcr::render::gl::glBindBufferBase
#define glDrawBuffers ::mcr::render::gl::glDrawBuffers
#define glFramebufferTextureLayer ::mcr::render::gl::glFramebufferTextureLayer
#define glGetUniformBlockIndex ::mcr::render::gl::glGetUniformBlockIndex
#define glUniformBlockBinding ::mcr::render::gl::glUniformBlockBinding
#define glBindBuffer ::mcr::render::gl::glBindBuffer
#define glBindFramebuffer ::mcr::render::gl::glBindFramebuffer
#define glBindRenderbuffer ::mcr::render::gl::glBindRenderbuffer
#define glBindTexture ::mcr::render::gl::glBindTexture
#define glBindVertexArray ::mcr::render::gl::glBindVertexArray
#define glBlendFunc ::mcr::render::gl::glBlendFunc
#define glBlitFramebuffer ::mcr::render::gl::glBlitFramebuffer
#define glBufferData ::mcr::render::gl::glBufferData
#define glBufferSubData ::mcr::render::gl::glBufferSubData
#define glCheckFramebufferStatus ::mcr::render::gl::glCheckFramebufferStatus
#define glClear ::mcr::render::gl::glClear
#define glClearColor ::mcr::render::gl::glClearColor
#define glCompileShader ::mcr::render::gl::glCompileShader
#define glCompressedTexImage2D ::mcr::render::gl::glCompressedTexImage2D
#define glCreateProgram ::mcr::render::gl::glCreateProgram
#define glCreateShader ::mcr::render::gl::glCreateShader
#define glCullFace ::mcr::render::gl::glCullFace
#define glDeleteBuffers ::mcr::render::gl::glDeleteBuffers
#define glDeleteFramebuffers ::mcr::render::gl::glDeleteFramebuffers
#define glDeleteProgram ::mcr::render::gl::glDeleteProgram
#define glDeleteQueries ::mcr::render::gl::glDeleteQueries
#define glDeleteRenderbuffers ::mcr::render::gl::glDeleteRenderbuffers
#define glDeleteShader ::mcr::render::gl::glDeleteShader
#define glDeleteTextures ::mcr::render::gl::glDeleteTextures
#define glDeleteVertexArrays ::mcr::render::gl::glDeleteVertexArrays
#define glDepthFunc ::mcr::render::gl::glDepthFunc
#define glDepthMask ::mcr::render::gl::glDepthMask
#define glDetachShader ::mcr::render::gl::glDetachShader
#define glDisable ::mcr::render::gl::glDisable
#define glDrawArrays ::mcr::render::gl::glDrawArrays
#define glDrawElements ::mcr::render::gl::glDrawElements
#define glEnable ::mcr::render::gl::glEnable
#define glEnableVertexAttribArray ::mcr::render::gl::glEnableVertexAttribArray
#define glEndQuery ::mcr::render::gl::glEndQuery
#define glFlush ::mcr::render::gl::glFlush
#define glFinish ::mcr::render::gl::glFinish
#define glFramebufferRenderbuffer ::mcr::render::gl::glFramebufferRenderbuffer
#define glFramebufferTexture2D ::mcr::render::gl::glFramebufferTexture2D
#define glGenBuffers ::mcr::render::gl::glGenBuffers
#define glGenFramebuffers ::mcr::render::gl::glGenFramebuffers
#define glGenQueries ::mcr::render::gl::glGenQueries
#define glGenRenderbuffers ::mcr::render::gl::glGenRenderbuffers
#define glGenTextures ::mcr::render::gl::glGenTextures
#define glGenVertexArrays ::mcr::render::gl::glGenVertexArrays
#define glGetError ::mcr::render::gl::glGetError
#define glGetFloatv ::mcr::render::gl::glGetFloatv
#define glGetIntegerv ::mcr::render::gl::glGetIntegerv
#define glGetProgramInfoLog ::mcr::render::gl::glGetProgramInfoLog
#define glGetProgramiv ::mcr::render::gl::glGetProgramiv
#define glGetQueryObjectiv ::mcr::render::gl::glGetQueryObjectiv
#define glGetQueryObjectui64v ::mcr::render::gl::glGetQueryObjectui64v
#define glGetShaderInfoLog ::mcr::render::gl::glGetShaderInfoLog
#define glGetShaderiv ::mcr::render::gl::glGetShaderiv
#define glGetString ::mcr::render::gl::glGetString
#define glGetStringi ::mcr::render::gl::glGetStringi
#define glGetUniformLocation ::mcr::render::gl::glGetUniformLocation
#define glLinkProgram ::mcr::render::gl::glLinkProgram
#define glPixelStorei ::mcr::render::gl::glPixelStorei
#define glPolygonMode ::mcr::render::gl::glPolygonMode
#define glPolygonOffset ::mcr::render::gl::glPolygonOffset
#define glReadBuffer ::mcr::render::gl::glReadBuffer
#define glReadPixels ::mcr::render::gl::glReadPixels
#define glRenderbufferStorageMultisample ::mcr::render::gl::glRenderbufferStorageMultisample
#define glScissor ::mcr::render::gl::glScissor
#define glShaderSource ::mcr::render::gl::glShaderSource
#define glTexImage2D ::mcr::render::gl::glTexImage2D
#define glTexImage3D ::mcr::render::gl::glTexImage3D
#define glTexParameterf ::mcr::render::gl::glTexParameterf
#define glTexParameteri ::mcr::render::gl::glTexParameteri
#define glTexParameteriv ::mcr::render::gl::glTexParameteriv
#define glTexSubImage2D ::mcr::render::gl::glTexSubImage2D
#define glTexSubImage3D ::mcr::render::gl::glTexSubImage3D
#define glUniform1f ::mcr::render::gl::glUniform1f
#define glUniform1i ::mcr::render::gl::glUniform1i
#define glUniform1iv ::mcr::render::gl::glUniform1iv
#define glUniform2i ::mcr::render::gl::glUniform2i
#define glUniform2f ::mcr::render::gl::glUniform2f
#define glUniform3f ::mcr::render::gl::glUniform3f
#define glUniform4f ::mcr::render::gl::glUniform4f
#define glUniformMatrix4fv ::mcr::render::gl::glUniformMatrix4fv
#define glUseProgram ::mcr::render::gl::glUseProgram
#define glVertexAttribIPointer ::mcr::render::gl::glVertexAttribIPointer
#define glVertexAttribPointer ::mcr::render::gl::glVertexAttribPointer
#define glViewport ::mcr::render::gl::glViewport
#endif
