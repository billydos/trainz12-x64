// Unit U5a (wave 5, final): the material exports that wave 4 left forwarded.
//
// The data exports are the compiler's own tables and objects now: every concrete class is declared completely in
// Render3DCoreMaterials.h, so this file's destructor and operator== definitions make the compiler emit the class's
// two vftables, its vbtable, its RTTI and the two static strings plus the UID. The constructors in
// MaterialLifetime.cpp/MaterialPlugins.cpp install those same local tables (looked up in this module by export name,
// which is also what GetProcAddress returns to the outside).
//
// The behaviour below follows the U5a assembly: the same member offsets, the same U4 cache APIs, the same RenderSystem
// calls and the same x87/SSE orders. The plugin factories own the static color/alpha pairs built by RenderSystem.
#include <jet/Geometry.h>
#include <jet/Render3DCoreCamera.h>
#include <jet/Render3DCoreCaches.h>
#include <jet/Render3DCoreMaterials.h>
#include <jet/RenderTypes.h>
#include <jet/RenderSystem.h>
#include <jet/VCall.h>

#include <windows.h>

#include <cstddef>

namespace Jet {

namespace {

template <class T>
T& Field(void* p, unsigned offset)
{
    return *reinterpret_cast<T*>(static_cast<unsigned char*>(p) + offset);
}
template <class T>
const T& Field(const void* p, unsigned offset)
{
    return *reinterpret_cast<const T*>(static_cast<const unsigned char*>(p) + offset);
}

HMODULE ThisModule()
{
    static HMODULE module = [] {
        HMODULE h = nullptr;
        GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCSTR>(&ThisModule), &h);
        return h;
    }();
    return module;
}

template <class F>
F Proc(HMODULE module, const char* name)
{
    return module ? reinterpret_cast<F>(GetProcAddress(module, name)) : nullptr;
}

void ReleaseCache(void* cache)
{
    if (!cache) return;
    void* const vbptr = Field<void*>(cache, 0xc);
    const int delta = *reinterpret_cast<int*>(static_cast<unsigned char*>(vbptr) + 4);
    reinterpret_cast<ReferenceCount*>(static_cast<unsigned char*>(cache) + 0xc + delta)->ReleaseReference();
}

void ReferencelessNoop() {}

// Display/Texture virtual slots the project headers do not name.
template <class R, class... A>
R Slot(const void* object, unsigned offset, A... args)
{
    using F = R(__cdecl*)(const void*, A...);
    return (*reinterpret_cast<F* const*>(object))[offset / sizeof(void*)](object, args...);
}

using ResultPtr = Material::Result*;

// The 0x14-byte ring blocks of GenericShaderMaterial: {next, prev, count, items[]} with {int type, Texture*} items.
void FreeTextureRing(void* headSlot)
{
    unsigned char* const head = static_cast<unsigned char*>(headSlot);
    void* const first = *reinterpret_cast<void**>(head);
    if (!first) return;
    *reinterpret_cast<void**>(head) = nullptr;
    unsigned char* block = static_cast<unsigned char*>(first);
    for (;;) {
        unsigned char* const next = *reinterpret_cast<unsigned char**>(block);
        const unsigned int count = *reinterpret_cast<unsigned int*>(block + 8);
        for (unsigned int i = 0; i < count; ++i) {
            Texture* const texture = *reinterpret_cast<Texture**>(block + 0x10 + i * 8);
            if (texture) texture->ReleaseReference();
        }
        Alloc::Delete(block);
        block = next;
        if (!block || block == first) break;
    }
}

}  // namespace

// ---------------------------------------------------------------------------------------------------------------
// Static data. The strings and GUIDs are the ones the original's module initialisers pass to PStringCache::Create
// and UId::UId (0x1007a000..), so every PString points at the same interned node the original's static would.

const PString NoTextureMaterial::DECORATED_TYPE("m.notex");
const PString NoTextureMaterial::UNDECORATED_TYPE("notex");
const UId NoTextureMaterial::UID("F9DE4A98-FDF1-459b-BBD4-F4BD2FD034EB");

const PString OneTextureMaterial::DECORATED_TYPE("m.onetex");
const PString OneTextureMaterial::UNDECORATED_TYPE("onetex");
const UId OneTextureMaterial::UID("45DBFE90-6DE6-46dd-B37F-F3F0A471E068");

const PString OneTextureNoAlphaMaterial::DECORATED_TYPE("m.onetexnoalpha");
const PString OneTextureNoAlphaMaterial::UNDECORATED_TYPE("onetexnoalpha");
const UId OneTextureNoAlphaMaterial::UID("45DBFE90-6DE6-46dd-B37F-F3F0A471E178");

const PString BillboardMaterial::DECORATED_TYPE("m.billboard");
const PString BillboardMaterial::UNDECORATED_TYPE("billboard");
const UId BillboardMaterial::UID("822E6580-52B3-11d5-9AEF-0001025364B8");

const PString ColorOneTextureMaterial::DECORATED_TYPE("m.coloronetex");
const PString ColorOneTextureMaterial::UNDECORATED_TYPE("coloronetex");
const UId ColorOneTextureMaterial::UID("5831FE90-AFE6-7DEE-B37F-1561A476E049");

const PString AutoTexMaterial::DECORATED_TYPE("m.autotex");
const PString AutoTexMaterial::UNDECORATED_TYPE("autotex");
const UId AutoTexMaterial::UID("F6178437-1CFB-4212-82C2-912C37D23D20");

const PString MVHSelectMaterial::DECORATED_TYPE("m.mvhselect");
const PString MVHSelectMaterial::UNDECORATED_TYPE("mvhselect");
const UId MVHSelectMaterial::UID("A5DB7890-34E6-46EE-AA7F-13F9A471E065");

const PString ReflectiveMaterial::DECORATED_TYPE("m.reflect");
const PString ReflectiveMaterial::UNDECORATED_TYPE("reflect");
const UId ReflectiveMaterial::UID("F1AA4E1B-761A-40dd-89E4-B2B13F9B679B");

const PString GlossMaterial::DECORATED_TYPE("m.gloss");
const PString GlossMaterial::UNDECORATED_TYPE("gloss");
const UId GlossMaterial::UID("2F5C2951-4808-493b-ACF5-2E9D26963B05");

