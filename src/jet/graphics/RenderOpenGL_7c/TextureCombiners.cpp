#include "TextureCombiners.h"
#include "CombinerInternal.h"
#include "DisplayInterface.h"

#include <cstring>

namespace Jet {
using namespace GL::Combiner;

namespace GL {
namespace {
const UId group("F497B7C7-29B9-4248-A5BD-32DB30B601BA");
using Plugin = TextureCombinerOpenGLPlugin;

struct CombinerLookup : PluginBase {
    static TextureCombiner* __cdecl Create(Display* display)  // 0x2200, 0x18ea0
    {
        PluginType* type = nullptr;
        if (LookupPluginType(&type, group, Field<PString>(display, 0xf64)).code) return nullptr;
        auto* plugin = static_cast<PluginFactoryBase<Plugin>*>(type)->CreateInstance();
        if (plugin && !plugin->Init()) {
            plugin->ReleaseReference();
            plugin = nullptr;
        }
        type->ReleaseReference();
        if (plugin) plugin->SetDisplay(display);
        return plugin;
    }
};

bool __cdecl SelectCombiner(Display* display, const Options*)  // 0x2980
{
    const auto* api = Field<DisplayInterfaceOpenGL*>(display, 0xf00);
    const auto supports = [api](const char* name) {
        return api ? api->IsExtensionSupported(name) : IsSupported(name);
    };
    Field<PString>(display, 0xf64) = PString(supports("GL_ARB_fragment_program") ? "ARB" :
                                           supports("GL_ATI_fragment_shader") ? "ATI" : "NVidia");
    return true;
}
}  // namespace

void RegisterTextureCombiners()  // 0xf3e0..0xf79f
{
    new PluginFactoryOf<TextureCombinerOpenGLNV, Plugin>(PString("NVidia"),
        UId("8BD13D95-0C91-466e-935E-1F65A433E00C"), group);
    new PluginFactoryOf<TextureCombinerOpenGLATI, Plugin>(PString("ATI"),
        UId("B2D34E3F-4975-4eb9-8997-62F9EDCABEB7"), group);
    new PluginFactoryOf<TextureCombinerOpenGLNVfp, Plugin>(PString("NVfp"),
        UId("F2C4E534-7E53-4143-B937-6E350D8ACB9F"), group);
    new PluginFactoryOf<TextureCombinerOpenGLARB, Plugin>(PString("ARB"),
        UId("ABC4E53C-DE53-34FF-B136-5E150F8AC12C"), group);
}

void InstallTextureCombinerSlots(void** table)
{
    table[0x13c / 4] = reinterpret_cast<void*>(&CombinerLookup::Create);
    table[0x278 / 4] = reinterpret_cast<void*>(&SelectCombiner);
}

Vector4 Combiner::Literal(const Line& line)
{
    Vector4 value;
    std::memcpy(&value, &line.field18, sizeof value);
    return value;
}
}  // namespace GL

const char* TextureCombinerOpenGLPlugin::NativeText(const PString& name, const char* text)
{
    const char* start = std::strchr(text, '!');
    if (start) SetProgramName(name);
    return start;
}

bool TextureCombinerOpenGLPlugin::BindProgram(GLenum target, GLuint id) const
{
    if (!id || !glDisplay) return false;
    if (Current() != this) {
        static const auto arb = Proc<void, GLenum, GLuint>("glBindProgramARB");
        static const auto nv = Proc<void, GLenum, GLuint>("glBindProgramNV");
        const auto bind = target == arbTarget ? arb : nv;
        if (!bind) return false;
        bind(target, id);
        Current() = this;
    }
    return true;
}

bool TextureCombinerOpenGLPlugin::SetLocal(GLenum target, GLuint id, int index, const Vector4& value)
{
    static const auto set = Proc<void, GLenum, GLuint, const GLfloat*>("glProgramLocalParameter4fvARB");
    if (!set || !BindProgram(target, id)) return false;
    set(target, index, &value.x);
    return true;
}

GLuint TextureCombinerOpenGLPlugin::UploadNV(const char* text)  // 0x16110, 0x18160
{
    if (!text || !GL::IsSupported("GL_NV_fragment_program")) return 0;
    static const auto gen = Proc<void, GLsizei, GLuint*>("glGenProgramsNV");
    static const auto load = Proc<void, GLenum, GLuint, GLsizei, const GLubyte*>("glLoadProgramNV");
    if (!gen || !load) return 0;
    GLuint id = 0;
    glGetError();
    gen(1, &id);
    load(nvTarget, id, static_cast<GLsizei>(std::strlen(text)), reinterpret_cast<const GLubyte*>(text));
    if (glGetError() == GL_NO_ERROR) return id;
    DeleteProgram(nvTarget, id);
    return 0;
}

void TextureCombinerOpenGLPlugin::DeleteProgram(GLenum target, GLuint id)
{
    if (!id) return;
    static const auto arb = Proc<void, GLsizei, const GLuint*>("glDeleteProgramsARB");
    static const auto nv = Proc<void, GLsizei, const GLuint*>("glDeleteProgramsNV");
    if (auto remove = target == arbTarget ? arb : nv) remove(1, &id);
}
}  // namespace Jet
