// RenderOpenGL_7c: local display object, 161-slot vtable and plugin registration.
//
// Both primary tables start with the exported Display methods; the GL overrides and
// the virtual ReferenceCount base differ between the standard and XTerm factories.
#include "DisplayObject.h"

#include "BufferManagerOpenGL.h"
#include "DisplayModes.h"
#include "DisplayReadback.h"
#include "DisplayInterfaceWGL.h"
#include "DisplayTextureOpenGL.h"
#include "OpenGLExtensions.h"
#include "RenderOpenGLTypes.h"
#include "ShaderLoaderOpenGL.h"
#include "TextureCombiners.h"
#include "VertexPrograms.h"
#include "../DisplayRtti.h"

#include <jet/Geometry.h>
#include <jet/KernelStandard.h>
#include <jet/Math.h>
#include <jet/Plugin.h>
#include <jet/RenderSystem.h>
#include <jet/RenderTypes.h>
#include <jet/VCall.h>
#include <jet/Window.h>

#include <windows.h>

#include <GL/gl.h>

#include <cstdint>
#include <cstring>
#include <new>

namespace Jet {
class DisplayOpenGL {};
class DisplayOpenGLXTerm {};

struct Display::DisplayContext {
    DisplayContext();
    virtual ~DisplayContext();
    unsigned char state[0x154];
};

struct GLDisplayContext final : Display::DisplayContext {
    JET_HEAP_OBJECT
    unsigned char transforms[0x108]{};
    DisplayMaterial material;
    unsigned char arrays[0x24]{};
    ~GLDisplayContext() override { GL::ReleaseArrays(this); }
};
JET_LAYOUT32(sizeof(GLDisplayContext) == 0x2c8);
JET_LAYOUT32(offsetof(GLDisplayContext, material) == 0x260);
}

namespace GL = Jet::GL;
using GL::Field;

// 0x76d0 copies each float through x87, including when a texture matrix aliases its cache.
void Jet::GL::CopyMatrix(Matrix4& dest, const Matrix4& source)
{
#if defined(_M_IX86)
    for (unsigned i = 0; i < 16; ++i) {
        const float* src = source.m + i;
        float* dst = dest.m + i;
        __asm {
            mov eax, src
            mov edx, dst
            fld dword ptr [eax]
            fstp dword ptr [edx]
        }
    }
#else
    dest = source;
#endif
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID)
{
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(instance);
    }
    return TRUE;
}