const PString GenericShaderMaterial::DECORATED_TYPE("m.shader");
const PString GenericShaderMaterial::UNDECORATED_TYPE("shader");
const UId GenericShaderMaterial::UID("54FB9F73-172E-4d01-852E-20D3D96D93C7");

// ---------------------------------------------------------------------------------------------------------------
// operator==: the exported bodies live in MaterialOps.cpp; the members exist so the compiler emits the class vtable
// with a real address in slot 1 (the .def still exports the free function under the original name).

namespace U5a2 {
bool eq_NoTexture(const void*, const Material*);
bool eq_OneTexture(const void*, const Material*);
bool eq_OneTextureNoAlpha(const void*, const Material*);
bool eq_Billboard(const void*, const Material*);
bool eq_ColorOneTexture(const void*, const Material*);
bool eq_AutoTex(const void*, const Material*);
bool eq_MVHSelect(const void*, const Material*);
bool eq_Reflective(const void*, const Material*);
bool eq_Gloss(const void*, const Material*);
bool eq_GenericShader(const void*, const Material*);
Material::Result* OneTexture_set_texture_db(void*, Material::Result*, int, const ResourceDatabase*, const PString*, float,
                                            const void*);
Material::Result* OneTexture_set_texture_ref(void*, Material::Result*, int, const AutoReference<Texture>*, float);
Material::Result* OneTextureNoAlpha_set_texture_db(void*, Material::Result*, int, const ResourceDatabase*, const PString*, float,
                                                   const void*);
Material::Result* OneTextureNoAlpha_set_texture_ref(void*, Material::Result*, int, const AutoReference<Texture>*, float);
void OneTexture_duplicate_texture(void*, Material::Result*, int);
Material::Result* Reflective_set_texture_db(void*, Material::Result*, int, const ResourceDatabase*, const PString*, float,
                                            const void*);
Material::Result* Reflective_set_texture_ref(void*, Material::Result*, int, const AutoReference<Texture>*, float);
void Reflective_duplicate_texture(void*, Material::Result*, int);
void GenericShader_duplicate_texture(void*, Material::Result*, int);
Texture* GenericShader_get_texture(void*, int);
void GenericShader_activate(void*, int);
void GenericShader_set_resource_priority(void*, float);
void GenericShader_set_display_state(const void*, Display*);
void GenericShader_clear_display_state(const void*, Display*);
void GenericShader_bind(void*, Display*, ViewPort*, unsigned int);
void GenericShader_unbind(void*, Display*, ViewPort*, unsigned int);
bool supported_AutoTex(const void*, Display*, PString*);
bool supported_Reflective(const void*, Display*, PString*);
void InitOneTextureFields(void*, MaterialManager*);
unsigned int Reflective_get_num_passes(const void*);
void Reflective_change_tex_gen(const void*, Display*, bool);
Material* create_NoTexture(const void*);
Material* create_OneTexture(const void*);
Material* create_OneTextureNoAlpha(const void*);
Material* create_Billboard(const void*);
Material* create_ColorOneTexture(const void*);
Material* create_AutoTex(const void*);
Material* create_MVHSelect(const void*);
Material* create_Reflective(const void*);
Material* create_Gloss(const void*);
Material* create_GenericShader(const void*);
}  // namespace U5a2

Material* __cdecl NoTextureMaterial::CreateInstance() const
{
    return U5a2::create_NoTexture(this);
}
Material* __cdecl OneTextureMaterial::CreateInstance() const
{
    return U5a2::create_OneTexture(this);
}
Material* __cdecl OneTextureNoAlphaMaterial::CreateInstance() const
{
    return U5a2::create_OneTextureNoAlpha(this);
}
Material* __cdecl BillboardMaterial::CreateInstance() const
{
    return U5a2::create_Billboard(this);
}
Material* __cdecl ColorOneTextureMaterial::CreateInstance() const
{
    return U5a2::create_ColorOneTexture(this);
}
Material* __cdecl AutoTexMaterial::CreateInstance() const
{
    return U5a2::create_AutoTex(this);
}
Material* __cdecl MVHSelectMaterial::CreateInstance() const
{
    return U5a2::create_MVHSelect(this);
}
Material* __cdecl ReflectiveMaterial::CreateInstance() const
{
    return U5a2::create_Reflective(this);
}
Material* __cdecl GlossMaterial::CreateInstance() const
{
    return U5a2::create_Gloss(this);
}
Material* __cdecl GenericShaderMaterial::CreateInstance() const
{
    return U5a2::create_GenericShader(this);
}

bool __cdecl NoTextureMaterial::operator==(const Material& other) const
{
    return U5a2::eq_NoTexture(this, &other);
}
bool __cdecl OneTextureMaterial::operator==(const Material& other) const
{
    return U5a2::eq_OneTexture(this, &other);
}
bool __cdecl OneTextureNoAlphaMaterial::operator==(const Material& other) const
{
    return U5a2::eq_OneTextureNoAlpha(this, &other);
}
bool __cdecl BillboardMaterial::operator==(const Material& other) const
{
    return U5a2::eq_Billboard(this, &other);
}
bool __cdecl ColorOneTextureMaterial::operator==(const Material& other) const
{
    return U5a2::eq_ColorOneTexture(this, &other);
}
bool __cdecl AutoTexMaterial::operator==(const Material& other) const
{
    return U5a2::eq_AutoTex(this, &other);
}
bool __cdecl MVHSelectMaterial::operator==(const Material& other) const
{
    return U5a2::eq_MVHSelect(this, &other);
}
bool __cdecl ReflectiveMaterial::operator==(const Material& other) const
{
    return U5a2::eq_Reflective(this, &other);
}
bool __cdecl GlossMaterial::operator==(const Material& other) const
{
    return U5a2::eq_Gloss(this, &other);
}
bool __cdecl GenericShaderMaterial::operator==(const Material& other) const
{
    return U5a2::eq_GenericShader(this, &other);
}

