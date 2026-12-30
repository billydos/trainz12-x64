// RenderOpenGL_7c: the GL entry points that opengl32.dll does not export itself.
#pragma once

#include <windows.h>

#include <GL/gl.h>

namespace Jet::GL {

using CompressedTexImage2D = void(APIENTRY*)(GLenum, GLint, GLenum, GLsizei, GLsizei, GLint, GLsizei, const void*);
using CompressedTexSubImage2D = void(APIENTRY*)(GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLsizei,
                                                const void*);
using GetCompressedTexImage = void(APIENTRY*)(GLenum, GLint, void*);
using GenerateMipmap = void(APIENTRY*)(GLenum);
using ActiveTexture = void(APIENTRY*)(GLenum);
using ClientActiveTexture = void(APIENTRY*)(GLenum);
using VertexAttribPointer = void(APIENTRY*)(GLuint, GLint, GLenum, GLboolean, GLsizei, const void*);
using VertexAttribArray = void(APIENTRY*)(GLuint);
using SecondaryColorPointer = void(APIENTRY*)(GLint, GLenum, GLsizei, const void*);
using BlendEquation = void(APIENTRY*)(GLenum);
using ActiveStencilFace = void(APIENTRY*)(GLenum);
using DrawRangeElements = void(APIENTRY*)(GLenum, GLuint, GLuint, GLsizei, GLenum, const void*);
using MultiCoord = void(APIENTRY*)(GLenum, const GLfloat*);
using AttribBytes = void(APIENTRY*)(GLuint, const GLubyte*);
using SecondaryColor = void(APIENTRY*)(const GLubyte*);
using BlendFuncSeparate = void(APIENTRY*)(GLenum, GLenum, GLenum, GLenum);
using PointParameterf = void(APIENTRY*)(GLenum, GLfloat);
using PointParameterfv = void(APIENTRY*)(GLenum, const GLfloat*);

using CreatePbuffer = HANDLE(WINAPI*)(HDC, int, int, int, const int*);
using GetPbufferDC = HDC(WINAPI*)(void*);
using ReleasePbufferDC = int(WINAPI*)(void*, HDC);
using DestroyPbuffer = BOOL(WINAPI*)(void*);
using BindTexImage = BOOL(WINAPI*)(HANDLE, int);
using ReleaseTexImage = BOOL(WINAPI*)(HANDLE, int);
using SetPbufferAttrib = BOOL(WINAPI*)(HANDLE, const int*);
using QueryPbuffer = BOOL(WINAPI*)(HANDLE, int, int*);
using ChoosePixelFormatARB = BOOL(WINAPI*)(HDC, const int*, const FLOAT*, UINT, int*, UINT*);
using GetPixelFormatAttribivARB = BOOL(WINAPI*)(HDC, int, int, UINT, const int*, int*);
using GetExtensionsStringARB = const char*(WINAPI*)(HDC);
using SwapInterval = BOOL(WINAPI*)(int);

struct Extensions {
    CompressedTexImage2D CompressedTexImage2D;
    CompressedTexSubImage2D CompressedTexSubImage2D;
    GetCompressedTexImage GetCompressedTexImage;
    GenerateMipmap GenerateMipmap;
    ActiveTexture ActiveTexture;
    ClientActiveTexture ClientActiveTexture;
    VertexAttribPointer VertexAttribPointer;
    VertexAttribArray EnableVertexAttribArray;
    VertexAttribArray DisableVertexAttribArray;
    SecondaryColorPointer SecondaryColorPointer;
    BlendEquation BlendEquation;
    ActiveStencilFace ActiveStencilFace;
    DrawRangeElements DrawRangeElements;
    MultiCoord MultiTexCoord[4];
    MultiCoord VertexAttrib[4];
    AttribBytes VertexAttrib4Nubv;
    SecondaryColor SecondaryColor3ubv;
    BlendFuncSeparate BlendFuncSeparate;
    PointParameterf PointParameterf;
    PointParameterfv PointParameterfv;

    CreatePbuffer CreatePbuffer;
    GetPbufferDC GetPbufferDC;
    ReleasePbufferDC ReleasePbufferDC;
    DestroyPbuffer DestroyPbuffer;
    BindTexImage BindTexImage;
    ReleaseTexImage ReleaseTexImage;
    SetPbufferAttrib SetPbufferAttrib;
    QueryPbuffer QueryPbuffer;
    ChoosePixelFormatARB ChoosePixelFormatARB;
    GetPixelFormatAttribivARB GetPixelFormatAttribivARB;
    GetExtensionsStringARB GetExtensionsStringARB;
    SwapInterval SwapInterval;
};

extern Extensions ext;

// Resolves the pointers for the current context. Safe to call more than once.
void LoadExtensions();
bool HasExtension(const char* list, const char* name);
bool IsSupported(const char* name);
const char* ExtensionString();

}  // namespace Jet::GL