namespace {

constexpr int kDisplayObjectSize = 0xfac;
constexpr int kDescriptorOffset = 0xf78;

using Jet::DisplayInterfaceWGL;

// GL tokens that the Windows 1.1 headers do not define.
constexpr GLenum kFuncAdd = 0x8006;
constexpr GLenum kFuncSubtract = 0x800A;
constexpr GLenum kFuncReverseSubtract = 0x800B;
constexpr GLenum kMin = 0x8007;
constexpr GLenum kMax = 0x8008;
constexpr GLenum kDepthClampNv = 0x864F;
constexpr GLenum kLightModelColorControl = 0x81F8;
constexpr GLenum kSeparateSpecularColor = 0x81FA;
constexpr GLenum kSingleColor = 0x81F9;
constexpr GLenum kTexture0 = 0x84C0;

const int g_vbtableXTerm[2] = {0, 0xfa0};
const int g_vbtableBase[2] = {0, 0xf9c};
bool drawComplete = true;

unsigned char* Bytes(void* object) { return static_cast<unsigned char*>(object); }

HMODULE RsModule()
{
    static HMODULE module = GetModuleHandleA("RenderSystem_7c.dll");
    return module;
}

template <class T>
T Sym(HMODULE module, const char* name)
{
    return reinterpret_cast<T>(module ? GetProcAddress(module, name) : nullptr);
}

// ---- base Display entry points, called through RenderSystem_7c --------------------------------

using BaseInitFn = bool(__cdecl*)(void*, void*);
using BaseOpenFn = bool(__cdecl*)(void*, const void*, bool);
using BaseFrameFn = void(__cdecl*)(void*, float);

BaseInitFn BaseInit() { static auto fn = Sym<BaseInitFn>(RsModule(), "?Init@Display@Jet@@UAA_NPAVOS@2@@Z"); return fn; }
BaseOpenFn BaseOpen() { static auto fn = Sym<BaseOpenFn>(RsModule(), "?Open@Display@Jet@@UAA_NPBVOptions@2@_N@Z"); return fn; }
BaseFrameFn BaseBeginFrame() { static auto fn = Sym<BaseFrameFn>(RsModule(), "?BeginFrame@Display@Jet@@UAAXM@Z"); return fn; }
BaseFrameFn BaseEndFrame() { static auto fn = Sym<BaseFrameFn>(RsModule(), "?EndFrame@Display@Jet@@UAAXM@Z"); return fn; }
using Jet::VCall;
using Jet::VertexBufferManager;
using StreamEntry = VertexBufferManager::StreamEntry;

VertexBufferManager* Buffers(void* self) { return Field<VertexBufferManager*>(self, 0x20c); }

DisplayInterfaceWGL* Interface(void* self)
{
    return self ? Field<DisplayInterfaceWGL*>(self, 0xf00) : nullptr;
}

// ---- small helpers --------------------------------------------------------------------------

GLenum BlendSrc(int f)
{
    switch (f) {
    case 0: return GL_ZERO;
    case 1: return GL_ONE;
    case 2: return GL_DST_COLOR;
    case 3: return GL_ONE_MINUS_DST_COLOR;
    case 4: return GL_SRC_ALPHA;
    case 5: return GL_ONE_MINUS_SRC_ALPHA;
    case 6: return GL_DST_ALPHA;
    case 7: return GL_ONE_MINUS_DST_ALPHA;
    case 8: return GL_SRC_ALPHA_SATURATE;
    default: return GL_ONE;
    }
}

GLenum BlendDst(int f)
{
    switch (f) {
    case 0: return GL_ZERO;
    case 1: return GL_ONE;
    case 2: return GL_SRC_COLOR;
    case 3: return GL_ONE_MINUS_SRC_COLOR;
    case 4: return GL_SRC_ALPHA;
    case 5: return GL_ONE_MINUS_SRC_ALPHA;
    case 6: return GL_DST_ALPHA;
    case 7: return GL_ONE_MINUS_DST_ALPHA;
    default: return GL_ZERO;
    }
}

GLenum BlendEquation(int e)
{
    switch (e) {
    case 1: return kFuncSubtract;
    case 2: return kFuncReverseSubtract;
    case 3: return kMin;
    case 4: return kMax;
    default: return kFuncAdd;
    }
}

GLenum DepthFunction(int f)
{
    switch (f) {
    case 0: return GL_NEVER;
    case 1: return GL_LESS;
    case 2: return GL_LEQUAL;
    case 3: return GL_EQUAL;
    case 4: return GL_GEQUAL;
    case 5: return GL_GREATER;
    case 6: return GL_NOTEQUAL;
    default: return GL_ALWAYS;
    }
}

GLenum FogMode(int m)
{
    switch (m) {
    case 1: return GL_LINEAR;
    case 2: return GL_EXP;
    case 3: return GL_EXP2;
    default: return GL_LINEAR;
    }
}

GLenum Primitive(int primitive)
{
    // GeometryChunk::primitiveLookup: 0 points, 1 lines, 2 line strip, 3 triangles, 4 triangle strip,
    // 5 triangle fan.
    switch (primitive) {
    case 0: return GL_POINTS;
    case 1: return GL_LINES;
    case 2: return GL_LINE_STRIP;
    case 3: return GL_TRIANGLES;
    case 4: return GL_TRIANGLE_STRIP;
    case 5: return GL_TRIANGLE_FAN;
    default: return GL_TRIANGLES;
    }
}

GLenum StencilOperation(void* self, int op)
{
    switch (op) {
    case 0: return GL_KEEP;
    case 1: return GL_ZERO;
    case 2: return GL_REPLACE;
    case 3: return GL_INCR;
    case 4: return GL_DECR;
    case 5: return Field<bool>(self, 0xf49) ? 0x8507 : GL_INCR;
    case 6: return Field<bool>(self, 0xf49) ? 0x8508 : GL_DECR;
    case 7: return GL_INVERT;
    default: return GL_KEEP;
    }
}

using VertexType = Jet::VertexType;

unsigned ItemMask(int type)
{
    if (type >= 15) return 1u << (type - 7); // UV0..7, then Attrib0..15
    static constexpr unsigned masks[]{0, 1, 4, 8, 2, 0x20000, 16, 16, 16, 16, 16, 16, 16, 16, 32};
    return masks[type];
}

unsigned ArrayMask(const VertexType* type)
{
    // 0x8460 selects built-ins by ID, even on an empty or modified vertex declaration.
    static constexpr unsigned builtin[] = {
        0x1, 0x1, 0x3, 0x5, 0x101, 0x20003, 0x20005, 0x420003, 0x420003,
        0x420005, 0x420003, 0x420003, 0x420003, 0x420003, 0x420005, 0x420005, 0x420005, 0x420005,
        0x103, 0x105, 0x107, 0x20103, 0x420103, 0x420105, 0x420107, 0x420103, 0x420103,
        0x420103, 0x420103, 0x420105, 0x420105, 0x420105, 0x420105, 0x20105, 0x303, 0x305,
        0x20303, 0x20305, 0x20101, 0x100103, 0x100107, 0x80303, 0xa0103, 0xa0303, 0x480103,
        0x4a0103, 0x420303, 0x420305, 0x420303, 0x420303, 0x420303, 0x420303, 0x420305, 0x420305,
        0x420305, 0x420305, 0x70100, 0x305, 0x705, 0xf0d, 0x705, 0xf0d, 0xf05,
        0x100001, 0x1100001, 0x5100001, 0x15100001, 0x55100001, 0x720001, 0x3720001, 0xf720001, 0x3f720001,
        0xff720001, 0x1100001, 0x5140001, 0x15140001, 0x55140001, 0x3720001, 0xf7e0001, 0x3f7e0001, 0xff7e0001,
        0x1100001, 0x5100001, 0x15100001, 0x55100001, 0x3720001, 0xf720001, 0x3f720001, 0xff720001, 0x100001,
        0x140001, 0x140001, 0x140001, 0x720001, 0x7e0001, 0x7e0001, 0x7e0001, 0x103, 0x105,
    };
    static_assert(sizeof builtin / sizeof *builtin == 99);
    const unsigned id = type->GetVertexTypeID();
    if (id < 99) return builtin[id];
    unsigned mask = 0;
    const auto* streams = type->GetStreamList();
    const unsigned count = type->GetNumStreams();
    for (unsigned s = 0; s < count; ++s)
        for (unsigned i = 0; i < streams[s].count; ++i)
            mask |= ItemMask(streams[s].items[i].type);
    return mask;
}

void __cdecl SlotVertexFormat(Jet::Display* self, VertexType* type, const void* program)
{
    if (program) type->SetApiFlags(type->GetApiFlags() | 0x80000000u);
    type->SetApiData(self, ArrayMask(type));
}

void ClientUnit(void* context, unsigned unit)
{
    auto& active = Field<unsigned>(context, 0x2b4);
    if (unit == active) return;
    GL::ext.ClientActiveTexture(kTexture0 + unit);
    active = unit;
}

void SetClientArrays(void* context, unsigned mask)
{
    auto& enabled = Field<unsigned>(context, 0x2a8);
    const unsigned changed = enabled ^ mask;
    if (!changed) return;
    enabled = mask;
    const auto toggle = [=](unsigned bit, GLenum array) {
        if (changed & bit) (mask & bit ? glEnableClientState : glDisableClientState)(array);
    };
    toggle(1, GL_VERTEX_ARRAY);
    toggle(2, GL_NORMAL_ARRAY);
    toggle(4, GL_COLOR_ARRAY);
    if (GL::ext.SecondaryColorPointer) toggle(8, 0x845e);
    for (unsigned i = 0; GL::ext.ClientActiveTexture && i < 8 && (changed & 0xff00); ++i) {
        if (!(changed & (0x100u << i))) continue;
        ClientUnit(context, i);
        toggle(0x100u << i, GL_TEXTURE_COORD_ARRAY);
    }
    if (!GL::ext.EnableVertexAttribArray || !GL::ext.DisableVertexAttribArray) return;
    for (unsigned bits = changed >> 16, i = 0; bits; ++i, bits >>= 1)
        if (bits & 1) (mask & (0x10000u << i) ? GL::ext.EnableVertexAttribArray : GL::ext.DisableVertexAttribArray)(i);
}

void BindPointers(void* context, const VertexType::Stream& stream, const void* data, int id, bool generic)
{
    if (id == 62) return; // VT_TBt4 only changes the enabled arrays (0x1da2d).
    const unsigned stride = id == 6 ? 20 : stream.stride;
    for (unsigned i = 0; i < stream.count; ++i) {
        const auto& item = stream.items[i];
        const int type = id == 6 && item.type == 4 ? 2 : item.type;
        const void* at = reinterpret_cast<const void*>(reinterpret_cast<uintptr_t>(data) + item.offset);
        const int count = item.dataType == 8 ? item.count * 4 : item.count;
        switch (type) {
        case 1: glVertexPointer(count, GL_FLOAT, stride, at); break;
        case 2: glColorPointer(count, GL_UNSIGNED_BYTE, stride, at); break;
        case 3:
            if (id < 99) GL::ext.SecondaryColorPointer(4, GL_UNSIGNED_BYTE, id == 59 ? 32 : stride, at);
            break;
        case 4: glNormalPointer(GL_FLOAT, stride, at); break;
        default:
            if (type >= 15 && type <= 22) {
                // TB3t2 and TB4t2 share the second UV pair across the remaining layers.
                const int last = type != 16 ? type - 15 : id == 58 ? 2 : id == 59 ? 3 : 1;
                for (int unit = type - 15; unit <= last; ++unit) {
                    ClientUnit(context, unit);
                    glTexCoordPointer(count, GL_FLOAT, stride, at);
                }
            } else if (generic && ((type >= 5 && type <= 13) || type >= 23)) {
                const GLuint index = type >= 23 ? type - 23 : type == 10 ? 6 : 1;
                const GLenum format = item.dataType == 8 ? GL_UNSIGNED_BYTE : GL_BYTE + item.dataType - 1;
                GL::BindVertexAttribute(index, count, format, item.flag, stride, at);
            }
        }
    }
}

}  // namespace