// The texture leaves the class vtable needs (the .def exports the MaterialOps free functions).
Material::Result __cdecl OneTextureMaterial::DuplicateTexture(int type)
{
    Material::Result result(0);
    U5a2::OneTexture_duplicate_texture(this, &result, type);
    return result;
}
Material::Result __cdecl OneTextureMaterial::SetTexture(int type, const ResourceDatabase* db, const PString& name,
                                                       float amount, const String& request)
{
    Material::Result result(0);
    U5a2::OneTexture_set_texture_db(this, &result, type, db, &name, amount, &request);
    return result;
}
Material::Result __cdecl OneTextureMaterial::SetTexture(int type, const AutoReference<Texture>& texture, float amount)
{
    Material::Result result(0);
    U5a2::OneTexture_set_texture_ref(this, &result, type, &texture, amount);
    return result;
}
Material::Result __cdecl OneTextureNoAlphaMaterial::SetTexture(int type, const ResourceDatabase* db, const PString& name,
                                                              float amount, const String& request)
{
    Material::Result result(0);
    U5a2::OneTextureNoAlpha_set_texture_db(this, &result, type, db, &name, amount, &request);
    return result;
}
Material::Result __cdecl OneTextureNoAlphaMaterial::SetTexture(int type, const AutoReference<Texture>& texture, float amount)
{
    Material::Result result(0);
    U5a2::OneTextureNoAlpha_set_texture_ref(this, &result, type, &texture, amount);
    return result;
}
Material::Result __cdecl ReflectiveMaterial::DuplicateTexture(int type)
{
    Material::Result result(0);
    U5a2::Reflective_duplicate_texture(this, &result, type);
    return result;
}
Material::Result __cdecl ReflectiveMaterial::SetTexture(int type, const ResourceDatabase* db, const PString& name,
                                                       float amount, const String& request)
{
    Material::Result result(0);
    U5a2::Reflective_set_texture_db(this, &result, type, db, &name, amount, &request);
    return result;
}
Material::Result __cdecl ReflectiveMaterial::SetTexture(int type, const AutoReference<Texture>& texture, float amount)
{
    Material::Result result(0);
    U5a2::Reflective_set_texture_ref(this, &result, type, &texture, amount);
    return result;
}
Material::Result __cdecl GenericShaderMaterial::DuplicateTexture(int type)
{
    Material::Result result(0);
    U5a2::GenericShader_duplicate_texture(this, &result, type);
    return result;
}
void __cdecl GenericShaderMaterial::Activate(int detail)
{
    U5a2::GenericShader_activate(this, detail);
}
Texture* __cdecl GenericShaderMaterial::GetTexture(int type)
{
    return U5a2::GenericShader_get_texture(this, type);
}
const Texture* __cdecl GenericShaderMaterial::GetTexture(int type) const
{
    return U5a2::GenericShader_get_texture(const_cast<GenericShaderMaterial*>(this), type);
}
unsigned int __cdecl ReflectiveMaterial::GetNumPasses() const
{
    return U5a2::Reflective_get_num_passes(this);
}

// The five GenericShader virtuals whose exports were the U5a2 free functions. Defining the members makes the
// class vtable's slots local; the exported names in implemented.d now bind to these same members.
void __cdecl GenericShaderMaterial::Bind(Display* display, ViewPort* view, unsigned int pass)
{
    U5a2::GenericShader_bind(this, display, view, pass);
}
void __cdecl GenericShaderMaterial::Unbind(Display* display, ViewPort* view, unsigned int pass)
{
    U5a2::GenericShader_unbind(this, display, view, pass);
}
void __cdecl GenericShaderMaterial::SetResourcePriority(float priority) const
{
    U5a2::GenericShader_set_resource_priority(const_cast<GenericShaderMaterial*>(this), priority);
}
void __cdecl GenericShaderMaterial::SetDisplayState(Display* display) const
{
    U5a2::GenericShader_set_display_state(this, display);
}
void __cdecl GenericShaderMaterial::ClearDisplayState(Display* display) const
{
    U5a2::GenericShader_clear_display_state(this, display);
}

// Private constructors that exist only so the compiler emits each class's vbtable in this module (the exported
// constructors are the hand-written thunks in MaterialLifetime.cpp; they never call these).
NoTextureMaterial::NoTextureMaterial(MaterialManager* manager) : Material(manager) {}
OneTextureMaterial::OneTextureMaterial(MaterialManager* manager) : Material(manager) {}
OneTextureNoAlphaMaterial::OneTextureNoAlphaMaterial(MaterialManager* manager) : OneTextureMaterial(manager) {}
BillboardMaterial::BillboardMaterial(MaterialManager* manager) : OneTextureMaterial(manager) {}
ColorOneTextureMaterial::ColorOneTextureMaterial(MaterialManager* manager) : OneTextureMaterial(manager) {}
AutoTexMaterial::AutoTexMaterial(MaterialManager* manager) : OneTextureMaterial(manager) {}

// 0xc5d0: the five-argument constructor StdMaterialPluginTemplate<AutoTexMaterial> calls. The three cache
// arguments are unused by the original (OneTextureMaterial's constructor ignores them); the shared texture and the
// generation parameters are what the body writes.
AutoTexMaterial::AutoTexMaterial(MaterialManager* manager, MaterialChunkCache*, AlphaMaskCache*, AlphaBlendCache*)
    : OneTextureMaterial(manager)
{
    U5a2::InitOneTextureFields(this, manager);
    textureGeneration[0] = 1.0f;
    textureGeneration[1] = 1.0f;
    textureGeneration[2] = 0.0f;
    textureGeneration[3] = 0.0f;
}
MVHSelectMaterial::MVHSelectMaterial(MaterialManager* manager) : OneTextureMaterial(manager) {}
ReflectiveMaterial::ReflectiveMaterial(MaterialManager* manager) : OneTextureMaterial(manager) {}
GlossMaterial::GlossMaterial(MaterialManager* manager) : ReflectiveMaterial(manager) {}
GenericShaderMaterial::GenericShaderMaterial(MaterialManager* manager) : Material(manager) {}

// The vbtable of every material class is a COMDAT emitted only where the class is constructed. These classes are
// built by the hand-written thunks, so this never-called function is the ODR use that makes the compiler emit them.
namespace {
volatile int g_emitMaterialTables = 0;
alignas(16) unsigned char g_emitBuffer[0x120];
}  // namespace

