// Render3DCore_7c: multipass material ABI, shared static data and light-pass layouts.
#pragma once

#include <jet/Render3DCoreMaterials.h>

#include <windows.h>

#include <cstddef>

namespace Jet {

// The class hierarchy supplies the dynamic_cast targets and static member names. The exports
// use flat ABI thunks, with the original vfptrs and virtual ReferenceCount base offsets.
class MultiPassNoTextureMaterial : public Material {
public:
    static const PString DECORATED_TYPE;
    static const PString UNDECORATED_TYPE;
    static const UId UID;
    unsigned char tail9c[0x28];
};
class MultiPassOneTextureMaterial : public MultiPassNoTextureMaterial {
public:
    static const PString DECORATED_TYPE;
    static const PString UNDECORATED_TYPE;
    static const UId UID;
    unsigned char tailc4[0x0c];
};
class MultiPassBumpMaterial : public MultiPassOneTextureMaterial {
public:
    static const PString DECORATED_TYPE;
    static const PString UNDECORATED_TYPE;
    static const UId UID;
    Texture* bumpTexture;
};
class MultiPassBump2Material : public MultiPassBumpMaterial {
public:
    static const PString DECORATED_TYPE;
    static const PString UNDECORATED_TYPE;
    static const UId UID;
};
class MultiPassBumpSpecMaterial : public MultiPassBumpMaterial {
public:
    static const PString DECORATED_TYPE;
    static const PString UNDECORATED_TYPE;
    static const UId UID;
};
class MultiPassBumpSpec2Material : public MultiPassBumpSpecMaterial {
public:
    static const PString DECORATED_TYPE;
    static const PString UNDECORATED_TYPE;
    static const UId UID;
};
JET_LAYOUT32(sizeof(MultiPassNoTextureMaterial) == 0xd0);
JET_LAYOUT32(sizeof(MultiPassOneTextureMaterial) == 0xdc);
JET_LAYOUT32(sizeof(MultiPassBumpMaterial) == 0xe0);

namespace MultiPass {

inline void* LocalExport(const char* name)
{
    static HMODULE const module = [] {
        HMODULE h = nullptr;
        GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           reinterpret_cast<LPCSTR>(&LocalExport), &h);
        return h;
    }();
    return reinterpret_cast<void*>(GetProcAddress(module, name));
}

namespace FinalData {
struct Tables {
    static unsigned int NoTextureVtable[24];
    static unsigned int OneTextureVtable[26];
    static unsigned int BumpVtable[26];
    static unsigned int Bump2Vtable[26];
    static unsigned int BumpSpecVtable[26];
    static unsigned int BumpSpec2Vtable[26];
    static unsigned int NoTextureInstanceVtable[2];
    static unsigned int OneTextureInstanceVtable[2];
    static unsigned int BumpInstanceVtable[2];
    static unsigned int Bump2InstanceVtable[2];
    static unsigned int BumpSpecInstanceVtable[2];
    static unsigned int BumpSpec2InstanceVtable[2];
    static unsigned int NoTexturePluginVtable[7];
    static unsigned int OneTexturePluginVtable[9];
    static unsigned int BumpPluginVtable[17];
    static unsigned int Bump2PluginVtable[17];
    static unsigned int BumpSpecPluginVtable[17];
    static unsigned int BumpSpec2PluginVtable[17];
    static unsigned int BumpChunkBaseVtable[1];
    static unsigned int BumpChunkTVtable[73];
    static unsigned int BumpChunkTBaseVtable[1];
    static unsigned int BumpChunkT2Vtable[73];
    static unsigned int BumpChunkT2BaseVtable[1];
    static unsigned int LightRenderVtable[2];
    static unsigned int MPLightRenderVtable[2];
    static int NoTextureVbtable[2];
    static int OneTextureVbtable[2];
    static int BumpVbtable[2];
};
}  // namespace FinalData

// A Jet::Array<T, SIZ> header: SIZ only changes the growth step.
struct ArrayHeader {
    unsigned int count;     // +0x00
    unsigned int capacity;  // +0x04
    void* data;             // +0x08
};
JET_LAYOUT32(sizeof(ArrayHeader) == 0x0c);

// The pair array inside one light pass (Array<MPTexture, 4> / Array<MPRenderProperty, 4>: 8-byte items).
struct PropertyPair {
    unsigned int property;
    unsigned int value;
};
struct PropertyArray {
    unsigned int count;
    unsigned int capacity;
    PropertyPair* data;
};
JET_LAYOUT32(sizeof(PropertyArray) == 0x0c && sizeof(PropertyPair) == 0x08);

// One MultiPassLightRender pass record: 0x104 bytes. The two arrays the appenders use sit at these offsets from the
// record start (B = passData + (passes - 1) * 0x104):
//   textures            B + 0x00  (AddTexture)
//   vertex properties   B + 0x0c + which * 0x0c (AddVPProperty, which 0..2)
//   texture combiners   B + 0x84 + which * 0x0c (AddTCProperty, which 0..2)
constexpr unsigned int kLightPassStride = 0x104;
constexpr unsigned int kLightPassTextures = 0x00;
constexpr unsigned int kLightPassVertexProperties = 0x0c;
constexpr unsigned int kLightPassTextureCombiners = 0x84;

// MultiPassLightRender: {vftable, referenceCount, passes, passesCapacity, passData, scissorLights Array<unsigned, 1>,
// five light-type counts, total}. 0x38 bytes.
struct LightRenderLayout {
    void* vftable;                  // +0x00
    int referenceCount;             // +0x04
    unsigned int passes;            // +0x08  GetNumPasses
    unsigned int passesCapacity;    // +0x0c
    void* passData;                 // +0x10
    ArrayHeader scissorLights;      // +0x14  AddScissorLight
    unsigned int ambientLights;     // +0x20  GetNumLights(0)
    unsigned int parallelLights;    // +0x24
    unsigned int pointLights;       // +0x28
    unsigned int spotLights;        // +0x2c
    unsigned int cubeMapLights;     // +0x30
    unsigned int totalLights;       // +0x34  GetTotalLights
};
JET_LAYOUT32(sizeof(LightRenderLayout) == 0x38);
JET_LAYOUT32(offsetof(LightRenderLayout, passes) == 0x08 && offsetof(LightRenderLayout, passData) == 0x10);
JET_LAYOUT32(offsetof(LightRenderLayout, scissorLights) == 0x14 && offsetof(LightRenderLayout, totalLights) == 0x34);

// MultiPassRenderState::MPLightRender: six {count, capacity, data} arrays of reference-counted objects. 0x50 bytes.
struct MPLightRenderLayout {
    void* vftable;      // +0x00
    int referenceCount; // +0x04
    ArrayHeader arrays[6];  // +0x08, +0x14, +0x20, +0x2c, +0x38, +0x44
};
JET_LAYOUT32(sizeof(MPLightRenderLayout) == 0x50);
JET_LAYOUT32(offsetof(MPLightRenderLayout, arrays) == 0x08);
JET_LAYOUT32(sizeof(MPLightRenderLayout::arrays) == 0x48);

// Material tail offsets read by the reconstructed leaves. The head is U5a's Jet::Material.
namespace MaterialLayout {
constexpr unsigned int textureA = 0xa4;        // AutoReference<Texture> (runtime texture slot 0xc)
constexpr unsigned int textureB = 0xa8;        // AutoReference<Texture> (runtime texture slot 0xd)
constexpr unsigned int smoothBlendMode = 0xac; // MultiPassNoTextureMaterial
constexpr unsigned int singlePassMode = 0xad;
constexpr unsigned int intensityMode = 0xae;
constexpr unsigned int debugPassMode = 0xaf;
constexpr unsigned int lightRender0 = 0xb0;    // RenderState picks one of these two
constexpr unsigned int lightRender1 = 0xb4;
constexpr unsigned int textureArray = 0xb8;    // Array<Texture const*, 10> {count, capacity, data}
constexpr unsigned int primaryTexture = 0xc4;  // OneTextureMaterial / BumpMaterial texture slot 1
constexpr unsigned int alphaHint = 0xc8;       // TextureAlpha (dword, -1 until set)
constexpr unsigned int bumpTexture = 0xd0;     // BumpMaterial texture slot 8
}  // namespace MaterialLayout

}  // namespace MultiPass
}  // namespace Jet