void Jet::GL::SetArrays(void* context, unsigned mask)
{
    SetClientArrays(context, mask);
}

bool Jet::GL::BindStream(void* self, const VertexType* type, unsigned stream, const void* data, bool enable)
{
    if (!type || stream >= type->GetNumStreams()) return false;
    auto* context = Field<void*>(self, 0x54);
    const auto* streams = type->GetStreamList();
    const int id = type->GetVertexTypeID();
    const bool generic = id < 99 || (type->GetApiFlags() & 0x80000000u);
    unsigned mask = type->GetApiData();
    if (!mask) mask = ArrayMask(type);
    if ((mask >> 16) && (!GL::HasVertexAttributePointer() || !GL::ext.EnableVertexAttribArray ||
                         !GL::ext.DisableVertexAttribArray)) return false;
    if ((mask & 8) && !GL::ext.SecondaryColorPointer) return false;
    if ((mask & 0xff00) && !GL::ext.ClientActiveTexture) return false;
    BindPointers(context, streams[stream], data, id, generic);
    if (enable) SetArrays(context, mask);
    return true;
}

Jet::DisplayInterfaceWGL* Jet::GL::EnsureInterface(void* self)
{
    auto& iface = Field<DisplayInterfaceWGL*>(self, 0xf00);
    if (!iface) iface = VCall<DisplayInterfaceWGL*>(self, 0x274, Field<OS*>(self, 0x44), Field<Window*>(self, 0x40));
    return iface;
}

namespace {
// The corresponding retail slots share the same single RET (RVA 7730).
void __cdecl SlotIgnored(void*) {}

bool __cdecl SlotInit(void* self, Jet::OS* os)
{
    if (!BaseInit()(self, os)) return false;
    if (Interface(self)) return true;
    auto* iface = GL::EnsureInterface(self);
    return iface && iface->LoadLibraryGL(os->GetOptions());
}

// XTerm's 0xb8c0 normalizes the base result to bool; Win32's interface factory is absent there.
bool __cdecl SlotInitXTerm(void* self, Jet::OS* os) { return SlotInit(self, os); }

bool __cdecl SlotOpen(void* self, const Jet::Options* options, bool select)
{
    if (options->Get("noDrawComplete")) drawComplete = false;
    Field<unsigned long>(self, 0xf74) = Jet::Thread::GetCurrentId();
    VCall<void>(self, 0x260, options);
    if (!BaseOpen()(self, options, select)) return false;
    auto* iface = Interface(self);
    if (!iface || !iface->AttachWindow() || !iface->InitializeExtensions(options) ||
        !GL::InitializeContext(self, options)) return false;
    if (Field<bool>(self, 0xf0c)) {
        auto& sync = Field<int>(self, 0xf10);
        if (options->Get("vSync", sync, sync)) {
            Jet::String value;
            options->Get("vSync", value);
            if (!value.Length()) sync = 1;
            iface->SetVsync(sync);
        }
    }
    Field<Jet::DisplayDescriptorOpenGL>(self, kDescriptorOffset).Initialize(iface);
    static_cast<Jet::Display*>(self)->SetPolygonOffset(-1.0f, -2.0f);
    return true;
}

void InitializeDefaults(void* self)
{
    const GLfloat black[4]{};
    glLightfv(GL_LIGHT0, GL_DIFFUSE, black);
    glLightfv(GL_LIGHT0, GL_SPECULAR, black);
    const GLuint white = ~0u;
    auto& flat = Field<GLuint>(self, 0xf14);
    glGenTextures(1, &flat);
    glBindTexture(GL_TEXTURE_2D, flat);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, 1, 1, 0, GL_RGB, GL_UNSIGNED_BYTE, &white);
    auto& cube = Field<GLuint>(self, 0xf18);
    glGenTextures(1, &cube);
    glBindTexture(0x8513, cube);
    for (unsigned i = 0; i < 6; ++i)
        glTexImage2D(0x8515 + i, 0, GL_RGB, 1, 1, 0, GL_RGB, GL_UNSIGNED_BYTE, &white);
}

bool __cdecl SlotOpenXTerm(void* self, const Jet::Options* options, bool)
{
    return SlotOpen(self, options, true);
}

void __cdecl SlotBeginFrame(void* self, float delta)
{
    BaseBeginFrame()(self, delta);
    Buffers(self)->ResetDynamicBufferForReuse();
    if (Field<bool>(self, 0x294) && Field<unsigned>(self, 0x3c) > 1) Interface(self)->SwapBuffers();
}

void __cdecl SlotEndFrame(void* self, float delta)
{
    BaseEndFrame()(self, delta);
    if (!Field<bool>(self, 0x294)) Interface(self)->SwapBuffers();
}

extern "C" const char* __cdecl SlotName(void*) { return "OpenGL"; }
extern "C" void __cdecl SlotClear(void* self, unsigned mask)
{
    if (!Field<bool>(self, 0xf1c)) mask &= ~4u;
    GLbitfield bits = 0;
    if (mask & 1) bits |= GL_COLOR_BUFFER_BIT;
    if (mask & 2) bits |= GL_DEPTH_BUFFER_BIT;
    if (mask & 4) bits |= GL_STENCIL_BUFFER_BIT;
    if (bits) glClear(bits);
}

extern "C" void __cdecl SlotClearColor(void*, const Jet::Color* color)
{
    if (color) glClearColor(color->r, color->g, color->b, color->a);
}

void __cdecl SlotClearDepth(void*, float depth)
{
    glClearDepth(depth > 0 ? (depth > 1 ? 1 : depth) : 0);
}
void __cdecl SlotClearStencil(void* self, long stencil)
{
    if (Field<bool>(self, 0xf1c)) glClearStencil(stencil);
}

extern "C" void __cdecl SlotViewport(void*, const Jet::Rect* rect)
{
    if (rect) glViewport(rect->x, rect->y, rect->w, rect->h);
}

extern "C" void __cdecl SlotScissor(void*, const Jet::Rect* rect)
{
    if (rect) glScissor(rect->x, rect->y, rect->w, rect->h);
}

extern "C" void __cdecl SlotScissorMode(void*, bool on)
{
    if (on) glEnable(GL_SCISSOR_TEST);
    else glDisable(GL_SCISSOR_TEST);
}

void __cdecl SlotMask(void* self, int kind, unsigned value)
{
    if (kind == 1) {
        glColorMask(value & 1, (value >> 1) & 1, (value >> 2) & 1, (value >> 3) & 1);
    } else if (kind == 2) {
        glDepthMask(value != 0);
    } else if (kind == 4 && Field<bool>(self, 0xf1c)) {
        if (GL::ext.ActiveStencilFace) GL::ext.ActiveStencilFace(GL_FRONT);
        glStencilMask(value);
    }
}

extern "C" void __cdecl SlotDepthFunction(void*, int function) { glDepthFunc(DepthFunction(function)); }

extern "C" void __cdecl SlotDepthTest(void*, bool on)
{
    if (on) glEnable(GL_DEPTH_TEST);
    else glDisable(GL_DEPTH_TEST);
}

extern "C" void __cdecl SlotDepthClamp(void*, bool on)
{
    if (!GL::IsSupported("GL_NV_depth_clamp")) return;
    if (on) glEnable(kDepthClampNv);
    else glDisable(kDepthClampNv);
}