void EmitMaterialTables()
{
    if (!g_emitMaterialTables) return;
    MaterialManager* const manager = nullptr;
    ::new (g_emitBuffer) NoTextureMaterial(manager);
    ::new (g_emitBuffer) OneTextureMaterial(manager);
    ::new (g_emitBuffer) OneTextureNoAlphaMaterial(manager);
    ::new (g_emitBuffer) BillboardMaterial(manager);
    ::new (g_emitBuffer) ColorOneTextureMaterial(manager);
    ::new (g_emitBuffer) AutoTexMaterial(manager);
    ::new (g_emitBuffer) MVHSelectMaterial(manager);
    ::new (g_emitBuffer) ReflectiveMaterial(manager);
    ::new (g_emitBuffer) GlossMaterial(manager);
    ::new (g_emitBuffer) GenericShaderMaterial(manager);
}

// ---------------------------------------------------------------------------------------------------------------
// The material destructors. The compiler writes the two vftables, runs the member destructors (the AutoReference
// texture and cube map, exactly the ReleaseReference calls of the original) and chains into the imported
// Material::~Material. Only GenericShaderMaterial's ring and the two extra cache references need explicit code.

NoTextureMaterial::~NoTextureMaterial() = default;
OneTextureMaterial::~OneTextureMaterial() = default;
OneTextureNoAlphaMaterial::~OneTextureNoAlphaMaterial() = default;
BillboardMaterial::~BillboardMaterial() = default;
ColorOneTextureMaterial::~ColorOneTextureMaterial() = default;
AutoTexMaterial::~AutoTexMaterial() = default;
MVHSelectMaterial::~MVHSelectMaterial() = default;
ReflectiveMaterial::~ReflectiveMaterial() = default;
GlossMaterial::~GlossMaterial() = default;

GenericShaderMaterial::~GenericShaderMaterial()
{
    ReleaseCache(chunkCache);
    ReleaseCache(alphaBlendCache);
    if (vertexType) vertexType->ReleaseReference();
    if (textureCombiner) textureCombiner->ReleaseReference();
    FreeTextureRing(&textureRing);
}

// ---------------------------------------------------------------------------------------------------------------
// Plugin destructors: release the cache references, free the display's texture-stage nodes, then the imported
// MaterialPlugin destructor (the compiler appends that base call).

namespace {

void FreePluginStage(void* plugin, unsigned stageOffset, unsigned displayOffset)
{
    void* const stage = Field<void*>(plugin, stageOffset);
    void* const display = Field<void*>(plugin, displayOffset);
    if (!stage || !display) return;
    Slot<void>(display, 0x124, stage);
    Field<void*>(plugin, stageOffset) = nullptr;
}

void FreePluginCaches2(void* plugin)  // {+0x20, +0x24}
{
    ReleaseCache(Field<void*>(plugin, 0x20));
    ReleaseCache(Field<void*>(plugin, 0x24));
}

void FreePluginCaches3(void* plugin)  // {+0x20, +0x24, +0x28}
{
    ReleaseCache(Field<void*>(plugin, 0x20));
    ReleaseCache(Field<void*>(plugin, 0x24));
    ReleaseCache(Field<void*>(plugin, 0x28));
}

}  // namespace

NoTextureMaterialPlugin::~NoTextureMaterialPlugin()
{
    FreePluginCaches2(this);
    FreePluginStage(this, 0x28, 0x2c);
}

OneTextureMaterialPlugin::~OneTextureMaterialPlugin()
{
    FreePluginCaches3(this);
    FreePluginStage(this, 0x2c, 0x30);
}

OneTextureNoAlphaMaterialPlugin::~OneTextureNoAlphaMaterialPlugin() = default;
ColorOneTextureMaterialPlugin::~ColorOneTextureMaterialPlugin() = default;

GenericShaderMaterialPlugin::~GenericShaderMaterialPlugin()
{
    FreePluginCaches2(this);
}

ReflectiveMaterialPlugin::~ReflectiveMaterialPlugin()
{
    void* const display = Field<void*>(this, 0x58);
    const unsigned int count = Field<unsigned int>(this, 0x34);
    if (display && count) {
        for (unsigned int i = 0; i < count; ++i) Slot<void>(display, 0x124, Field<void*>(this, 0x38 + i * 4));
    }
}

GlossMaterialPlugin::~GlossMaterialPlugin() = default;

MVHSelectMaterialPlugin::~MVHSelectMaterialPlugin()
{
    void* const display = Field<void*>(this, 0x58);
    const unsigned int count = Field<unsigned int>(this, 0x34);
    if (display && count) {
        for (unsigned int i = 0; i < count; ++i) Slot<void>(display, 0x124, Field<void*>(this, 0x38 + i * 4));
    }
}

StdMaterialPlugin::~StdMaterialPlugin()
{
    FreePluginCaches3(this);
}

MaterialPluginX::~MaterialPluginX() = default;

bool __cdecl MaterialPluginX::IsSupported(Display*, PString&) { return false; }
Material* __cdecl MaterialPluginX::CreateInstance(MaterialManager*, RenderKernel*) const { return nullptr; }
bool __cdecl StdMaterialPlugin::IsSupported(Display*, PString&) { return true; }
Material* __cdecl StdMaterialPlugin::CreateInstance(MaterialManager*, RenderKernel*) const { return nullptr; }

// 0x71120 / 0xd6a0: the two StdMaterialPlugin constructors. The original's +0x20..+0x28 cache pointers are the
// derived classes' fields (StdMaterialPluginTemplate writes those in its own initialiser list), so the base bodies
// only run the RenderSystem_7c MaterialPlugin base and let the compiler install the vtable.
StdMaterialPlugin::StdMaterialPlugin(const PString& name, const UId& id) : MaterialPlugin(name, id) {}
StdMaterialPlugin::StdMaterialPlugin(const StdMaterialPlugin& o) : MaterialPlugin(o) {}

bool __cdecl AutoTexMaterialPlugin::IsSupported(Display* display, PString& reason)
{
    return U5a2::supported_AutoTex(this, display, &reason);
}

// ---------------------------------------------------------------------------------------------------------------
// Plugin factories and resource construction.

