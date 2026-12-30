// RenderOpenGL_7c: extension resolution shared by the texture and display backends.
#include "OpenGLExtensions.h"

#include <cstring>

namespace Jet::GL {
namespace {
FARPROC Find(const char* name)
{
    if (FARPROC p = wglGetProcAddress(name)) return p;
    return GetProcAddress(GetModuleHandleA("opengl32.dll"), name);
}

template <class T>
void Load(T& field, const char* name)
{
    field = reinterpret_cast<T>(Find(name));
}

}  // namespace

Extensions ext{};

bool HasExtension(const char* list, const char* name)
{
    if (!list || !name || !*name) return false;
    const std::size_t length = std::strlen(name);
    const char* at = list;
    while ((at = std::strstr(at, name)) != nullptr) {
        if ((at == list || at[-1] == ' ') && (at[length] == ' ' || at[length] == '\0')) return true;
        at += length;
    }
    return false;
}

const char* ExtensionString()
{
    return reinterpret_cast<const char*>(glGetString(GL_EXTENSIONS));
}

bool IsSupported(const char* name) { return HasExtension(ExtensionString(), name); }

void LoadExtensions()
{
    Load(ext.CompressedTexImage2D, "glCompressedTexImage2DARB");
    Load(ext.CompressedTexSubImage2D, "glCompressedTexSubImage2DARB");
    Load(ext.GetCompressedTexImage, "glGetCompressedTexImageARB");
    Load(ext.GenerateMipmap, "glGenerateMipmapEXT");
    if (!ext.GenerateMipmap) Load(ext.GenerateMipmap, "glGenerateMipmapSGIS");
    Load(ext.ActiveTexture, "glActiveTextureARB");
    Load(ext.ClientActiveTexture, "glClientActiveTextureARB");
    Load(ext.VertexAttribPointer, "glVertexAttribPointerARB");
    Load(ext.EnableVertexAttribArray, "glEnableVertexAttribArrayARB");
    Load(ext.DisableVertexAttribArray, "glDisableVertexAttribArrayARB");
    Load(ext.SecondaryColorPointer, "glSecondaryColorPointerEXT");
    Load(ext.BlendEquation, "glBlendEquationEXT");
    Load(ext.ActiveStencilFace, "glActiveStencilFaceEXT");
    Load(ext.DrawRangeElements, "glDrawRangeElementsEXT");
    if (!ext.DrawRangeElements) Load(ext.DrawRangeElements, "glDrawRangeElements");
    Load(ext.MultiTexCoord[0], "glMultiTexCoord1fvARB");
    Load(ext.MultiTexCoord[1], "glMultiTexCoord2fvARB");
    Load(ext.MultiTexCoord[2], "glMultiTexCoord3fvARB");
    Load(ext.MultiTexCoord[3], "glMultiTexCoord4fvARB");
    Load(ext.VertexAttrib[0], "glVertexAttrib1fvARB");
    Load(ext.VertexAttrib[1], "glVertexAttrib2fvARB");
    Load(ext.VertexAttrib[2], "glVertexAttrib3fvARB");
    Load(ext.VertexAttrib[3], "glVertexAttrib4fvARB");
    Load(ext.VertexAttrib4Nubv, "glVertexAttrib4NubvARB");
    Load(ext.SecondaryColor3ubv, "glSecondaryColor3ubvEXT");
    Load(ext.BlendFuncSeparate, "glBlendFuncSeparateEXT");
    Load(ext.PointParameterf, "glPointParameterfEXT");
    Load(ext.PointParameterfv, "glPointParameterfvEXT");
    Load(ext.CreatePbuffer, "wglCreatePbufferARB");
    Load(ext.GetPbufferDC, "wglGetPbufferDCARB");
    Load(ext.ReleasePbufferDC, "wglReleasePbufferDCARB");
    Load(ext.DestroyPbuffer, "wglDestroyPbufferARB");
    Load(ext.BindTexImage, "wglBindTexImageARB");
    Load(ext.ReleaseTexImage, "wglReleaseTexImageARB");
    Load(ext.SetPbufferAttrib, "wglSetPbufferAttribARB");
    Load(ext.QueryPbuffer, "wglQueryPbufferARB");
    Load(ext.ChoosePixelFormatARB, "wglChoosePixelFormatARB");
    Load(ext.GetPixelFormatAttribivARB, "wglGetPixelFormatAttribivARB");
    Load(ext.GetExtensionsStringARB, "wglGetExtensionsStringARB");
    Load(ext.SwapInterval, "wglSwapIntervalEXT");
}

}  // namespace Jet::GL