extern "C" bool __cdecl SlotStencilTest(void* self, bool on, bool twoSided)
{
    if (!Field<bool>(self, 0xf1c)) return false;
    if (on) glEnable(GL_STENCIL_TEST);
    else glDisable(GL_STENCIL_TEST);
    if (Field<bool>(self, 0xf1d)) {
        if (on && twoSided) glEnable(0x8910);
        else glDisable(0x8910);
    }
    return true;
}

bool SelectStencilFace(void* self, int face)
{
    if (!Field<bool>(self, 0xf1c)) return false;
    if (GL::ext.ActiveStencilFace) GL::ext.ActiveStencilFace(face ? GL_BACK : GL_FRONT);
    return true;
}

void __cdecl SlotStencilMask(void* self, int face, unsigned mask)
{
    if (SelectStencilFace(self, face)) glStencilMask(mask);
}

void __cdecl SlotStencilFunction(void* self, int face, int function, int reference, unsigned mask)
{
    if (SelectStencilFace(self, face)) glStencilFunc(DepthFunction(function), reference, mask);
}

void __cdecl SlotStencilOperation(void* self, int face, int fail, int depthFail, int pass)
{
    if (SelectStencilFace(self, face)) {
        glStencilOp(StencilOperation(self, fail), StencilOperation(self, depthFail), StencilOperation(self, pass));
    }
}

extern "C" void __cdecl SlotStencilSetup(void* self, int face, int function, int reference, unsigned mask, int fail,
                                         int depthFail, int pass)
{
    if (!SelectStencilFace(self, face)) return;
    glStencilFunc(DepthFunction(function), reference, mask);
    glStencilOp(StencilOperation(self, fail), StencilOperation(self, depthFail), StencilOperation(self, pass));
}

extern "C" void __cdecl SlotCullMode(void*, int mode)
{
    if (mode != 1 && mode != 2) {
        glDisable(GL_CULL_FACE);
        return;
    }
    glEnable(GL_CULL_FACE);
    glFrontFace(mode == 1 ? GL_CCW : GL_CW);
}

extern "C" void __cdecl SlotWireframe(void*, bool on)
{
    glPolygonMode(GL_FRONT_AND_BACK, on ? GL_LINE : GL_FILL);
}

extern "C" void __cdecl SlotBlendFunction(void*, int source, int destination)
{
    glBlendFunc(BlendSrc(source), BlendDst(destination));
}

extern "C" void __cdecl SlotBlendEquation(void*, int equation)
{
    if (GL::ext.BlendEquation) GL::ext.BlendEquation(BlendEquation(equation));
}

extern "C" void __cdecl SlotAlphaTest(void*, bool on)
{
    if (on) glEnable(GL_ALPHA_TEST);
    else glDisable(GL_ALPHA_TEST);
}

extern "C" void __cdecl SlotAlphaFunction(void*, int function, float reference)
{
    glAlphaFunc(DepthFunction(function), reference);
}

extern "C" void __cdecl SlotAlphaBlend(void*, bool on)
{
    // Materials can set both factors before enabling blending (0x9080).
    if (on) glEnable(GL_BLEND);
    else glDisable(GL_BLEND);
}

extern "C" void __cdecl SlotLighting(void*, bool on)
{
    if (on) glEnable(GL_LIGHTING);
    else glDisable(GL_LIGHTING);
}

extern "C" void __cdecl SlotSeparateSpecular(void* self, bool on)
{
    if (!Field<bool>(self, 0xf1e)) return;
    glLightModeli(kLightModelColorControl, on ? kSeparateSpecularColor : kSingleColor);
}

extern "C" void __cdecl SlotLocalViewer(void*, bool on) { glLightModeli(GL_LIGHT_MODEL_LOCAL_VIEWER, on ? 1 : 0); }

extern "C" void __cdecl SlotFogMode(void*, int mode)
{
    if (mode == 0) {
        glDisable(GL_FOG);
        return;
    }
    glEnable(GL_FOG);
    glFogi(GL_FOG_MODE, FogMode(mode));
}

extern "C" void __cdecl SlotFogDensity(void*, float density) { glFogf(GL_FOG_DENSITY, density); }

extern "C" void __cdecl SlotFogRange(void*, float start, float end)
{
    glFogf(GL_FOG_START, start);
    glFogf(GL_FOG_END, end);
}

extern "C" void __cdecl SlotFogColor(void*, const Jet::Color* color)
{
    if (!color) return;
    const GLfloat value[4]{color->r, color->g, color->b, color->a};
    glFogfv(GL_FOG_COLOR, value);
}

extern "C" void __cdecl SlotColorMaterial(void*, int mode)
{
    if (mode == 0) {
        glDisable(GL_COLOR_MATERIAL);
        return;
    }
    GLenum face = GL_AMBIENT_AND_DIFFUSE;
    switch (mode) {
    case 1: face = GL_AMBIENT; break;
    case 2: face = GL_DIFFUSE; break;
    case 3: face = GL_SPECULAR; break;
    case 4: face = GL_EMISSION; break;
    case 5: face = GL_AMBIENT_AND_DIFFUSE; break;
    default: break;
    }
    glColorMaterial(GL_FRONT_AND_BACK, face);
    glEnable(GL_COLOR_MATERIAL);
}

bool UpdateColor(Jet::Color& old, const Jet::Color& color)
{
    if (old.r == color.r && old.g == color.g && old.b == color.b && old.a == color.a) return false;
    old = color;
    return true;
}

extern "C" void __cdecl SlotMaterial(void* self, const Jet::DisplayMaterial* material)
{
    auto& cache = Field<Jet::DisplayMaterial>(Field<void*>(self, 0x54), 0x260);
    if (UpdateColor(cache.ambient, material->ambient)) glMaterialfv(GL_FRONT, GL_AMBIENT, &material->ambient.r);
    if (UpdateColor(cache.diffuse, material->diffuse)) glMaterialfv(GL_FRONT, GL_DIFFUSE, &material->diffuse.r);
    if (UpdateColor(cache.specular, material->specular)) glMaterialfv(GL_FRONT, GL_SPECULAR, &material->specular.r);
    if (UpdateColor(cache.emissive, material->emissive)) glMaterialfv(GL_FRONT, GL_EMISSION, &material->emissive.r);
    const float power = material->power < 0 ? 0 : material->power > 128 ? 128 : material->power;
    if (cache.power != power) glMaterialf(GL_FRONT, GL_SHININESS, cache.power = power);
}

extern "C" void __cdecl SlotLightMode(void* self, int index, bool on)
{
    if (index < 0 || index >= Field<int>(self, 0x50)) return;
    const GLenum light = GL_LIGHT0 + index;
    if (on) glEnable(light);
    else glDisable(light);
}