namespace {

template <class Cache>
Cache* Construct(void* memory) { return ::new (memory) Cache(); }

void AddCacheReference(void* cache)
{
    if (!cache) return;
    void* const vbptr = Field<void*>(cache, 0xc);
    const int delta = *reinterpret_cast<int*>(static_cast<unsigned char*>(vbptr) + 4);
    reinterpret_cast<ReferenceCount*>(static_cast<unsigned char*>(cache) + 0xc + delta)->AddReference();
}

// One plugin cache slot: reuse the kernel manager's cache, else build a new one and register it.
template <class Cache>
void* EnsureCache(void* self, void* kernel, unsigned fieldOffset, const PString& id)
{
    void*& slot = Field<void*>(self, fieldOffset);
    if (slot) return slot;
    RenderingCacheManager& manager = Field<RenderingCacheManager>(kernel, 0x6c);
    RenderingCache* const found = manager.FindCache(id);
    if (found) {
        AddCacheReference(found);
        slot = found;
        return slot;
    }
    void* const memory = Alloc::New(sizeof(Cache));
    Cache* const cache = memory ? Construct<Cache>(memory) : nullptr;
    slot = cache;
    manager.AddCache(cache);
    return slot;
}

// 0x1007a310..0x1007b1e0: each material has its own pair, even when the operations are identical.
struct StagePair {
    TextureArgs color, alpha;
};

const auto replace = static_cast<DTexFuncType>(0);
const auto modulate = static_cast<DTexFuncType>(1);
const auto add = static_cast<DTexFuncType>(2);
const auto interpolate = static_cast<DTexFuncType>(7);
const TexArg prevColor{false, {}, MODE_COLOR, static_cast<Source>(0)};
const TexArg prevAlpha{false, {}, MODE_ALPHA, static_cast<Source>(0)};
const TexArg primColor{false, {}, MODE_COLOR, static_cast<Source>(1)};
const TexArg primAlpha{false, {}, MODE_ALPHA, static_cast<Source>(1)};
const TexArg texColor{false, {}, MODE_COLOR, static_cast<Source>(2)};
const TexArg texAlpha{false, {}, MODE_ALPHA, static_cast<Source>(2)};
const TexArg constColor{false, {}, MODE_COLOR, static_cast<Source>(3)};
const TexArg constAlpha{false, {}, MODE_ALPHA, static_cast<Source>(3)};
const TexArg unused{false, {}, MODE_NONE, static_cast<Source>(3)};

StagePair ModulatedTexture()
{
    return {{0, 2, MODE_COLOR, modulate, prevColor, texColor, unused, unused},
            {0, 1, MODE_ALPHA, modulate, prevAlpha, texAlpha, unused, unused}};
}

const StagePair glossStages[] = {
    ModulatedTexture(),
    {{1, 1, MODE_COLOR, interpolate, texColor, prevColor, prevAlpha, unused},
     {1, 1, MODE_ALPHA, replace, primAlpha, unused, unused, unused}},
};
const StagePair mvhStage{
    {0, 1, MODE_COLOR, modulate, constColor, texColor, unused, unused},
    {0, 1, MODE_ALPHA, replace, constAlpha, unused, unused, unused}};
const StagePair noTextureStage{
    {0, 1, MODE_COLOR, add, primColor, primColor, unused, unused},
    {0, 1, MODE_ALPHA, replace, prevAlpha, unused, unused, unused}};
const StagePair oneTextureStage = ModulatedTexture();
const StagePair noAlphaStage = ModulatedTexture();
const StagePair reflectiveStages[] = {
    {{0, 2, MODE_COLOR, modulate, prevColor, texColor, unused, unused},
     {0, 1, MODE_ALPHA, replace, prevAlpha, unused, unused, unused}},
    {{1, 1, MODE_COLOR, interpolate, texColor, prevColor, constColor, unused},
     {1, 1, MODE_ALPHA, replace, prevAlpha, unused, unused, unused}},
};

void* BuildStage(Display* display, int index, const StagePair& stage)
{
    return Slot<void*>(display, 0x11c, index, &stage.color, &stage.alpha);
}

void CreateTextureResources(void* self, RenderKernel* kernel, const StagePair& pair)
{
    if (!kernel) return;
    EnsureCache<MaterialChunkCache>(self, kernel, 0x20, MaterialChunkCache::MaterialChunkCacheID);
    EnsureCache<AlphaMaskCache>(self, kernel, 0x24, AlphaMaskCache::AlphaMaskCacheID);
    EnsureCache<AlphaBlendCache>(self, kernel, 0x28, AlphaBlendCache::AlphaBlendCacheID);
    void*& stage = Field<void*>(self, 0x2c);
    if (!stage) {
        Display* const display = Field<Display*>(kernel, 0x7c);
        Field<Display*>(self, 0x30) = display;
        stage = BuildStage(display, 0, pair);
    }
}

void CreateCubeStages(void* self, RenderKernel* kernel, const StagePair (&stages)[2])
{
    if (!kernel || Field<unsigned int>(self, 0x34)) return;
    Display*& display = Field<Display*>(self, 0x58);
    display = Field<Display*>(kernel, 0x7c);
    void*& first = Field<void*>(self, 0x38);
    first = BuildStage(display, 0, stages[0]);
    if (!first) return;
    void*& second = Field<void*>(self, 0x3c);
    second = BuildStage(display, 1, stages[1]);
    if (!second) Slot<void>(display, 0x124, first);
    Field<unsigned int>(self, 0x34) = 2;
}

void AssignPlugin(void* material, void* plugin)
{
    using F = void(__cdecl*)(void*, const void*);
    static F fn = Proc<F>(GetModuleHandleA("Kernel_7c.dll"), "?Assign@PluginInstance@Jet@@AAAXPBVPluginFactory@2@@Z");
    if (!fn) return;
    fn(material ? static_cast<unsigned char*>(material) + 4 : nullptr, plugin);
}

using MaterialCtor3 = void*(__thiscall*)(void*, MaterialManager*, MaterialChunkCache*, AlphaBlendCache*, bool);
using MaterialCtor4 = void*(__thiscall*)(void*, MaterialManager*, MaterialChunkCache*, AlphaMaskCache*,
                                         AlphaBlendCache*, bool);
using MaterialCtorMVH = void*(__thiscall*)(void*, MaterialManager*, MaterialChunkCache*, AlphaMaskCache*,
                                           AlphaBlendCache*, void*, bool);
using MaterialCtorReflective = void*(__thiscall*)(void*, MaterialManager*, MaterialChunkCache*, AlphaBlendCache*,
                                                  unsigned int, void**, bool);

template <class F>
F LocalProc(const char* name) { return Proc<F>(ThisModule(), name); }

}  // namespace

