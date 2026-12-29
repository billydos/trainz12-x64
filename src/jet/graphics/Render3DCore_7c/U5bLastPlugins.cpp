// Render3DCore_7c multipass plugin factories, vertex layouts and light passes (0x2f4c0..0x39620).
#include "U5bLast.h"

#include <jet/DynamicArray.h>
#include <jet/GfxLanguage.h>
#include <jet/Render3DCoreCaches.h>
#include <jet/VCall.h>

namespace Jet::MultiPass::Last::Leaves {
namespace {

using Final::Bytes;
using Final::Field;

enum class Family { NoTexture, OneTexture, Bump, BumpSpec };
enum Light : unsigned { Ambient, Parallel, Point, Spot, Cube, CubeSpot };

// Four static registrations; both two-coordinate plugins use the same registry key.
const PString bumpName("PNTA_FF"), bump2Name("PNTTA_FF"), bumpSpec2Name("PNTTA_FF"), oneTextureName("PNT_FF");

void FixedVertexType(void* self, void* kernel, const PString& name, unsigned items)
{
    auto& type = Field<VertexType*>(self, 0x30);
    if (type) return;
    type = VertexType::GetVertexType(name);
    if (type) return;

    type = new VertexType(static_cast<VertexTypeID>(99));
    type->CreateStreams(1);
    type->CreateItems(0, items);
    const auto add = [&](int item, int count = -1, int dataType = 0) {
        type->AddItem(0, static_cast<VertexItemType>(item), count, static_cast<DVertexItemDataType>(dataType),
                      static_cast<VertexItemSemanticType>(1), PString(), -1, static_cast<VertexType::BoolEnum>(-1));
    };
    add(1);
    add(4);
    add(0xf);
    if (items == 5) add(0x10);
    if (items >= 4) add(0, 3, 7);
    type->RegisterName(name);
    VCall<void>(Field<Display*>(kernel, 0x7c), 0x38, type, nullptr, nullptr);
}

// 0x30fe0 / 0x362f0 / 0x393d0. The untextured plugin selects the by-ID overload (PN).
bool LoadLightPrograms(Family family, void* render, void* kernel, const char* vp, const char* tc)
{
    VertexProgram* program = nullptr;
    TextureCombiner* combiner = nullptr;
    if (vp || tc) {
        if (!kernel) return false;
        auto* display = Field<Display*>(kernel, 0x7c);
        if (!display) return false;
        auto* rk = static_cast<RenderKernel*>(kernel);
        if (vp) {
            auto* manager = VCall<VertexProgramManager*>(display, 0x140);
            if (!manager) return false;
            const PString file(family == Family::NoTexture ? kNotexturePrograms[0].name :
                               family == Family::OneTexture ? kOnetexturePrograms[0].name : kBumpPrograms[0].name);
            const PString name(vp);
            const auto result = family == Family::NoTexture
                ? manager->Create(rk, program, static_cast<VertexTypeID>(2), false, name, file, nullptr, nullptr)
                : manager->Create(rk, program, nullptr, false, name, file, nullptr, nullptr);
            if (result.code) return false;
        }
        if (tc) {
            auto* manager = VCall<TextureCombinerManager*>(display, 0x138);
            // Failure returns immediately, even when the vertex manager already handed out a program.
            if (!manager || manager->Create(rk, combiner, PString(tc), nullptr).code) return false;
        }
    }
    static_cast<Final::Thunks*>(render)->CreateNewLightPass(program, combiner);
    Final::ReleaseVBaseRef(program, 4);
    Final::ReleaseVBaseRef(combiner, 4);
    return true;
}

void RegisterPrograms(void* self, const BuiltInProgram* programs, unsigned count)
{
    unsigned slot = 0x48;
    for (unsigned i = 0; i < count; ++i) {
        const auto& program = programs[i];
        if (program.vertex) {
            VertexProgramManager::RegisterBuiltInPrograms(PString(program.name), program.text);
        } else {
            const char* name = program.name ? program.name : Field<const char*>(self, slot);
            TextureCombinerManager::RegisterBuiltInPrograms(PString(name), program.text);
            slot += 4;
        }
    }
}

bool LoadPass(void* self, void* render, void* kernel, Family family, Light light, unsigned intensity)
{
    const unsigned index = light == CubeSpot ? Spot : light;
    if (family == Family::NoTexture) {
        static const char* const vertex[][2] = {
            {"noTex_AmbientLight", "noTex_AmbientLightx2"}, {"noTex_ParallelLight", "noTex_ParallelLightx2"},
            {"noTex_PointLight", "noTex_PointLight"}, {"noTex_SpotLight", "noTex_SpotLight"},
            {"noTex_CubeMapLight", "noTex_CubeMapLight"}};
        static const char* const combiner[][2] = {
            {"MPNoTexMat_AmbientLight", "MPNoTexMat_AmbientLight"}, {"MPNoTexMat_AmbientLight", "MPNoTexMat_AmbientLight"},
            {"MPNoTexMat_PointLight", "MPNoTexMat_PointLightx2"}, {"MPNoTexMat_SpotLight", "MPNoTexMat_SpotLightx2"},
            {"MPNoTexMat_CubeMapLight", "MPNoTexMat_CubeMapLightx2"}};
        return LoadLightPrograms(family, render, kernel, vertex[index][intensity], combiner[index][intensity]);
    }
    const auto vp = Field<const char*>(self, 0x34 + index * 4);
    const auto tc = Field<const char*>(self, 0x48 + (index * 2 + intensity) * 4);
    if (family == Family::OneTexture) return LoadLightPrograms(family, render, kernel, vp, tc);
    return VCall<bool>(self, 0x40, render, kernel, vp, tc);
}

// The two intensity variants share the geometry and texture bindings but not the light colour registers.
void ConfigurePass(void* render, Family family, Light light, unsigned intensity)
{
    using Property = void(__thiscall*)(void*, unsigned, unsigned, unsigned);
    using Texture = void(__thiscall*)(void*, int, unsigned);
    using Scissor = void(__thiscall*)(void*, unsigned);
    static const auto vp = reinterpret_cast<Property>(
        LocalExport("?AddVPProperty@MultiPassLightRender@Jet@@QAEXW4MP_RenderProperties@2@II@Z"));
    static const auto tc = reinterpret_cast<Property>(
        LocalExport("?AddTCProperty@MultiPassLightRender@Jet@@QAEXW4MP_RenderProperties@2@II@Z"));
    static const auto texture = reinterpret_cast<Texture>(LocalExport("?AddTexture@MultiPassLightRender@Jet@@QAEXHI@Z"));
    static const auto scissor = reinterpret_cast<Scissor>(LocalExport("?AddScissorLight@MultiPassLightRender@Jet@@QAEXI@Z"));
    const bool plain = family == Family::NoTexture;
    const bool bump = family == Family::Bump || family == Family::BumpSpec;
    const unsigned diffuse = intensity ? 14 : 10;
    const unsigned ambient = intensity ? 13 : 9;
    if (light == Ambient) {
        vp(render, intensity ? 3 : 1, 4, 0);
    } else if (light == Parallel) {
        if (!bump) vp(render, diffuse, 4, 0);
        vp(render, 18, 7, 0);
        if (!bump) vp(render, ambient, 8, 0);
    } else {
        scissor(render, 0);
        vp(render, 19, 5, 0);
        vp(render, 21, 6, 0);
        if (light == Spot) vp(render, 22, 9, 0);
        if (light == Cube || light == CubeSpot) vp(render, 23, 9, 0);
    }
    if (family == Family::BumpSpec) vp(render, 20, 13, 0);
    if (light >= Point || (bump && light == Parallel)) {
        tc(render, diffuse, 0, 0);
        tc(render, ambient, 1, 0);
        if (family == Family::BumpSpec) tc(render, 16, 2, 0);
        if (light == Cube) tc(render, 24, plain ? 1 : 2, 0);
        if (light == CubeSpot) tc(render, 24, 3, 0);
    }

    if (!plain) texture(render, 0, 0);
    if (bump && light != Ambient && light != Cube) texture(render, 1, 1);
    if (family == Family::BumpSpec) {
        texture(render, 2, 2);
        texture(render, 2, 3);
    } else if (light == Point || light == Spot || light == CubeSpot) {
        if (plain) {
            texture(render, 0, 1);
            texture(render, 0, 2);
            if (light == Spot) texture(render, 1, 3);
        } else {
            if (!bump) texture(render, 1, 2);
            if (light != CubeSpot) texture(render, (bump ? 2 : 1) + (light == Spot), 3);
        }
    }
}

bool InitializeLight(void* self, void* kernel, Family family, Light light)
{
    using Ctor = void*(__thiscall*)(void*, unsigned, unsigned, unsigned, unsigned, unsigned);
    static const auto ctor = reinterpret_cast<Ctor>(LocalExport("??0MultiPassLightRender@Jet@@QAE@IIIII@Z"));
    auto* const first = Field<MPLightRenderLayout*>(self, 0x28);
    auto* const second = Field<MPLightRenderLayout*>(self, 0x2c);
    for (unsigned i = 0; i < 2; ++i) {
        void* const memory = Alloc::New(sizeof(LightRenderLayout));
        void* const render = memory ? ctor(memory, light == Ambient, light == Parallel, light == Point,
                                           light == Spot, light == Cube || light == CubeSpot) : nullptr;
        auto& array = (i ? second : first)->arrays[light];
        reinterpret_cast<Array<void*, 3>&>(array).Add(render);
        if (!LoadPass(self, render, kernel, family, light, i)) return false;
        ConfigurePass(render, family, light, i);
    }
    return true;
}

MPLightRenderLayout* NewMPLightRender()
{
    using Ctor = MPLightRenderLayout*(__thiscall*)(void*);
    static const auto ctor = reinterpret_cast<Ctor>(LocalExport("??0MPLightRender@MultiPassRenderState@Jet@@QAE@XZ"));
    void* memory = Alloc::New(sizeof(MPLightRenderLayout));
    return memory ? ctor(memory) : nullptr;
}

bool InitializeLightRenders(void* self, void* kernel, Family family)
{
    auto& first = Field<MPLightRenderLayout*>(self, 0x28);
    auto& second = Field<MPLightRenderLayout*>(self, 0x2c);
    if (first && second) return true;
    VCall<void>(self, family == Family::Bump ? 0x24 : family == Family::OneTexture ? 0x20 : 0x18);
    first = NewMPLightRender();
    second = NewMPLightRender();
    for (unsigned i = 0; i < 6; ++i) {
        const bool ok = family == Family::Bump ? VCall<bool>(self, 0x28 + i * 4, kernel)
                                               : InitializeLight(self, kernel, family, static_cast<Light>(i));
        if (!ok) {
            reinterpret_cast<ReferenceCount*>(first)->ReleaseReference();
            reinterpret_cast<ReferenceCount*>(second)->ReleaseReference();
            first = second = nullptr;
            return false;
        }
    }
    return true;
}

template <class Cache>
void EnsureCache(RenderingCache*& slot, RenderingCacheManager* manager, const PString& id)
{
    if (slot) return;
    slot = manager->FindCache(id);
    if (slot) {
        slot->AddReference();
    } else {
        slot = new Cache();
        manager->AddCache(slot);
    }
}

bool InitializeCaches(void* self, void* kernel)
{
    if (!kernel) return false;
    auto* manager = Final::FieldPtr<RenderingCacheManager>(kernel, 0x6c);
    EnsureCache<AlphaBlendCache>(Field<RenderingCache*>(self, 0x20), manager, AlphaBlendCache::AlphaBlendCacheID);
    EnsureCache<MaterialChunkCache>(Field<RenderingCache*>(self, 0x24), manager, MaterialChunkCache::MaterialChunkCacheID);
    return true;
}

void* CreateInstance(void* self, void* manager, void* kernel, Family family, const char* ctorName)
{
    if (family == Family::NoTexture || family == Family::OneTexture) {
        InitializeCaches(self, kernel);
        if (family == Family::NoTexture) {
            if (!InitializeLightRenders(self, kernel, family)) return nullptr;
        } else {
            VCall<void>(self, 0x1c, kernel);
            if (!VCall<bool>(self, 0x18, kernel)) return nullptr;
        }
    } else {
        if (!VCall<bool>(self, 0x18, kernel)) return nullptr;
        VCall<void>(self, 0x20, kernel);
        if (!VCall<bool>(self, 0x1c, kernel)) return nullptr;
    }

    void* material = Alloc::New(family == Family::NoTexture ? 0xd0 : family == Family::OneTexture ? 0xdc : 0xe0);
    if (material) {
        void* const chunk = Field<void*>(self, 0x24);
        void* const blend = Field<void*>(self, 0x20);
        void* const first = Field<void*>(self, 0x28);
        void* const second = Field<void*>(self, 0x2c);
        if (family == Family::NoTexture) {
            using Ctor = void*(__thiscall*)(void*, void*, void*, void*, void*, void*, bool);
            material = reinterpret_cast<Ctor>(LocalExport(ctorName))(material, manager, chunk, blend, first, second, true);
        } else {
            using Ctor = void*(__thiscall*)(void*, void*, void*, void*, void*, void*, void*, bool);
            material = reinterpret_cast<Ctor>(LocalExport(ctorName))(material, manager, chunk, blend, first, second,
                                                               Field<void*>(self, 0x30), true);
        }
    }
    using Assign = void(__cdecl*)(void*, const void*);
    static const auto assign = reinterpret_cast<Assign>(GetProcAddress(GetModuleHandleA("Kernel_7c.dll"),
                                                                      "?Assign@PluginInstance@Jet@@AAAXPBVPluginFactory@2@@Z"));
    assign(material ? Bytes(material) + 4 : nullptr, self);
    return material;
}

}  // namespace

void* r3d_u5b_last_create_notexture(void* self, void* manager, void* kernel)
{
    return CreateInstance(self, manager, kernel, Family::NoTexture,
        "??0MultiPassNoTextureMaterial@Jet@@QAE@PAVMaterialManager@1@PAVMaterialChunkCache@1@"
        "PAVAlphaBlendCache@1@PAUMPLightRender@MultiPassRenderState@1@3@Z");
}
void* r3d_u5b_last_create_onetexture(void* self, void* manager, void* kernel)
{
    return CreateInstance(self, manager, kernel, Family::OneTexture,
        "??0MultiPassOneTextureMaterial@Jet@@QAE@PAVMaterialManager@1@PAVMaterialChunkCache@1@"
        "PAVAlphaBlendCache@1@PAUMPLightRender@MultiPassRenderState@1@3PAVVertexType@1@@Z");
}
void* r3d_u5b_last_create_bump(void* self, void* manager, void* kernel)
{
    return CreateInstance(self, manager, kernel, Family::Bump,
        "??0MultiPassBumpMaterial@Jet@@QAE@PAVMaterialManager@1@PAVMaterialChunkCache@1@"
        "PAVAlphaBlendCache@1@PAUMPLightRender@MultiPassRenderState@1@3PAVVertexType@1@@Z");
}
void* r3d_u5b_last_create_bump2(void* self, void* manager, void* kernel)
{
    return CreateInstance(self, manager, kernel, Family::Bump,
        "??0MultiPassBump2Material@Jet@@QAE@PAVMaterialManager@1@PAVMaterialChunkCache@1@"
        "PAVAlphaBlendCache@1@PAUMPLightRender@MultiPassRenderState@1@3PAVVertexType@1@@Z");
}
void* r3d_u5b_last_create_bumpspec(void* self, void* manager, void* kernel)
{
    return CreateInstance(self, manager, kernel, Family::BumpSpec,
        "??0MultiPassBumpSpecMaterial@Jet@@QAE@PAVMaterialManager@1@PAVMaterialChunkCache@1@"
        "PAVAlphaBlendCache@1@PAUMPLightRender@MultiPassRenderState@1@3PAVVertexType@1@@Z");
}
void* r3d_u5b_last_create_bumpspec2(void* self, void* manager, void* kernel)
{
    return CreateInstance(self, manager, kernel, Family::BumpSpec,
        "??0MultiPassBumpSpec2Material@Jet@@QAE@PAVMaterialManager@1@PAVMaterialChunkCache@1@"
        "PAVAlphaBlendCache@1@PAUMPLightRender@MultiPassRenderState@1@3PAVVertexType@1@@Z");
}

bool r3d_u5b_last_caches(void* self, void* kernel) { return InitializeCaches(self, kernel); }
bool r3d_u5b_last_light_renders(void* self, void* kernel) { return InitializeLightRenders(self, kernel, Family::Bump); }
bool r3d_u5b_last_light_renders_notexture(void* self, void* kernel)
{
    return InitializeLightRenders(self, kernel, Family::NoTexture);
}
bool r3d_u5b_last_light_renders_onetexture(void* self, void* kernel)
{
    return InitializeLightRenders(self, kernel, Family::OneTexture);
}
void r3d_u5b_last_fixed_bump(void* self, void* kernel) { FixedVertexType(self, kernel, bumpName, 4); }
void r3d_u5b_last_fixed_bump2(void* self, void* kernel) { FixedVertexType(self, kernel, bump2Name, 5); }
void r3d_u5b_last_fixed_bumpspec2(void* self, void* kernel) { FixedVertexType(self, kernel, bumpSpec2Name, 5); }
void r3d_u5b_last_fixed_onetexture(void* self, void* kernel) { FixedVertexType(self, kernel, oneTextureName, 3); }

bool r3d_u5b_last_ambient_notexture(void* self, void* kernel) { return InitializeLight(self, kernel, Family::NoTexture, Ambient); }
bool r3d_u5b_last_parallel_notexture(void* self, void* kernel) { return InitializeLight(self, kernel, Family::NoTexture, Parallel); }
bool r3d_u5b_last_point_notexture(void* self, void* kernel) { return InitializeLight(self, kernel, Family::NoTexture, Point); }
bool r3d_u5b_last_spot_notexture(void* self, void* kernel) { return InitializeLight(self, kernel, Family::NoTexture, Spot); }
bool r3d_u5b_last_cube_notexture(void* self, void* kernel) { return InitializeLight(self, kernel, Family::NoTexture, Cube); }
bool r3d_u5b_last_cubespot_notexture(void* self, void* kernel) { return InitializeLight(self, kernel, Family::NoTexture, CubeSpot); }

bool r3d_u5b_last_ambient_onetexture(void* self, void* kernel) { return InitializeLight(self, kernel, Family::OneTexture, Ambient); }
bool r3d_u5b_last_parallel_onetexture(void* self, void* kernel) { return InitializeLight(self, kernel, Family::OneTexture, Parallel); }
bool r3d_u5b_last_point_onetexture(void* self, void* kernel) { return InitializeLight(self, kernel, Family::OneTexture, Point); }
bool r3d_u5b_last_spot_onetexture(void* self, void* kernel) { return InitializeLight(self, kernel, Family::OneTexture, Spot); }
bool r3d_u5b_last_cube_onetexture(void* self, void* kernel) { return InitializeLight(self, kernel, Family::OneTexture, Cube); }
bool r3d_u5b_last_cubespot_onetexture(void* self, void* kernel) { return InitializeLight(self, kernel, Family::OneTexture, CubeSpot); }

bool r3d_u5b_last_ambient(void* self, void* kernel) { return InitializeLight(self, kernel, Family::Bump, Ambient); }
bool r3d_u5b_last_parallel_bump(void* self, void* kernel) { return InitializeLight(self, kernel, Family::Bump, Parallel); }
bool r3d_u5b_last_point_bump(void* self, void* kernel) { return InitializeLight(self, kernel, Family::Bump, Point); }
bool r3d_u5b_last_spot(void* self, void* kernel) { return InitializeLight(self, kernel, Family::Bump, Spot); }
bool r3d_u5b_last_cube(void* self, void* kernel) { return InitializeLight(self, kernel, Family::Bump, Cube); }
bool r3d_u5b_last_cubespot(void* self, void* kernel) { return InitializeLight(self, kernel, Family::Bump, CubeSpot); }
bool r3d_u5b_last_parallel_bumpspec(void* self, void* kernel) { return InitializeLight(self, kernel, Family::BumpSpec, Parallel); }
bool r3d_u5b_last_point_bumpspec(void* self, void* kernel) { return InitializeLight(self, kernel, Family::BumpSpec, Point); }

bool r3d_u5b_last_load_bump(void*, void* render, void* kernel, const char* vp, const char* tc)
{
    return LoadLightPrograms(Family::Bump, render, kernel, vp, tc);
}
bool r3d_u5b_last_load_notexture(void*, void* render, void* kernel, const char* vp, const char* tc)
{
    return LoadLightPrograms(Family::NoTexture, render, kernel, vp, tc);
}
bool r3d_u5b_last_load_onetexture(void*, void* render, void* kernel, const char* vp, const char* tc)
{
    return LoadLightPrograms(Family::OneTexture, render, kernel, vp, tc);
}

void r3d_u5b_last_register_notexture(void* self) { RegisterPrograms(self, kNotexturePrograms, kNotextureProgramCount); }
void r3d_u5b_last_register_onetexture(void* self) { RegisterPrograms(self, kOnetexturePrograms, kOnetextureProgramCount); }
void r3d_u5b_last_register_bump(void* self) { RegisterPrograms(self, kBumpPrograms, kBumpProgramCount); }
void r3d_u5b_last_register_bumpspec(void* self) { RegisterPrograms(self, kBumpspecPrograms, kBumpspecProgramCount); }

}  // namespace Jet::MultiPass::Last::Leaves