extern "C" void __cdecl SlotLightState(void* self, int index, const Jet::DisplayLight* light)
{
    if (!light || index < 0 || index >= Field<int>(self, 0x50)) return;
    const GLenum id = GL_LIGHT0 + index;
    auto* cache = Field<unsigned char*>(Field<void*>(self, 0x54), 0x2b8) + index * 0x48;
    glLightfv(id, GL_AMBIENT, &light->GetAmbient().r);
    if (UpdateColor(Field<Jet::Color>(cache, 0x10), light->GetDiffuse()))
        glLightfv(id, GL_DIFFUSE, &light->GetDiffuse().r);
    if (UpdateColor(Field<Jet::Color>(cache, 0x20), light->GetSpecular()))
        glLightfv(id, GL_SPECULAR, &light->GetSpecular().r);
    if (light->GetLightType() == 3) {
        const auto* d = Jet::VCall<const float*>(light, 0x14);
        const GLfloat position[]{-0.0f - d[0], -0.0f - d[1], -0.0f - d[2], 0};
        glLightfv(id, GL_POSITION, position);
    } else {
        const auto* p = Jet::VCall<const float*>(light, 0x0c);
        const GLfloat position[]{p[0], p[1], p[2], 1};
        glLightfv(id, GL_POSITION, position);
        glLightfv(id, GL_SPOT_DIRECTION, Jet::VCall<const float*>(light, 0x14));
    }
    const auto set = [=](unsigned offset, GLenum param, float value) {
        auto& last = Field<float>(cache, offset);
        if (last != value) glLightf(id, param, last = value);
    };
    set(0x30, GL_CONSTANT_ATTENUATION, light->GetConstantAttenuation());
    set(0x34, GL_LINEAR_ATTENUATION, light->GetLinearAttenuation());
    set(0x38, GL_QUADRATIC_ATTENUATION, light->GetQuadraticAttenuation());
    set(0x3c, GL_SPOT_EXPONENT, light->GetSpotExponent());
    set(0x40, GL_SPOT_CUTOFF, light->GetSpotCutoff());
}

extern "C" void __cdecl SlotLightingUpdate(void*, const Jet::Matrix4* view) { glLoadMatrixf(view->m); }
extern "C" void __cdecl SlotEndLightingUpdate(void* self)
{
    glLoadMatrixf(Field<Jet::Matrix4>(Field<void*>(self, 0x54), 0x1dc).m);
}

extern "C" void __cdecl SlotGlobalAmbient(void*, const Jet::Color* color)
{
    if (!color) return;
    const GLfloat value[4]{color->r, color->g, color->b, color->a};
    glLightModelfv(GL_LIGHT_MODEL_AMBIENT, value);
}

extern "C" void __cdecl SlotPolygonOffset(void*, float factor, float units) { glPolygonOffset(factor, units); }

extern "C" void __cdecl SlotPolygonOffsetMode(void*, int mode, bool on)
{
    auto toggle = [on](GLenum cap) {
        if (on) glEnable(cap);
        else glDisable(cap);
    };
    static constexpr GLenum modes[]{GL_POLYGON_OFFSET_POINT, GL_POLYGON_OFFSET_LINE, GL_POLYGON_OFFSET_FILL};
    if (static_cast<unsigned>(mode) < 3) toggle(modes[mode]);
    else if (mode == 5)
        for (GLenum cap : modes) toggle(cap);
}

extern "C" void* __cdecl SlotCreateTexture(void* self)
{
    return new Jet::DisplayTextureOpenGL(static_cast<Jet::Display*>(self));
}

using Jet::StaticBuffer;
const void* BindIndices(VertexBufferManager* manager, const StaticBuffer* buffer, const void* indices,
                        unsigned count, bool dirty)
{
    if (!buffer) {
        GL::UnbindIndices();
        return indices;
    }
    unsigned first;
    return manager->UploadIndices(buffer, indices, count, dirty, &first);
}

bool Failed(const void* offset) { return offset == reinterpret_cast<const void*>(~uintptr_t{}); }

void __cdecl SlotDrawUser(void* self, const VertexType* type, int primitive, int primitives,
                          const void* vertices, int count)
{
    unsigned first;
    auto* manager = Buffers(self);
    if (primitives <= 0 || count <= 0 || !manager->UploadDynamicVertices(type, vertices, count, &first, true)) return;
    GL::UnbindIndices();
    glDrawArrays(Primitive(primitive), 0, count);
    manager->DrawComplete(*type);
}

void __cdecl SlotDrawBuffers(void* self, const VertexType*, int primitive, int, const StaticBuffer* vertices,
                             unsigned, unsigned, const StaticBuffer*, unsigned count, unsigned first, unsigned offset)
{
    glDrawElements(Primitive(primitive), count, GL_UNSIGNED_SHORT, reinterpret_cast<const void*>(offset + first * 2));
    Buffers(self)->DrawComplete(vertices);
}

void __cdecl SlotDrawStatic(void* self, const VertexType* type, int primitive, int, const void* vertices,
                            unsigned size, const void* indices, unsigned count, const StaticBuffer* vertexBuffer,
                            bool dirty, const StaticBuffer* indexBuffer, bool dirtyIndices)
{
    auto* manager = Buffers(self);
    unsigned first;
    if (!manager->UploadVertices(type, vertexBuffer, vertices, size, dirty, &first, true)) return;
    const void* start = BindIndices(manager, indexBuffer, indices, count, dirtyIndices);
    if (Failed(start)) return;
    glDrawElements(Primitive(primitive), count, GL_UNSIGNED_SHORT, start);
    manager->DrawComplete(vertexBuffer);
}

void __cdecl SlotDrawDynamic(void* self, const VertexType* type, int primitive, int, const void* vertices,
                             unsigned size, const void* indices, unsigned count)
{
    auto* manager = Buffers(self);
    unsigned first;
    if (!manager->UploadDynamicVertices(type, vertices, size, &first, true)) return;
    const void* start = manager->UploadDynamicIndices(indices, count, &first);
    if (Failed(start)) return;
    if (GL::ext.DrawRangeElements)
        GL::ext.DrawRangeElements(Primitive(primitive), 0, size, count, GL_UNSIGNED_SHORT, start);
    else
        glDrawElements(Primitive(primitive), count, GL_UNSIGNED_SHORT, start);
    manager->DrawComplete(*type);
}

void __cdecl SlotDrawMulti(void* self, const VertexType* type, int primitive, int, const StreamEntry* entries,
                           unsigned size, const void* indices, const StaticBuffer* indexBuffer, unsigned count, bool dirty)
{
    auto* manager = Buffers(self);
    unsigned first;
    if (!manager->UploadStreams(type, entries, size, &first, true)) return;
    const void* start = BindIndices(manager, indexBuffer, indices, count, dirty);
    if (Failed(start)) return;
    glDrawElements(Primitive(primitive), count, GL_UNSIGNED_SHORT, start);
    manager->DrawComplete(*type);
}