// NoTexture: caches {+0x20 blend, +0x24 chunk} and one stage {+0x28 stage, +0x2c display}.
void __cdecl NoTextureMaterialPlugin::CreatePluginResources(RenderKernel* kernel) const
{
    if (!kernel) return;
    void* const self = const_cast<NoTextureMaterialPlugin*>(this);
    EnsureCache<AlphaBlendCache>(self, kernel, 0x20, AlphaBlendCache::AlphaBlendCacheID);
    EnsureCache<MaterialChunkCache>(self, kernel, 0x24, MaterialChunkCache::MaterialChunkCacheID);
    void*& stage = Field<void*>(self, 0x28);
    if (!stage) {
        Display* const display = Field<Display*>(kernel, 0x7c);
        Field<void*>(self, 0x2c) = static_cast<void*>(display);
        stage = BuildStage(display, 0, noTextureStage);
    }
}

Material* __cdecl NoTextureMaterialPlugin::CreateInstance(MaterialManager* manager, RenderKernel* kernel) const
{
    void* const self = const_cast<NoTextureMaterialPlugin*>(this);
    CreatePluginResources(kernel);
    static MaterialCtor3 ctor = LocalProc<MaterialCtor3>(
        "??0NoTextureMaterial@Jet@@QAE@PAVMaterialManager@1@PAVMaterialChunkCache@1@PAVAlphaBlendCache@1@@Z");
    void* const memory = Alloc::New(0xac);
    if (!memory) return nullptr;
    void* const material = ctor(memory, manager, static_cast<MaterialChunkCache*>(Field<void*>(self, 0x24)),
                                static_cast<AlphaBlendCache*>(Field<void*>(self, 0x20)), true);
    Field<void*>(material, 0x9c) = Field<void*>(self, 0x28);
    AssignPlugin(material, self);
    return static_cast<Material*>(material);
}

bool __cdecl NoTextureMaterialPlugin::IsSupported(Display*, PString&) { return true; }

// OneTexture family: caches {+0x20 chunk, +0x24 mask, +0x28 blend} and one stage {+0x2c stage, +0x30 display}.
void __cdecl OneTextureMaterialPlugin::CreatePluginResources(RenderKernel* kernel) const
{
    CreateTextureResources(const_cast<OneTextureMaterialPlugin*>(this), kernel, oneTextureStage);
}

Material* __cdecl OneTextureMaterialPlugin::CreateInstance(MaterialManager* manager, RenderKernel* kernel) const
{
    void* const self = const_cast<OneTextureMaterialPlugin*>(this);
    CreatePluginResources(kernel);
    static MaterialCtor4 ctor = LocalProc<MaterialCtor4>(
        "??0OneTextureMaterial@Jet@@QAE@PAVMaterialManager@1@PAVMaterialChunkCache@1@PAVAlphaMaskCache@1@PAV"
        "AlphaBlendCache@1@@Z");
    void* const memory = Alloc::New(0xb4);
    if (!memory) return nullptr;
    void* const material = ctor(memory, manager, static_cast<MaterialChunkCache*>(Field<void*>(self, 0x20)),
                                static_cast<AlphaMaskCache*>(Field<void*>(self, 0x24)),
                                static_cast<AlphaBlendCache*>(Field<void*>(self, 0x28)), true);
    Field<void*>(material, 0xa4) = Field<void*>(self, 0x2c);
    AssignPlugin(material, self);
    return static_cast<Material*>(material);
}

bool __cdecl OneTextureMaterialPlugin::IsSupported(Display*, PString&) { return true; }

void __cdecl OneTextureNoAlphaMaterialPlugin::CreatePluginResources(RenderKernel* kernel) const
{
    CreateTextureResources(const_cast<OneTextureNoAlphaMaterialPlugin*>(this), kernel, noAlphaStage);
}

Material* __cdecl OneTextureNoAlphaMaterialPlugin::CreateInstance(MaterialManager* manager,
                                                                 RenderKernel* kernel) const
{
    void* const self = const_cast<OneTextureNoAlphaMaterialPlugin*>(this);
    CreatePluginResources(kernel);
    static MaterialCtor4 ctor = LocalProc<MaterialCtor4>(
        "??0OneTextureNoAlphaMaterial@Jet@@QAE@PAVMaterialManager@1@PAVMaterialChunkCache@1@PAVAlphaMaskCache@1@"
        "PAVAlphaBlendCache@1@@Z");
    void* const memory = Alloc::New(0xb4);
    if (!memory) return nullptr;
    void* const material = ctor(memory, manager, static_cast<MaterialChunkCache*>(Field<void*>(self, 0x20)),
                                static_cast<AlphaMaskCache*>(Field<void*>(self, 0x24)),
                                static_cast<AlphaBlendCache*>(Field<void*>(self, 0x28)), true);
    Field<void*>(material, 0xa4) = Field<void*>(self, 0x2c);
    AssignPlugin(material, self);
    return static_cast<Material*>(material);
}

bool __cdecl OneTextureNoAlphaMaterialPlugin::IsSupported(Display*, PString&) { return true; }

Material* __cdecl ColorOneTextureMaterialPlugin::CreateInstance(MaterialManager* manager, RenderKernel* kernel) const
{
    void* const self = const_cast<ColorOneTextureMaterialPlugin*>(this);
    OneTextureMaterialPlugin::CreatePluginResources(kernel);
    static MaterialCtor3 ctor = LocalProc<MaterialCtor3>(
        "??0ColorOneTextureMaterial@Jet@@QAE@PAVMaterialManager@1@PAVMaterialChunkCache@1@PAVAlphaBlendCache@1@@Z");
    void* const memory = Alloc::New(0xb4);
    if (!memory) return nullptr;
    void* const material = ctor(memory, manager, static_cast<MaterialChunkCache*>(Field<void*>(self, 0x20)),
                                static_cast<AlphaBlendCache*>(Field<void*>(self, 0x28)), true);
    AssignPlugin(material, self);
    return static_cast<Material*>(material);
}

bool __cdecl ColorOneTextureMaterialPlugin::IsSupported(Display*, PString&) { return true; }

