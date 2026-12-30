// RenderOpenGL_7c: 61388 capability records (0x39d10) and device startup (0x8030).
#include "BufferManagerOpenGL.h"
#include "DisplayInterfaceWGL.h"
#include "DisplayObject.h"
#include "DisplayReadback.h"
#include "OpenGLExtensions.h"

#include <jet/RenderSystem.h>
#include <jet/VCall.h>
#include <jet/Window.h>

#include <cstdio>

namespace Jet::GL {
namespace {

bool __cdecl Extension(void* display, const char* name)
{
    auto* iface = Field<DisplayInterfaceWGL*>(display, 0xf00);
    if (iface) return iface->IsExtensionSupported(name);
    if (IsSupported(name)) return true;
    return ext.GetExtensionsStringARB && HasExtension(ext.GetExtensionsStringARB(wglGetCurrentDC()), name);
}

bool __cdecl Feature(void* display, unsigned index) { return Field<bool>(display, 0xf3c + index); }
void __cdecl SetFeature(void* display, unsigned index, bool value) { Field<bool>(display, 0xf3c + index) = value; }
bool __cdecl Stencil(void* display) { return Field<bool>(display, 0xf1c); }
float __cdecl Anisotropy(void* display) { return Field<float>(display, 0xf20); }
void __cdecl SetAnisotropy(void* display, float requested)
{
    const float limit = Field<float>(display, 0xf24);
    if (!(requested > 1)) requested = 1;
    Field<float>(display, 0xf20) = requested > limit ? limit : requested;
}

void __cdecl RenderOptions(void* display, const Options* options)
{
    if (!options) return;
    options->Get("AllowHardwareRender", Field<bool>(display, 0xf04), true);
    options->Get("AllowSoftwareRender", Field<bool>(display, 0xf05), false);
}

int Version()
{
    const auto* version = reinterpret_cast<const char*>(glGetString(GL_VERSION));
    int major = 0, minor = 0, patch = 0;
    if (version) std::sscanf(version, "%d.%d.%d", &major, &minor, &patch);
    if (minor > 99) minor = 99;
    if (patch > 99) patch = 99;
    return (major * 100 + minor) * 100 + patch;
}

bool __cdecl InitializeDevice(void* display, const Options* options)
{
    LoadExtensions();
    const int version = Field<int>(display, 0xf08) = Version();
    if (!version || !ext.ActiveTexture || !ext.ClientActiveTexture) return false;
    const auto has = [display](const char* name) { return Extension(display, name); };
    auto& caps = Field<bool[33]>(display, 0xf3c);
    caps[0] = version >= 10300 || has("GL_ARB_multitexture");
    caps[1] = caps[4] = version >= 10300 || has("GL_ARB_texture_env_combine");
    caps[2] = caps[3] = has("GL_NV_texture_env_combine4");
    caps[5] = version >= 10400 || has("GL_SGIS_generate_mipmap");
    caps[6] = has("GL_ARB_multisample");
    caps[7] = false;
    caps[8] = has("WGL_ARB_pbuffer") || (has("GLX_SGIX_pbuffer") && has("GLX_SGIX_fbconfig"));
    caps[9] = version >= 10400 || has("GL_ARB_depth_texture");
    caps[10] = Stencil(display);
    caps[11] = false;
    caps[12] = has("GL_EXT_stencil_two_side");
    caps[13] = version >= 10400 || has("GL_EXT_stencil_wrap");
    caps[14] = caps[26] = version >= 10100;
    InitializeReadback(display); // feature 15 also needs the four WGL entry points
    caps[16] = has("GL_NV_depth_clamp");
    const bool arbVertex = has("GL_ARB_vertex_program");
    caps[17] = caps[18] = arbVertex || has("GL_NV_vertex_program") ||
                           (has("GL_EXT_vertex_shader") && has("GL_ARB_vertex_buffer_object"));
    caps[19] = has("GL_NV_vertex_program2");
    caps[20] = has("GL_ARB_vertex_programNotSupportedYet"); // literal 61388 probe
    caps[24] = has("GL_ARB_fragment_program");
    caps[23] = caps[24] || has("GL_ATI_fragment_shader");
    const bool nvTexture = has("GL_NV_texture_shader");
    caps[21] = caps[23] || (nvTexture && has("GL_NV_register_combiners2"));
    caps[22] = caps[23] || (has("GL_NV_texture_shader3") && has("GL_NV_register_combiners2"));
    caps[25] = has("GL_NV_fragment_program");
    caps[27] = version >= 10300 || has("GL_EXT_texture_cube_map") || has("GL_ARB_texture_cube_map");
    caps[28] = version >= 10300 || has("GL_ARB_texture_env_dot3");
    caps[29] = arbVertex && (nvTexture || has("GL_ATI_fragment_shader"));
    caps[30] = version >= 10500 || has("GL_ARB_vertex_buffer_object") || has("GL_ATI_vertex_array_object") ||
               (has("GL_NV_vertex_array_range") && has("GL_NV_fence"));
    caps[31] = !options->Get("NoConcurrentContexts");
    caps[32] = version >= 10400 || has("GL_ARB_imaging") || (has("GL_EXT_blend_minmax") && has("GL_EXT_blend_subtract"));
    Field<bool>(display, 0xf1e) = version >= 10200 || has("GL_EXT_separate_specular_color");
    Field<bool>(display, 0xf1d) = caps[10] && caps[12];
    Field<bool>(display, 0x211) = caps[17];
    Field<bool>(display, 0x212) = caps[21] || caps[22] || caps[23] || caps[24] || caps[25];
    Field<bool>(display, 0x220) = caps[29];
    if (!(Field<void*>(display, 0x20c) = CreateBufferManager(display, options))) return false;

    glGetIntegerv(GL_MAX_LIGHTS, &Field<GLint>(display, 0x50));
    auto& fixed = Field<GLint>(display, 0x214);
    auto& images = Field<GLint>(display, 0x218);
    auto& coords = Field<GLint>(display, 0x21c);
    glGetIntegerv(0x84e2, &fixed);
    if (fixed < 1) fixed = 1;
    images = coords = fixed;
    if (version >= 20000 || caps[24] || has("GL_ARB_fragment_shader")) {
        glGetIntegerv(0x8872, &images);
        glGetIntegerv(0x8871, &coords);
        if (images < 1 || coords < 1) images = coords = fixed;
    }
    auto* iface = Field<DisplayInterfaceWGL*>(display, 0xf00);
    Field<bool>(display, 0xf0c) = iface ? iface->SupportsSwapInterval() : ext.SwapInterval != nullptr;
    auto& limit = Field<float>(display, 0xf24);
    limit = 1;
    if (has("GL_EXT_texture_filter_anisotropic")) glGetFloatv(0x84ff, &limit);
    if (limit < 1) limit = 1;
    float requested;
    Field<float>(display, 0xf20) = options->Get("maxAnisotropy", requested, limit) && requested >= 1 && requested < limit
                                     ? requested : limit;
    return true;
}

}  // namespace

void InstallDeviceSlots(void** table)
{
    table[0x01c / 4] = reinterpret_cast<void*>(Feature);
    table[0x028 / 4] = reinterpret_cast<void*>(Anisotropy);
    table[0x02c / 4] = reinterpret_cast<void*>(SetAnisotropy);
    table[0x114 / 4] = reinterpret_cast<void*>(Stencil);
    table[0x260 / 4] = reinterpret_cast<void*>(RenderOptions);
    table[0x264 / 4] = reinterpret_cast<void*>(InitializeDevice);
    table[0x268 / 4] = reinterpret_cast<void*>(Extension);
    table[0x26c / 4] = reinterpret_cast<void*>(SetFeature);
}
}  // namespace Jet::GL