// 0xbb10: XTerm emits each position last, after all attributes at the same index.
void Immediate(const VertexType* type, int primitive, const void* vertices, const void* indices, unsigned count)
{
    auto* streams = type->GetStreamList();
    const unsigned streamCount = type->GetNumStreams();
    glBegin(Primitive(primitive));
    for (unsigned i = 0; i < count; ++i) {
        const unsigned index = indices ? static_cast<const unsigned short*>(indices)[i] : i;
        const GLfloat* position = nullptr;
        int components = 0;
        for (unsigned s = 0; s < streamCount; ++s) {
            const auto& stream = streams[s];
            const auto* data = static_cast<const GLubyte*>(vertices) + index * stream.stride;
            for (unsigned j = 0; j < stream.count; ++j) {
                const auto& item = stream.items[j];
                const auto* bytes = data + item.offset;
                const auto* value = reinterpret_cast<const GLfloat*>(bytes);
                const int kind = item.type;
                if (kind == 1) {
                    position = value;
                    components = item.count;
                } else if (kind == 2) glColor4ubv(bytes);
                else if (kind == 3 && GL::ext.SecondaryColor3ubv) GL::ext.SecondaryColor3ubv(bytes);
                else if (kind == 4) glNormal3fv(value);
                else if (kind >= 15 && kind <= 22 && item.count >= 1 && item.count <= 4) {
                    if (auto set = GL::ext.MultiTexCoord[item.count - 1]) set(kTexture0 + kind - 15, value);
                } else if ((kind >= 5 && kind <= 13) || kind >= 23) {
                    const GLuint slot = kind >= 23 ? kind - 23 : kind < 10 ? 1 : 6;
                    if (item.dataType == 8 && GL::ext.VertexAttrib4Nubv) GL::ext.VertexAttrib4Nubv(slot, bytes);
                    if (item.dataType == 7 && item.count >= 1 && item.count <= 4)
                        if (auto set = GL::ext.VertexAttrib[item.count - 1]) set(slot, value);
                }
            }
        }
        if (components == 2) glVertex2fv(position);
        if (components == 3) glVertex3fv(position);
        if (components == 4) glVertex4fv(position);
    }
    glEnd();
}

void __cdecl XTermUser(void* self, const VertexType* type, int primitive, int primitives, const void* data, int count)
{
    if (Field<bool>(self, 0xf9d)) SlotDrawUser(self, type, primitive, primitives, data, count);
    else if (count > 0) Immediate(type, primitive, data, nullptr, count);
}

void __cdecl XTermStatic(void* self, const VertexType* type, int primitive, int primitives, const void* data,
                         unsigned size, const void* indices, unsigned count, const StaticBuffer* buffer, bool dirty,
                         const StaticBuffer* indexBuffer, bool dirtyIndices)
{
    if (Field<bool>(self, 0xf9d))
        SlotDrawStatic(self, type, primitive, primitives, data, size, indices, count, buffer, dirty, indexBuffer, dirtyIndices);
    else Immediate(type, primitive, data, indices, count);
}

void __cdecl XTermDynamic(void* self, const VertexType* type, int primitive, int primitives, const void* data,
                          unsigned size, const void* indices, unsigned count)
{
    if (Field<bool>(self, 0xf9d)) SlotDrawDynamic(self, type, primitive, primitives, data, size, indices, count);
    else Immediate(type, primitive, data, indices, count);
}

void __cdecl XTermMulti(void* self, const VertexType* type, int primitive, int primitives, const StreamEntry* entries,
                        unsigned size, const void* indices, const StaticBuffer* buffer, unsigned count, bool dirty)
{
    if (Field<bool>(self, 0xf9d)) SlotDrawMulti(self, type, primitive, primitives, entries, size, indices, buffer, count, dirty);
}

bool __cdecl SlotSetupPass(void* self, const VertexType* type, const StreamEntry* entries, unsigned size,
                           const StaticBuffer* buffer, const void* indices, unsigned count, bool dirty)
{
    auto* manager = Buffers(self);
    unsigned first;
    auto& last = Field<const StaticBuffer*>(self, 0xf98);
    last = nullptr;
    if (!manager->UploadStreams(type, entries, size, &first, true)) return false;
    last = entries[0].buffer;
    auto& start = Field<const void*>(self, 0xf70);
    start = BindIndices(manager, buffer, indices, count, dirty);
    if (Failed(start)) return false;
    Field<unsigned>(self, 0xf6c) = count;
    return true;
}

extern "C" void __cdecl SlotDrawPass(void* self, int primitive, int)
{
    glDrawElements(Primitive(primitive), Field<unsigned>(self, 0xf6c), GL_UNSIGNED_SHORT,
                   Field<const void*>(self, 0xf70));
}

extern "C" bool __cdecl SlotEndPass(void* self)
{
    if (drawComplete) Buffers(self)->DrawComplete(Field<const StaticBuffer*>(self, 0xf98));
    Field<const Jet::StaticBuffer*>(self, 0xf98) = nullptr;
    return true;
}

void __cdecl SlotMultisample(void*, bool on)
{
    (on ? glEnable : glDisable)(0x809d);
}

void __cdecl SlotVertexWeights(void*, bool on)
{
    (on ? glEnable : glDisable)(0x8509);
}

void __cdecl SlotAlphaCoverage(void* self, bool on)
{
    if (!VCall<bool>(self, 0x1c, 6)) return;
    (on ? glEnable : glDisable)(0x809e);
    auto& flags = Field<unsigned char>(Field<void*>(self, 0x54), 0xa0);
    flags = (flags & 0x7f) | (on << 7);
}

void __cdecl SlotZBias(void* self, bool on)
{
    auto& previous = Field<bool>(self, 0x68);
    if (previous == on) return;
    previous = on;
    VCall<void>(self, 0x238, 2, on);
}

const Jet::DisplayDescriptorOpenGL* __cdecl SlotDescriptor(void* self)
{
    return &Field<Jet::DisplayDescriptorOpenGL>(self, kDescriptorOffset);
}

// ---- plugin instance table and display factory ----------------------------------------------

using namespace Jet::DisplayRtti;
extern const Hierarchy refClass, pluginClass, displayClass, glClass, xClass;
const Base ref{&typeid(Jet::ReferenceCount), 0, 0, -1, 0, 0x40, &refClass};
const Base plugin{&typeid(Jet::PluginInstance), 1, 0, -1, 0, 0x40, &pluginClass};
const Base pluginRef{ref.type, 0, 0, 0, 4, 0x50, &refClass};
const Base displayRef{ref.type, 0, 0, 4, 4, 0x50, &refClass};
const Base displayPlugin{plugin.type, 1, 4, -1, 0, 0x40, &pluginClass};
const Base displayBase{&typeid(Jet::Display), 2, 0, -1, 0, 0x40, &displayClass};
const Base glBase{&typeid(Jet::DisplayOpenGL), 3, 0, -1, 0, 0x40, &glClass};
const Base xBase{&typeid(Jet::DisplayOpenGLXTerm), 4, 0, -1, 0, 0x40, &xClass};
const Base* const refBases[]{&ref};
const Base* const pluginBases[]{&plugin, &pluginRef};
const Base* const bases[]{&xBase, &glBase, &displayBase, &displayPlugin, &displayRef};
const Hierarchy refClass{0, 0, 1, refBases}, pluginClass{0, 0, 2, pluginBases};
const Hierarchy displayClass{0, 0, 3, bases + 2}, glClass{0, 0, 4, bases + 1}, xClass{0, 0, 5, bases};
const Locator primary{0, 0, 0, glBase.type, &glClass}, secondary{0, 0xfa0, 4, glBase.type, &glClass};
const Locator primaryX{0, 0, 0, xBase.type, &xClass}, secondaryX{0, 0xfa4, 4, xBase.type, &xClass};

using Dtor = void(__thiscall*)(void*);
extern "C" Dtor GlDisplayDtor, GlReferenceDtor;
extern "C" void (__cdecl* GlDeletePlugin)(void*);
#pragma comment(linker, "/alternatename:_GlDisplayDtor=__imp_??1Display@Jet@@MAE@XZ")
#pragma comment(linker, "/alternatename:_GlReferenceDtor=__imp_??1ReferenceCount@Jet@@MAE@XZ")
#pragma comment(linker, "/alternatename:_GlDeletePlugin=__imp_?DeleteThis@PluginInstance@Jet@@MBAXXZ")