// GenericShader: caches {+0x20 chunk, +0x24 blend}.
void __cdecl GenericShaderMaterialPlugin::CreatePluginResources(RenderKernel* kernel) const
{
    void* const self = const_cast<GenericShaderMaterialPlugin*>(this);
    EnsureCache<MaterialChunkCache>(self, kernel, 0x20, MaterialChunkCache::MaterialChunkCacheID);
    EnsureCache<AlphaBlendCache>(self, kernel, 0x24, AlphaBlendCache::AlphaBlendCacheID);
}

Material* __cdecl GenericShaderMaterialPlugin::CreateInstance(MaterialManager* manager, RenderKernel* kernel) const
{
    void* const self = const_cast<GenericShaderMaterialPlugin*>(this);
    CreatePluginResources(kernel);
    static MaterialCtor3 ctor = LocalProc<MaterialCtor3>(
        "??0GenericShaderMaterial@Jet@@QAE@PAVMaterialManager@1@PAVMaterialChunkCache@1@PAVAlphaBlendCache@1@@Z");
    void* const memory = Alloc::New(0xc0);
    if (!memory) return nullptr;
    void* const material = ctor(memory, manager, static_cast<MaterialChunkCache*>(Field<void*>(self, 0x20)),
                                static_cast<AlphaBlendCache*>(Field<void*>(self, 0x24)), true);
    AssignPlugin(material, self);
    return static_cast<Material*>(material);
}

bool __cdecl GenericShaderMaterialPlugin::IsSupported(Display*, PString&) { return true; }

// MVHSelect: the one-texture caches plus one context stage {+0x38, count +0x34, display +0x58}.
void __cdecl MVHSelectMaterialPlugin::CreatePluginResources(RenderKernel* kernel) const
{
    void* const self = const_cast<MVHSelectMaterialPlugin*>(this);
    OneTextureMaterialPlugin::CreatePluginResources(kernel);
    if (!kernel || Field<unsigned int>(self, 0x34)) return;
    Display* const display = Field<Display*>(kernel, 0x7c);
    Field<void*>(self, 0x58) = static_cast<void*>(display);
    Field<void*>(self, 0x38) = BuildStage(display, 0, mvhStage);
    Field<unsigned int>(self, 0x34) = 1;
}

Material* __cdecl MVHSelectMaterialPlugin::CreateInstance(MaterialManager* manager, RenderKernel* kernel) const
{
    void* const self = const_cast<MVHSelectMaterialPlugin*>(this);
    CreatePluginResources(kernel);
    static MaterialCtorMVH ctor = LocalProc<MaterialCtorMVH>(
        "??0MVHSelectMaterial@Jet@@QAE@PAVMaterialManager@1@PAVMaterialChunkCache@1@PAVAlphaMaskCache@1@PAV"
        "AlphaBlendCache@1@PAX@Z");
    void* const memory = Alloc::New(0xc8);
    if (!memory) return nullptr;
    void* const material = ctor(memory, manager, static_cast<MaterialChunkCache*>(Field<void*>(self, 0x20)),
                                static_cast<AlphaMaskCache*>(Field<void*>(self, 0x24)),
                                static_cast<AlphaBlendCache*>(Field<void*>(self, 0x28)), Field<void*>(self, 0x38),
                                true);
    AssignPlugin(material, self);
    return static_cast<Material*>(material);
}

bool __cdecl MVHSelectMaterialPlugin::IsSupported(Display* display, PString& reason)
{
    return U5a2::supported_Reflective(this, display, &reason);
}

// Reflective/Gloss: the one-texture caches plus two context stages {+0x38/+0x3c, count +0x34, display +0x58}.
void __cdecl ReflectiveMaterialPlugin::CreatePluginResources(RenderKernel* kernel) const
{
    OneTextureMaterialPlugin::CreatePluginResources(kernel);
    CreateCubeStages(const_cast<ReflectiveMaterialPlugin*>(this), kernel, reflectiveStages);
}

Material* __cdecl ReflectiveMaterialPlugin::CreateInstance(MaterialManager* manager, RenderKernel* kernel) const
{
    void* const self = const_cast<ReflectiveMaterialPlugin*>(this);
    CreatePluginResources(kernel);
    static MaterialCtorReflective ctor = LocalProc<MaterialCtorReflective>(
        "??0ReflectiveMaterial@Jet@@QAE@PAVMaterialManager@1@PAVMaterialChunkCache@1@PAVAlphaBlendCache@1@IPAPAX@Z");
    void* const memory = Alloc::New(0x108);
    if (!memory) return nullptr;
    void* const material = ctor(memory, manager, static_cast<MaterialChunkCache*>(Field<void*>(self, 0x20)),
                                static_cast<AlphaBlendCache*>(Field<void*>(self, 0x28)),
                                Field<unsigned int>(self, 0x34), &Field<void*>(self, 0x38), true);
    AssignPlugin(material, self);
    return static_cast<Material*>(material);
}

bool __cdecl ReflectiveMaterialPlugin::IsSupported(Display* display, PString& reason)
{
    return U5a2::supported_Reflective(this, display, &reason);
}

void __cdecl GlossMaterialPlugin::CreatePluginResources(RenderKernel* kernel) const
{
    OneTextureMaterialPlugin::CreatePluginResources(kernel);
    CreateCubeStages(const_cast<GlossMaterialPlugin*>(this), kernel, glossStages);
}

Material* __cdecl GlossMaterialPlugin::CreateInstance(MaterialManager* manager, RenderKernel* kernel) const
{
    void* const self = const_cast<GlossMaterialPlugin*>(this);
    CreatePluginResources(kernel);
    static MaterialCtorReflective ctor = LocalProc<MaterialCtorReflective>(
        "??0GlossMaterial@Jet@@QAE@PAVMaterialManager@1@PAVMaterialChunkCache@1@PAVAlphaBlendCache@1@IPAPAX@Z");
    void* const memory = Alloc::New(0x108);
    if (!memory) return nullptr;
    void* const material = ctor(memory, manager, static_cast<MaterialChunkCache*>(Field<void*>(self, 0x20)),
                                static_cast<AlphaBlendCache*>(Field<void*>(self, 0x28)),
                                Field<unsigned int>(self, 0x34), &Field<void*>(self, 0x38), true);
    AssignPlugin(material, self);
    return static_cast<Material*>(material);
}