template<unsigned Offset>
void __cdecl DeleteInstance(unsigned char* base)
{
    GlDeletePlugin(base - (Offset - 0x10) - Field<int>(base - 4, 0));
}

template<unsigned Offset>
void* __fastcall DeleteDisplay(unsigned char* base, void*, unsigned flags)
{
    using namespace Jet;
    base -= Field<int>(base - 4, 0);
    auto* d = base - Offset;
    if (Field<void*>(d, 0xf38)) reinterpret_cast<Display*>(d)->SetRenderTarget(nullptr, 0);
    if (auto* manager = Buffers(d)) {
        auto* plugin = reinterpret_cast<PluginInstance*>(Bytes(manager) + 0x78);
        static_cast<ReferenceCount*>(plugin)->ReleaseReference();
        Field<void*>(d, 0x20c) = nullptr;
    }
    VCall<void>(d, 0x30);
    auto* iface = Interface(d);
    const auto rc = wglGetCurrentContext();
    if (Field<GLuint>(d, 0xf14) && rc && (!iface || rc == iface->RenderContext()))
        glDeleteTextures(2, &Field<GLuint>(d, 0xf14));
    delete Field<GLDisplayContext*>(d, 0xf68);
    delete iface;
    Field<DisplayDescriptorOpenGL>(d, kDescriptorOffset).~DisplayDescriptorOpenGL();
    Field<PString>(d, 0xf64).~PString();
    Field<PString>(d, 0xf60).~PString();
    GlDisplayDtor(d + 0xf04);
    GlReferenceDtor(base);
    if (flags & 1) Alloc::Delete(d);
    return d;
}

template<unsigned Offset>
Table<2> ReferenceTable(const Locator& locator)
{
    return {&locator, {reinterpret_cast<void*>(&DeleteInstance<Offset>), reinterpret_cast<void*>(&DeleteDisplay<Offset>)}};
}

Jet::CGShaderLoader* __cdecl SlotCreateShaderLoader(void*) { return CreateShaderLoaderOpenGL(); }

void BuildTable(void** g_vtable, bool xterm)
{
    auto* base = reinterpret_cast<void**>(GetProcAddress(RsModule(), "??_7Display@Jet@@6B01@@"));
    std::memcpy(g_vtable, base, 152 * sizeof(void*));
    GL::InstallFormatSlots(g_vtable);
    GL::InstallModeSlots(g_vtable, xterm);
    GL::InstallDeviceSlots(g_vtable);
    GL::InstallTransformSlots(g_vtable);
    GL::InstallReadbackSlots(g_vtable);
    GL::InstallVertexProgramSlots(g_vtable);
    GL::InstallTextureCombinerSlots(g_vtable);

    g_vtable[0x00 / 4] = reinterpret_cast<void*>(xterm ? SlotInitXTerm : SlotInit);
    g_vtable[0x18 / 4] = reinterpret_cast<void*>(&SlotName);
    g_vtable[0x34 / 4] = reinterpret_cast<void*>(xterm ? SlotOpenXTerm : SlotOpen);
    g_vtable[0x38 / 4] = reinterpret_cast<void*>(&SlotVertexFormat);
    g_vtable[0x3c / 4] = g_vtable[0x40 / 4] = reinterpret_cast<void*>(&SlotIgnored);
    g_vtable[0x44 / 4] = reinterpret_cast<void*>(&SlotBeginFrame);
    g_vtable[0x48 / 4] = reinterpret_cast<void*>(&SlotEndFrame);
    g_vtable[0x60 / 4] = g_vtable[0x64 / 4] = reinterpret_cast<void*>(&SlotIgnored);
    GL::InstallTextureSlots(g_vtable);
    g_vtable[0x94 / 4] = reinterpret_cast<void*>(&SlotEndLightingUpdate);
    g_vtable[0x98 / 4] = reinterpret_cast<void*>(&SlotCreateTexture);
    g_vtable[0xd0 / 4] = reinterpret_cast<void*>(&SlotClear);
    g_vtable[0xb0 / 4] = reinterpret_cast<void*>(&GL::CreateSharedContext);
    g_vtable[0xb8 / 4] = reinterpret_cast<void*>(&GL::CopyRenderTarget);
    g_vtable[0xe4 / 4] = reinterpret_cast<void*>(xterm ? XTermUser : SlotDrawUser);
    g_vtable[0xe8 / 4] = reinterpret_cast<void*>(&SlotDrawBuffers);
    g_vtable[0xec / 4] = reinterpret_cast<void*>(xterm ? XTermStatic : SlotDrawStatic);
    g_vtable[0xf0 / 4] = reinterpret_cast<void*>(xterm ? XTermDynamic : SlotDrawDynamic);
    g_vtable[0xf4 / 4] = reinterpret_cast<void*>(xterm ? XTermMulti : SlotDrawMulti);
    g_vtable[0xf8 / 4] = reinterpret_cast<void*>(&SlotDrawPass);
    g_vtable[0xfc / 4] = reinterpret_cast<void*>(&SlotSetupPass);
    g_vtable[0x100 / 4] = reinterpret_cast<void*>(&SlotEndPass);
    g_vtable[0x14c / 4] = reinterpret_cast<void*>(&SlotIgnored);
    g_vtable[0x150 / 4] = reinterpret_cast<void*>(&SlotDescriptor);
    g_vtable[0x154 / 4] = reinterpret_cast<void*>(&SlotCreateShaderLoader);
    g_vtable[0x158 / 4] = reinterpret_cast<void*>(&SlotAlphaCoverage);
    g_vtable[0x160 / 4] = reinterpret_cast<void*>(&SlotZBias);
    g_vtable[0x18c / 4] = reinterpret_cast<void*>(&SlotWireframe);
    g_vtable[0x190 / 4] = reinterpret_cast<void*>(&SlotViewport);
    g_vtable[0x194 / 4] = reinterpret_cast<void*>(&SlotScissor);
    g_vtable[0x198 / 4] = reinterpret_cast<void*>(&SlotScissorMode);
    g_vtable[0x1a0 / 4] = reinterpret_cast<void*>(&SlotClearColor);
    g_vtable[0x1a4 / 4] = reinterpret_cast<void*>(&SlotClearDepth);
    g_vtable[0x1a8 / 4] = reinterpret_cast<void*>(&SlotClearStencil);
    g_vtable[0x1ac / 4] = reinterpret_cast<void*>(&SlotMask);
    g_vtable[0x1b0 / 4] = reinterpret_cast<void*>(&SlotDepthFunction);
    g_vtable[0x1b4 / 4] = reinterpret_cast<void*>(&SlotDepthTest);
    g_vtable[0x1b8 / 4] = reinterpret_cast<void*>(&SlotDepthClamp);
    g_vtable[0x1bc / 4] = reinterpret_cast<void*>(&SlotStencilTest);
    g_vtable[0x1c0 / 4] = reinterpret_cast<void*>(&SlotStencilMask);
    g_vtable[0x1c4 / 4] = reinterpret_cast<void*>(&SlotStencilFunction);
    g_vtable[0x1c8 / 4] = reinterpret_cast<void*>(&SlotStencilOperation);
    g_vtable[0x1cc / 4] = reinterpret_cast<void*>(&SlotStencilSetup);
    g_vtable[0x1d0 / 4] = reinterpret_cast<void*>(&Jet::DisplayTextureOpenGL::SetRenderTarget);
    g_vtable[0x1d4 / 4] = reinterpret_cast<void*>(&SlotMultisample);
    g_vtable[0x1d8 / 4] = reinterpret_cast<void*>(&SlotCullMode);
    g_vtable[0x1dc / 4] = reinterpret_cast<void*>(&SlotBlendFunction);
    g_vtable[0x1e0 / 4] = reinterpret_cast<void*>(&SlotBlendEquation);
    g_vtable[0x1e4 / 4] = reinterpret_cast<void*>(&SlotAlphaTest);
    g_vtable[0x1e8 / 4] = reinterpret_cast<void*>(&SlotAlphaFunction);
    g_vtable[0x1ec / 4] = reinterpret_cast<void*>(&SlotAlphaBlend);
    g_vtable[0x1f0 / 4] = reinterpret_cast<void*>(&SlotLighting);
    g_vtable[0x1f4 / 4] = reinterpret_cast<void*>(&SlotSeparateSpecular);
    g_vtable[0x1f8 / 4] = reinterpret_cast<void*>(&SlotLocalViewer);
    g_vtable[0x1fc / 4] = reinterpret_cast<void*>(&SlotFogMode);
    g_vtable[0x200 / 4] = reinterpret_cast<void*>(&SlotFogDensity);
    g_vtable[0x204 / 4] = reinterpret_cast<void*>(&SlotFogRange);
    g_vtable[0x208 / 4] = reinterpret_cast<void*>(&SlotFogColor);
    g_vtable[0x20c / 4] = reinterpret_cast<void*>(&SlotColorMaterial);
    g_vtable[0x210 / 4] = reinterpret_cast<void*>(&SlotVertexWeights);
    g_vtable[0x21c / 4] = reinterpret_cast<void*>(&SlotMaterial);
    g_vtable[0x224 / 4] = reinterpret_cast<void*>(&SlotLightMode);
    g_vtable[0x228 / 4] = reinterpret_cast<void*>(&SlotLightingUpdate);
    g_vtable[0x22c / 4] = reinterpret_cast<void*>(&SlotLightState);
    g_vtable[0x230 / 4] = reinterpret_cast<void*>(&SlotGlobalAmbient);
    g_vtable[0x234 / 4] = reinterpret_cast<void*>(&SlotPolygonOffset);
    g_vtable[0x238 / 4] = reinterpret_cast<void*>(&SlotPolygonOffsetMode);
}

}  // namespace