bool __cdecl GlossMaterialPlugin::IsSupported(Display* display, PString& reason)
{
    if (Slot<bool>(display, 0x1c, 1)) return true;
    reason = OneTextureNoAlphaMaterial::UNDECORATED_TYPE;
    return false;
}

// Std: the caches only (no material factory; the original's slot 5 returns null).
void __cdecl StdMaterialPlugin::CreatePluginResources(RenderKernel* kernel) const
{
    void* const self = const_cast<StdMaterialPlugin*>(this);
    EnsureCache<MaterialChunkCache>(self, kernel, 0x20, MaterialChunkCache::MaterialChunkCacheID);
    EnsureCache<AlphaBlendCache>(self, kernel, 0x24, AlphaBlendCache::AlphaBlendCacheID);
    EnsureCache<AlphaMaskCache>(self, kernel, 0x28, AlphaMaskCache::AlphaMaskCacheID);
}

// ---------------------------------------------------------------------------------------------------------------
// ReflectiveMaterial render paths.

namespace {

float ChunkOpacity(const GeometryChunk* chunk) { return Field<float>(chunk, 0x3c); }
// Camera::cachedViewTransform (+0x1b8), updated when the dirty byte at +0x25c is set.
const Matrix4* ViewMatrix(ViewPort* view)
{
    return view ? &view->GetCamera()->GetCellSpaceViewTransform() : nullptr;
}

// Transpose just the rotation; the source's translation and fourth column do not participate.
void ApplyCubeMatrix(const ReflectiveMaterial* material, Display* display, const Matrix4& transform)
{
    const float* m = transform.m;
    const Matrix4 rotation{{m[0], m[4], m[8],  0.0f,
                            m[1], m[5], m[9],  0.0f,
                            m[2], m[6], m[10], 0.0f,
                            0.0f, 0.0f, 0.0f,  1.0f}};
    Matrix4 result = CameraDetail::MultiplyMatrix(rotation, Field<Matrix4>(material, 0xbc));
    Slot<void>(display, 0x64, &result);
    Slot<void>(display, 0x74, 1, &result);
}

void ApplyTextureCoordinates(const ReflectiveMaterial* material, Display* display, ViewPort* view,
                             GeometryChunk* chunk, const Matrix4* modelView)
{
    const bool cube = material->cubeTexture.Get()->GetDimension() == static_cast<TextureDimension>(1);
    if (!(material->flags2 & 1) && !cube)
        ReflectiveMaterial::SetSphericalTexureCoordinates(chunk, modelView);
    else if (view && (material->flags2 & 2) && material->cubeTexture.Get()->IsAvailable() && cube)
        ApplyCubeMatrix(material, display, *ViewMatrix(view));
}

}  // namespace

void __cdecl ReflectiveMaterial::RenderChunk(Display* display, ViewPort* view, GeometryChunk* chunk,
                                            const DisplayLightPtrList* lights, const Matrix4* modelView,
                                            int pass) const
{
    (void)pass;
    const VertexProgram* const program = chunk->GetVertexProgram(0);
    SetDisplayState(display, program == nullptr);
    const float alpha = opacity * ChunkOpacity(chunk);
    SetLightingState(display, ViewMatrix(view), chunk, program, lights, modelView, alpha, false);
    ApplyTextureCoordinates(this, display, view, chunk, modelView);
    Slot<void>(display, 0x54, modelView);
    chunk->RenderGeometry(display, view, program, true, 0);
    Slot<void>(display, 0x78, 1);
    ClearDisplayState(display);
}

void __cdecl ReflectiveMaterial::RenderPrimitives(Display* display, ViewPort* view, GeometryChunk* chunk,
                                                 const DisplayLightPtrList* lights, const Matrix4* modelView,
                                                 unsigned int numIndices, const unsigned short* indices,
                                                 unsigned int numPrimitives, DPrimitive primitive, int pass) const
{
    (void)pass;
    const VertexProgram* const program = chunk->GetVertexProgram(0);
    SetDisplayState(display, program == nullptr);
    const float alpha = view ? opacity * ChunkOpacity(chunk) : ChunkOpacity(chunk) * opacity;
    SetLightingState(display, ViewMatrix(view), chunk, program, lights, modelView, alpha, false);
    ApplyTextureCoordinates(this, display, view, chunk, modelView);
    Slot<void>(display, 0x54, modelView);
    chunk->RenderPrimitives(display, view, program, numIndices, indices, numPrimitives, primitive, true, 0);
    Slot<void>(display, 0x78, 1);
    ClearDisplayState(display);
}

void __cdecl ReflectiveMaterial::RenderNumChunks(Display* display, ViewPort* view, GeometryChunk** chunks,
                                                const DisplayLightPtrList** lights, const Matrix4** modelViews,
                                                unsigned int numChunks, int pass) const
{
    (void)pass;
    bool wasNull = chunks[0]->GetVertexProgram(0) == nullptr;
    SetDisplayState(display, wasNull);
    const bool cube = cubeTexture.Get()->GetDimension() == static_cast<TextureDimension>(1);
    if (view && (flags2 & 2) && cubeTexture.Get()->IsAvailable() && cube)
        ApplyCubeMatrix(this, display, *ViewMatrix(view));

    for (unsigned int i = 0; i < numChunks; ++i) {
        GeometryChunk* const chunk = chunks[i];
        const Matrix4* const modelView = modelViews[i];
        if (!(flags2 & 1) && !cube)
            SetSphericalTexureCoordinates(chunk, modelView);
        else if (view && cubeTexture.Get()->IsAvailable() && cube)
            ApplyCubeMatrix(this, display, *modelView);

        const VertexProgram* const program = chunk->GetVertexProgram(0);
        const bool isNull = program == nullptr;
        if (isNull != wasNull) {
            wasNull = isNull;
            U5a2::Reflective_change_tex_gen(this, display, isNull);
        }

        const float alpha = ChunkOpacity(chunk) * opacity;
        SetLightingState(display, ViewMatrix(view), chunk, program, lights[i], modelView, alpha, false);
        Slot<void>(display, 0x54, modelView);
        chunk->RenderGeometry(display, view, program, true, 0);
    }
    Slot<void>(display, 0x78, 1);
    ClearDisplayState(display);
}

}  // namespace Jet