namespace Jet {

bool GL::InitializeContext(void* display, const Options* options)
{
    if (!Interface(display)) Field<unsigned long>(display, 0xf74) = Thread::GetCurrentId();
    if (!VCall<bool>(display, 0x264, options)) return false;
    auto* context = Field<void*>(display, 0xf68);
    InitializeArrays(display, context);
    if (Field<bool>(display, 0x211) && !VCall<bool>(display, 0x27c, options)) Field<bool>(display, 0x211) = false;
    if (!VCall<bool>(display, 0x278, options)) Field<bool>(display, 0x212) = false;
    if (Interface(display)) VCall<bool>(display, 0x174, context, true, true, options);
    else VCall<void>(display, 0x23c, options);
    InitializeDefaults(display);
    return true;
}

void GL::ConstructState(void* context)
{
    ::new (context) GLDisplayContext;
}

void GL::DestructState(void* context)
{
    static_cast<GLDisplayContext*>(context)->~GLDisplayContext();
}

void* __cdecl CreateDisplayObject(bool xterm)
{
    static const auto standard = ReferenceTable<0xfa0>(secondary);
    static const auto remote = ReferenceTable<0xfa4>(secondaryX);
    static Table<161> tables[]{{&primary}, {&primaryX}};
    static const bool built = [] {
        BuildTable(tables[0].slots, false);
        BuildTable(tables[1].slots, true);
        return true;
    }();

    const int size = xterm ? kDisplayObjectSize : 0xfa8;
    const int vbase = xterm ? 0xfa0 : 0xf9c;
    auto* const pluginTable = xterm ? remote.slots : standard.slots;
    const int* const vbtable = xterm ? g_vbtableXTerm : g_vbtableBase;

    auto* object = static_cast<unsigned char*>(Alloc::New(size));
    if (!object) return nullptr;
    std::memset(object, 0, size);

    Field<const int*>(object, 4) = vbtable;

    // Display::Display(bool createContext = false, bool mostDerived = false)
    using Ctor = void*(__thiscall*)(void*, bool, int);
    Sym<Ctor>(RsModule(), "??0Display@Jet@@IAE@_N@Z")(object, false, 0);

    Field<void*>(object, 0) = tables[xterm].slots;
    Field<int>(object, vbase) = 0;
    Field<void* const*>(object, vbase + 4) = pluginTable;
    Field<unsigned>(object, vbase + 8) = 1;

    auto* context = new GLDisplayContext;
    Field<void*>(object, 0x54) = context;
    Field<void*>(object, 0xf68) = context;

    ::new (object + 0xf60) PString("None");
    ::new (object + 0xf64) PString();
    ::new (object + kDescriptorOffset) DisplayDescriptorOpenGL();
    Field<bool>(object, 0xf04) = true;
    Field<int>(object, 0xf10) = -1;
    Field<float>(object, 0xf20) = 1.0f;
    Field<float>(object, 0xf24) = 1.0f;
    return object;
}

void __cdecl DestroyDisplayObject(void* display)
{
    if (!display) return;
    const int offset = Field<const int*>(display, 4)[1] + 4;
    auto* base = Bytes(display) + offset;
    using Delete = void*(__thiscall*)(void*, unsigned);
    Field<Delete*>(base, 0)[1](base, 1);
}

template<>
Display* __cdecl PluginFactoryOf<DisplayOpenGL, Display>::CreateInstance() const
{
    auto* d = static_cast<Display*>(CreateDisplayObject(false));
    if (d) AssignFactory(reinterpret_cast<PluginInstance*>(Bytes(d) + 4));
    return d;
}

template<>
Display* __cdecl PluginFactoryOf<DisplayOpenGLXTerm, Display>::CreateInstance() const
{
    auto* d = static_cast<Display*>(CreateDisplayObject(true));
    if (d) AssignFactory(reinterpret_cast<PluginInstance*>(Bytes(d) + 4));
    return d;
}

extern "C" void __cdecl JetGetPluginsRenderOpenGL()
{
    UId const parent("6174F22A-5087-4ec6-B82F-1C98A354777A");
    UId const baseId("0C74D616-2160-4eda-8F08-4B9EE42A7C78");
    UId const xtermId("A17C47F6-56FA-42c0-AC20-284C75D848DB");
    new PluginFactoryOf<DisplayOpenGL, Display>(PString("StdOpenGL"), baseId, parent);
    new PluginFactoryOf<DisplayOpenGLXTerm, Display>(PString("XTermOpenGL"), xtermId, parent);
    GL::RegisterBufferManagers();
    GL::RegisterVertexPrograms();
    GL::RegisterTextureCombiners();
}

}  // namespace Jet
