// Render3DCore_7c: multipass static data and Win32 MSVC dispatch tables.
#include <jet/Render3DCoreMultiPass.h>

#include <cstring>
#include <typeinfo>

namespace Jet {
namespace MultiPass {
namespace FinalData {

int Tables::NoTextureVbtable[2] = {0, 0xc4};
int Tables::OneTextureVbtable[2] = {0, 0xd0};
int Tables::BumpVbtable[2] = {0, 0xd4};

namespace {

// RTTI for flat ABI objects. The base array is in preorder; each descriptor points
// back to the hierarchy of that base (MSVC BCD_HASPCHD). RVAs 88860..89060.
struct TypeDescriptor {
    const void* vtable;
    void* spare;
    char name[88];
};
struct Hierarchy;
struct Base {
    const TypeDescriptor* type;
    unsigned descendants;
    int member, vbptr, displacement;
    unsigned attributes;
    const Hierarchy* hierarchy;
};
struct Hierarchy {
    unsigned signature, attributes, count;
    const Base* const* bases;
};
struct Class {
    TypeDescriptor type;
    const Base* bases[9];
    Hierarchy hierarchy;
    Base self;

    template <size_t N>
    Class(const char (&name)[N], const Class* parent = nullptr, unsigned flags = 0,
          const Base* extra = nullptr, const Base* second = nullptr, const Base* third = nullptr)
        : type{*reinterpret_cast<void* const*>(&typeid(int)), nullptr, {}},
          hierarchy{0, flags, 1, bases}
    {
        static_assert(N <= sizeof type.name);
        std::memcpy(type.name, name, N);
        bases[0] = &self;
        if (parent) {
            for (unsigned i = 0; i < parent->hierarchy.count; ++i)
                bases[hierarchy.count++] = parent->bases[i];
        }
        if (extra) bases[hierarchy.count++] = extra;
        if (second) bases[hierarchy.count++] = second;
        if (third) bases[hierarchy.count++] = third;
        self = {&type, hierarchy.count - 1, 0, -1, 0, 0x40, &hierarchy};
    }

    Base At(int offset, int vbptr = -1) const
    {
        return {&type, self.descendants, offset, vbptr, vbptr < 0 ? 0 : 4, vbptr < 0 ? 0x40u : 0x50u, &hierarchy};
    }
};

const Class reference(".?AVReferenceCount@Jet@@");
const Class listNode(".?AUIListNode@Jet@@");
const Base virtualReference = reference.At(0, 0);
const Class instance(".?AVPluginInstance@Jet@@", nullptr, 0, &virtualReference);
const Base materialInstance = instance.At(4);
const Base materialReference = reference.At(0, 4);
const Base materialNode = listNode.At(12);
const Class material(".?AVMaterial@Jet@@", nullptr, 3, &materialInstance, &materialReference, &materialNode);
const Class NoTexture(".?AVMultiPassNoTextureMaterial@Jet@@", &material, 3);
const Class OneTexture(".?AVMultiPassOneTextureMaterial@Jet@@", &NoTexture, 3);
const Class Bump(".?AVMultiPassBumpMaterial@Jet@@", &OneTexture, 3);
const Class Bump2(".?AVMultiPassBump2Material@Jet@@", &Bump, 3);
const Class BumpSpec(".?AVMultiPassBumpSpecMaterial@Jet@@", &Bump, 3);
const Class BumpSpec2(".?AVMultiPassBumpSpec2Material@Jet@@", &BumpSpec, 3);

const Class pluginSystem(".?AVPluginSystemBase@Jet@@");
const Base pluginSystemBase = pluginSystem.At(4);
const Class pluginType(".?AVPluginType@Jet@@", nullptr, 0, &pluginSystemBase);
const Class factory(".?AVPluginFactory@Jet@@", &pluginType);
const Class factoryBase(".?AV?$PluginFactoryBase@VMaterial@Jet@@@Jet@@", &factory);
const Class plugin(".?AVMaterialPlugin@Jet@@", &factoryBase);
const Class NoTexturePlugin(".?AVMultiPassNoTextureMaterialPlugin@Jet@@", &plugin);
const Class OneTexturePlugin(".?AVMultiPassOneTextureMaterialPlugin@Jet@@", &plugin);
const Class BumpPlugin(".?AVMultiPassBumpMaterialPlugin@Jet@@", &plugin);
const Class Bump2Plugin(".?AVMultiPassBump2MaterialPlugin@Jet@@", &BumpPlugin);
const Class BumpSpecPlugin(".?AVMultiPassBumpSpecMaterialPlugin@Jet@@", &BumpPlugin);
const Class BumpSpec2Plugin(".?AVMultiPassBumpSpec2MaterialPlugin@Jet@@", &BumpSpecPlugin);

const Class chunk(".?AVGeometryChunk@Jet@@", &reference);
const Class stream(".?AVGeometryChunkSingleStream@Jet@@", &chunk);
const Class pnta(".?AV?$GeometryChunkTemplate@UPackedVertexPNTA@Jet@@VGeometryChunkSingleStream@2@@Jet@@", &stream);
const Class pntta(".?AV?$GeometryChunkTemplate@UPackedVertexPNTTA@Jet@@VGeometryChunkSingleStream@2@@Jet@@", &stream);
const Class BumpChunkBase(".?AVMultiPassBumpChunkBase@Jet@@");
const Base bumpBase = BumpChunkBase.At(0x60);
const Class BumpChunkT(".?AVMultiPassBumpChunkT@Jet@@", &pnta, 1, &bumpBase);
const Class BumpChunkT2(".?AVMultiPassBumpChunkT2@Jet@@", &pntta, 1, &bumpBase);
const Class LightRender(".?AVMultiPassLightRender@Jet@@", &reference);
const Class MPLightRender(".?AUMPLightRender@MultiPassRenderState@Jet@@", &reference);

struct Locator {
    unsigned signature, offset, cdOffset;
    const TypeDescriptor* type;
    const Hierarchy* hierarchy;
};
// Ordered COFF subsections keep the locator pointer at vfptr[-1], even for
// arrays MSVC aligns to 16 bytes. Only the slots themselves are exported.
struct alignas(16) TablePrefix {
    unsigned padding[2];
    Locator locator;
    const Locator* pointer;
};
static_assert(offsetof(TablePrefix, pointer) == 28);

}  // namespace

#define MP_TABLE(meta, slots, name, cls, offset, cd)                                  \
    __pragma(section(meta, read, write))                                             \
    __pragma(section(slots, read, write))                                            \
    __declspec(allocate(meta)) TablePrefix name##Prefix = {                           \
        {}, {0, offset, cd, &cls.type, &cls.hierarchy}, &name##Prefix.locator};        \
    __declspec(allocate(slots)) unsigned Tables::name[sizeof(Tables::name) / sizeof(unsigned)]
MP_TABLE(".mpvt$00a", ".mpvt$00b", NoTextureVtable, NoTexture, 0, 0);
MP_TABLE(".mpvt$01a", ".mpvt$01b", OneTextureVtable, OneTexture, 0, 0);
MP_TABLE(".mpvt$02a", ".mpvt$02b", BumpVtable, Bump, 0, 0);
MP_TABLE(".mpvt$03a", ".mpvt$03b", Bump2Vtable, Bump2, 0, 0);
MP_TABLE(".mpvt$04a", ".mpvt$04b", BumpSpecVtable, BumpSpec, 0, 0);
MP_TABLE(".mpvt$05a", ".mpvt$05b", BumpSpec2Vtable, BumpSpec2, 0, 0);
MP_TABLE(".mpvt$06a", ".mpvt$06b", NoTextureInstanceVtable, NoTexture, 0xc8, 4);
MP_TABLE(".mpvt$07a", ".mpvt$07b", OneTextureInstanceVtable, OneTexture, 0xd4, 4);
MP_TABLE(".mpvt$08a", ".mpvt$08b", BumpInstanceVtable, Bump, 0xd8, 4);
MP_TABLE(".mpvt$09a", ".mpvt$09b", Bump2InstanceVtable, Bump2, 0xd8, 4);
MP_TABLE(".mpvt$10a", ".mpvt$10b", BumpSpecInstanceVtable, BumpSpec, 0xd8, 4);
MP_TABLE(".mpvt$11a", ".mpvt$11b", BumpSpec2InstanceVtable, BumpSpec2, 0xd8, 4);
MP_TABLE(".mpvt$12a", ".mpvt$12b", NoTexturePluginVtable, NoTexturePlugin, 0, 0);
MP_TABLE(".mpvt$13a", ".mpvt$13b", OneTexturePluginVtable, OneTexturePlugin, 0, 0);
MP_TABLE(".mpvt$14a", ".mpvt$14b", BumpPluginVtable, BumpPlugin, 0, 0);
MP_TABLE(".mpvt$15a", ".mpvt$15b", Bump2PluginVtable, Bump2Plugin, 0, 0);
MP_TABLE(".mpvt$16a", ".mpvt$16b", BumpSpecPluginVtable, BumpSpecPlugin, 0, 0);
MP_TABLE(".mpvt$17a", ".mpvt$17b", BumpSpec2PluginVtable, BumpSpec2Plugin, 0, 0);
MP_TABLE(".mpvt$18a", ".mpvt$18b", BumpChunkBaseVtable, BumpChunkBase, 0, 0);
MP_TABLE(".mpvt$19a", ".mpvt$19b", BumpChunkTVtable, BumpChunkT, 0, 0);
MP_TABLE(".mpvt$20a", ".mpvt$20b", BumpChunkTBaseVtable, BumpChunkT, 0x60, 0);
MP_TABLE(".mpvt$21a", ".mpvt$21b", BumpChunkT2Vtable, BumpChunkT2, 0, 0);
MP_TABLE(".mpvt$22a", ".mpvt$22b", BumpChunkT2BaseVtable, BumpChunkT2, 0x60, 0);
MP_TABLE(".mpvt$23a", ".mpvt$23b", LightRenderVtable, LightRender, 0, 0);
MP_TABLE(".mpvt$24a", ".mpvt$24b", MPLightRenderVtable, MPLightRender, 0, 0);
#undef MP_TABLE

namespace {

using Destructor = void(__thiscall*)(void*);
using DeleteInstance = void(__cdecl*)(void*);
const DeleteInstance deleteInstance = reinterpret_cast<DeleteInstance>(
    GetProcAddress(GetModuleHandleA("Kernel_7c.dll"), "?DeleteThis@PluginInstance@Jet@@MBAXXZ"));

// The secondary vfptr belongs to the virtual ReferenceCount subobject. Its
// vtordisp precedes it; PluginInstance starts at +4 and expects this + 0x0c.
template <int VBase>
void __cdecl DeleteThis(unsigned char* ref)
{
    deleteInstance(ref - *reinterpret_cast<int*>(ref - 4) - VBase + 0x10);
}

template <unsigned Size, int VBase, const Destructor& Destroy>
void* __fastcall DeletingDtor(unsigned char* self, void*, unsigned flags)
{
    if constexpr (VBase != 0) self -= *reinterpret_cast<int*>(self - 4) + VBase;
    if (flags & 2) {
        // MSVC array cookie, reverse destruction, return the allocation (not element zero).
        self -= 4;
        for (unsigned i = *reinterpret_cast<unsigned*>(self); i; --i)
            Destroy(self + 4 + (i - 1) * Size);
    } else {
        Destroy(self);
    }
    if (flags & 1) Alloc::Delete(self);
    return self;
}

unsigned Local(const char* name) { return reinterpret_cast<unsigned>(LocalExport(name)); }
unsigned Imported(HMODULE module, const char* name) { return reinterpret_cast<unsigned>(GetProcAddress(module, name)); }

const auto NoTextureDtor = reinterpret_cast<Destructor>(LocalExport("??_DMultiPassNoTextureMaterial@Jet@@QAEXXZ"));
const auto OneTextureDtor = reinterpret_cast<Destructor>(LocalExport("??_DMultiPassOneTextureMaterial@Jet@@QAEXXZ"));
const auto BumpDtor = reinterpret_cast<Destructor>(LocalExport("??_DMultiPassBumpMaterial@Jet@@QAEXXZ"));
const auto NoTexturePluginDtor = reinterpret_cast<Destructor>(LocalExport("??1MultiPassNoTextureMaterialPlugin@Jet@@UAE@XZ"));
const auto OneTexturePluginDtor = reinterpret_cast<Destructor>(LocalExport("??1MultiPassOneTextureMaterialPlugin@Jet@@UAE@XZ"));
const auto BumpPluginDtor = reinterpret_cast<Destructor>(LocalExport("??1MultiPassBumpMaterialPlugin@Jet@@UAE@XZ"));
const auto Bump2PluginDtor = reinterpret_cast<Destructor>(LocalExport("??1MultiPassBump2MaterialPlugin@Jet@@UAE@XZ"));
const auto BumpSpecPluginDtor = reinterpret_cast<Destructor>(LocalExport("??1MultiPassBumpSpecMaterialPlugin@Jet@@UAE@XZ"));
const auto ChunkTDtor = reinterpret_cast<Destructor>(LocalExport("??1MultiPassBumpChunkT@Jet@@UAE@XZ"));
const auto ChunkT2Dtor = reinterpret_cast<Destructor>(LocalExport("??1MultiPassBumpChunkT2@Jet@@UAE@XZ"));
const auto LightDtor = reinterpret_cast<Destructor>(LocalExport("??1MultiPassLightRender@Jet@@UAE@XZ"));
const auto MPLightDtor = reinterpret_cast<Destructor>(LocalExport("??1MPLightRender@MultiPassRenderState@Jet@@MAE@XZ"));

template <unsigned Size, int VBase, const Destructor& Destroy>
void InstanceSlots(unsigned* slots)
{
    slots[0] = reinterpret_cast<unsigned>(&DeleteThis<VBase>);
    slots[1] = reinterpret_cast<unsigned>(&DeletingDtor<Size, VBase, Destroy>);
}

using Deleter = void*(__fastcall*)(unsigned char*, void*, unsigned);
void PluginSlots(unsigned* slots, Deleter destroy, const char* supported, const char* create, const char* initialize)
{
    static const HMODULE kernel = GetModuleHandleA("Kernel_7c.dll");
    static const unsigned add = Imported(kernel, "?AddReference@PluginType@Jet@@UBAXXZ");
    static const unsigned release = Imported(kernel, "?ReleaseReference@PluginType@Jet@@UBAXXZ");
    static const unsigned factoryCreate = Imported(GetModuleHandleA("RenderSystem_7c.dll"),
        "?CreateInstance@MaterialPlugin@Jet@@MBAPAVMaterial@2@XZ");
    slots[0] = add;
    slots[1] = release;
    slots[2] = reinterpret_cast<unsigned>(destroy);
    slots[3] = factoryCreate;
    slots[4] = Local(supported);
    slots[5] = Local(create);
    slots[6] = Local(initialize);
}

struct Initialise {
    Initialise()
    {
        HMODULE const render = GetModuleHandleA("RenderSystem_7c.dll");
        auto* const noTextureSlots = Tables::NoTextureVtable;
        noTextureSlots[0] = Local("?CreateInstance@MultiPassNoTextureMaterial@Jet@@UBAPAVMaterial@2@XZ");
        noTextureSlots[1] = Local("??8MultiPassNoTextureMaterial@Jet@@UBA_NABVMaterial@1@@Z");
        noTextureSlots[2] = Imported(render, "?SetResourcePriority@Material@Jet@@UBAXM@Z");
        noTextureSlots[3] = Local("?GetType@MultiPassNoTextureMaterial@Jet@@UBAABVPString@2@XZ");
        noTextureSlots[4] = Local("?Activate@MultiPassNoTextureMaterial@Jet@@UAAXH@Z");
        noTextureSlots[5] = Local("?CreateGeometryChunk@MultiPassNoTextureMaterial@Jet@@UBAPAVGeometryChunk@2@IIIIW4GeometryType@Material@2@PAVGeometryChunkCreateHint@2@@Z");
        noTextureSlots[6] = Local("?DuplicateTexture@MultiPassNoTextureMaterial@Jet@@UAA?AV?$ResultClass@$1?results@Material@Jet@@2QBUResultTable@2@BW4Results@Material@Jet@@@2@H@Z");
        noTextureSlots[7] = Local("?GetTexture@MultiPassNoTextureMaterial@Jet@@UBAPBVTexture@2@H@Z");
        noTextureSlots[8] = Local("?GetTexture@MultiPassNoTextureMaterial@Jet@@UAAPAVTexture@2@H@Z");
        noTextureSlots[9] = Local("?SetTexture@MultiPassNoTextureMaterial@Jet@@UAA?AV?$ResultClass@$1?results@Material@Jet@@2QBUResultTable@2@BW4Results@Material@Jet@@@2@HABV?$AutoReference@VTexture@Jet@@@2@M@Z");
        noTextureSlots[10] = Local("?SetTexture@MultiPassNoTextureMaterial@Jet@@UAA?AV?$ResultClass@$1?results@Material@Jet@@2QBUResultTable@2@BW4Results@Material@Jet@@@2@HPBVResourceDatabase@2@ABVPString@2@MABVString@2@@Z");
        noTextureSlots[11] = Imported(render, "?GetNumPasses@Material@Jet@@UBAIXZ");
        noTextureSlots[12] = Local("?Bind@MultiPassNoTextureMaterial@Jet@@UAAXPAVDisplay@2@PAVViewPort@2@I@Z");
        noTextureSlots[13] = Local("?Unbind@MultiPassNoTextureMaterial@Jet@@UAAXPAVDisplay@2@PAVViewPort@2@I@Z");
        noTextureSlots[14] = Local("?CacheChunk@MultiPassNoTextureMaterial@Jet@@UBAXPAVDisplay@2@PAVViewPort@2@PAVGeometryChunk@2@PBV?$FastDynamicArray@PAVDisplayLight@Jet@@$0N@U?$Less@PAVDisplayLight@Jet@@PAV12@@2@@2@PBVMatrix4@2@@Z");
        noTextureSlots[15] = Local("?RenderChunk@MultiPassNoTextureMaterial@Jet@@UBAXPAVDisplay@2@PAVViewPort@2@PAVGeometryChunk@2@PBV?$FastDynamicArray@PAVDisplayLight@Jet@@$0N@U?$Less@PAVDisplayLight@Jet@@PAV12@@2@@2@PBVMatrix4@2@H@Z");
        noTextureSlots[16] = Local("?RenderNumChunks@MultiPassNoTextureMaterial@Jet@@UBAXPAVDisplay@2@PAVViewPort@2@PAPAVGeometryChunk@2@PAPBV?$FastDynamicArray@PAVDisplayLight@Jet@@$0N@U?$Less@PAVDisplayLight@Jet@@PAV12@@2@@2@PAPBVMatrix4@2@IH@Z");
        noTextureSlots[17] = Local("?RenderPrimitives@MultiPassNoTextureMaterial@Jet@@UBAXPAVDisplay@2@PAVViewPort@2@PAVGeometryChunk@2@PBV?$FastDynamicArray@PAVDisplayLight@Jet@@$0N@U?$Less@PAVDisplayLight@Jet@@PAV12@@2@@2@PBVMatrix4@2@IPBGIW4DPrimitive@2@H@Z");
        noTextureSlots[18] = Local("?AddProperty@MultiPassNoTextureMaterial@Jet@@UAAXABVPString@2@0@Z");
        noTextureSlots[19] = Imported(render, "?GetPropertyString@Material@Jet@@UBAABVPString@2@ABV32@AA_N@Z");
        noTextureSlots[20] = Imported(render, "?GetPropertyString@Material@Jet@@UBAABVPString@2@ABV32@@Z");
        noTextureSlots[21] = Imported(render, "?GetSortKey@Material@Jet@@UBAKXZ");
        noTextureSlots[22] = Imported(render, "?IsLoaded@Material@Jet@@UBA?AV?$ResultClass@$1?results@Material@Jet@@2QBUResultTable@2@BW4Results@Material@Jet@@@2@XZ");
        noTextureSlots[23] = Local("?UpdateTextureArray@MultiPassNoTextureMaterial@Jet@@MAAXXZ");
        InstanceSlots<0xd0, 0xc8, NoTextureDtor>(Tables::NoTextureInstanceVtable);

        auto* const oneTextureSlots = Tables::OneTextureVtable;
        std::memcpy(oneTextureSlots, Tables::NoTextureVtable, sizeof Tables::NoTextureVtable);
        oneTextureSlots[0] = Local("?CreateInstance@MultiPassOneTextureMaterial@Jet@@UBAPAVMaterial@2@XZ");
        oneTextureSlots[1] = Local("??8MultiPassOneTextureMaterial@Jet@@UBA_NABVMaterial@1@@Z");
        oneTextureSlots[3] = Local("?GetType@MultiPassOneTextureMaterial@Jet@@UBAABVPString@2@XZ");
        oneTextureSlots[4] = Local("?Activate@MultiPassOneTextureMaterial@Jet@@UAAXH@Z");
        oneTextureSlots[5] = Local("?CreateGeometryChunk@MultiPassOneTextureMaterial@Jet@@UBAPAVGeometryChunk@2@IIIIW4GeometryType@Material@2@PAVGeometryChunkCreateHint@2@@Z");
        oneTextureSlots[6] = Local("?DuplicateTexture@MultiPassOneTextureMaterial@Jet@@UAA?AV?$ResultClass@$1?results@Material@Jet@@2QBUResultTable@2@BW4Results@Material@Jet@@@2@H@Z");
        oneTextureSlots[7] = Local("?GetTexture@MultiPassOneTextureMaterial@Jet@@UBAPBVTexture@2@H@Z");
        oneTextureSlots[8] = Local("?GetTexture@MultiPassOneTextureMaterial@Jet@@UAAPAVTexture@2@H@Z");
        oneTextureSlots[9] = Local("?SetTexture@MultiPassOneTextureMaterial@Jet@@UAA?AV?$ResultClass@$1?results@Material@Jet@@2QBUResultTable@2@BW4Results@Material@Jet@@@2@HABV?$AutoReference@VTexture@Jet@@@2@M@Z");
        oneTextureSlots[10] = Local("?SetTexture@MultiPassOneTextureMaterial@Jet@@UAA?AV?$ResultClass@$1?results@Material@Jet@@2QBUResultTable@2@BW4Results@Material@Jet@@@2@HPBVResourceDatabase@2@ABVPString@2@MABVString@2@@Z");
        oneTextureSlots[12] = Local("?Bind@MultiPassOneTextureMaterial@Jet@@UAAXPAVDisplay@2@PAVViewPort@2@I@Z");
        oneTextureSlots[13] = Local("?Unbind@MultiPassOneTextureMaterial@Jet@@UAAXPAVDisplay@2@PAVViewPort@2@I@Z");
        oneTextureSlots[14] = Local("?CacheChunk@MultiPassOneTextureMaterial@Jet@@UBAXPAVDisplay@2@PAVViewPort@2@PAVGeometryChunk@2@PBV?$FastDynamicArray@PAVDisplayLight@Jet@@$0N@U?$Less@PAVDisplayLight@Jet@@PAV12@@2@@2@PBVMatrix4@2@@Z");
        oneTextureSlots[15] = Local("?RenderChunk@MultiPassOneTextureMaterial@Jet@@UBAXPAVDisplay@2@PAVViewPort@2@PAVGeometryChunk@2@PBV?$FastDynamicArray@PAVDisplayLight@Jet@@$0N@U?$Less@PAVDisplayLight@Jet@@PAV12@@2@@2@PBVMatrix4@2@H@Z");
        oneTextureSlots[16] = Local("?RenderNumChunks@MultiPassOneTextureMaterial@Jet@@UBAXPAVDisplay@2@PAVViewPort@2@PAPAVGeometryChunk@2@PAPBV?$FastDynamicArray@PAVDisplayLight@Jet@@$0N@U?$Less@PAVDisplayLight@Jet@@PAV12@@2@@2@PAPBVMatrix4@2@IH@Z");
        oneTextureSlots[17] = Local("?RenderPrimitives@MultiPassOneTextureMaterial@Jet@@UBAXPAVDisplay@2@PAVViewPort@2@PAVGeometryChunk@2@PBV?$FastDynamicArray@PAVDisplayLight@Jet@@$0N@U?$Less@PAVDisplayLight@Jet@@PAV12@@2@@2@PBVMatrix4@2@IPBGIW4DPrimitive@2@H@Z");
        oneTextureSlots[22] = Local("?IsLoaded@MultiPassOneTextureMaterial@Jet@@UBA?AV?$ResultClass@$1?results@Material@Jet@@2QBUResultTable@2@BW4Results@Material@Jet@@@2@XZ");
        oneTextureSlots[23] = Local("?UpdateTextureArray@MultiPassOneTextureMaterial@Jet@@MAAXXZ");
        oneTextureSlots[24] = Local("?AllocateGeometryMemory@MultiPassOneTextureMaterial@Jet@@MBAPAVGeometryChunk@2@IIIII@Z");
        oneTextureSlots[25] = Local("?RenderChunkPerVertex@MultiPassOneTextureMaterial@Jet@@MBAXPAVDisplay@2@PAVViewPort@2@PAVGeometryChunk@2@PBV?$FastDynamicArray@PAVDisplayLight@Jet@@$0N@U?$Less@PAVDisplayLight@Jet@@PAV12@@2@@2@PBVMatrix4@2@HIPBGIW4DPrimitive@2@@Z");
        InstanceSlots<0xdc, 0xd4, OneTextureDtor>(Tables::OneTextureInstanceVtable);

        auto* const bumpSlots = Tables::BumpVtable;
        std::memcpy(bumpSlots, Tables::OneTextureVtable, sizeof Tables::OneTextureVtable);
        bumpSlots[0] = Local("?CreateInstance@MultiPassBumpMaterial@Jet@@UBAPAVMaterial@2@XZ");
        bumpSlots[1] = Local("??8MultiPassBumpMaterial@Jet@@UBA_NABVMaterial@1@@Z");
        bumpSlots[3] = Local("?GetType@MultiPassBumpMaterial@Jet@@UBAABVPString@2@XZ");
        bumpSlots[4] = Local("?Activate@MultiPassBumpMaterial@Jet@@UAAXH@Z");
        bumpSlots[5] = Local("?CreateGeometryChunk@MultiPassBumpMaterial@Jet@@UBAPAVGeometryChunk@2@IIIIW4GeometryType@Material@2@PAVGeometryChunkCreateHint@2@@Z");
        bumpSlots[6] = Local("?DuplicateTexture@MultiPassBumpMaterial@Jet@@UAA?AV?$ResultClass@$1?results@Material@Jet@@2QBUResultTable@2@BW4Results@Material@Jet@@@2@H@Z");
        bumpSlots[7] = Local("?GetTexture@MultiPassBumpMaterial@Jet@@UBAPBVTexture@2@H@Z");
        bumpSlots[8] = Local("?GetTexture@MultiPassBumpMaterial@Jet@@UAAPAVTexture@2@H@Z");
        bumpSlots[9] = Local("?SetTexture@MultiPassBumpMaterial@Jet@@UAA?AV?$ResultClass@$1?results@Material@Jet@@2QBUResultTable@2@BW4Results@Material@Jet@@@2@HABV?$AutoReference@VTexture@Jet@@@2@M@Z");
        bumpSlots[10] = Local("?SetTexture@MultiPassBumpMaterial@Jet@@UAA?AV?$ResultClass@$1?results@Material@Jet@@2QBUResultTable@2@BW4Results@Material@Jet@@@2@HPBVResourceDatabase@2@ABVPString@2@MABVString@2@@Z");
        bumpSlots[22] = Local("?IsLoaded@MultiPassBumpMaterial@Jet@@UBA?AV?$ResultClass@$1?results@Material@Jet@@2QBUResultTable@2@BW4Results@Material@Jet@@@2@XZ");
        bumpSlots[23] = Local("?UpdateTextureArray@MultiPassBumpMaterial@Jet@@MAAXXZ");
        bumpSlots[24] = Local("?AllocateGeometryMemory@MultiPassBumpMaterial@Jet@@MBAPAVGeometryChunk@2@IIIII@Z");
        InstanceSlots<0xe0, 0xd8, BumpDtor>(Tables::BumpInstanceVtable);

        auto* const bump2Slots = Tables::Bump2Vtable;
        std::memcpy(bump2Slots, Tables::BumpVtable, sizeof Tables::BumpVtable);
        bump2Slots[0] = Local("?CreateInstance@MultiPassBump2Material@Jet@@UBAPAVMaterial@2@XZ");
        bump2Slots[1] = Local("??8MultiPassBump2Material@Jet@@UBA_NABVMaterial@1@@Z");
        bump2Slots[3] = Local("?GetType@MultiPassBump2Material@Jet@@UBAABVPString@2@XZ");
        bump2Slots[24] = Local("?AllocateGeometryMemory@MultiPassBump2Material@Jet@@MBAPAVGeometryChunk@2@IIIII@Z");
        InstanceSlots<0xe0, 0xd8, BumpDtor>(Tables::Bump2InstanceVtable);

        auto* const bumpSpecSlots = Tables::BumpSpecVtable;
        std::memcpy(bumpSpecSlots, Tables::BumpVtable, sizeof Tables::BumpVtable);
        bumpSpecSlots[0] = Local("?CreateInstance@MultiPassBumpSpecMaterial@Jet@@UBAPAVMaterial@2@XZ");
        bumpSpecSlots[1] = Local("??8MultiPassBumpSpecMaterial@Jet@@UBA_NABVMaterial@1@@Z");
        bumpSpecSlots[3] = Local("?GetType@MultiPassBumpSpecMaterial@Jet@@UBAABVPString@2@XZ");
        bumpSpecSlots[24] = Local("?AllocateGeometryMemory@MultiPassBumpSpecMaterial@Jet@@MBAPAVGeometryChunk@2@IIIII@Z");
        InstanceSlots<0xe0, 0xd8, BumpDtor>(Tables::BumpSpecInstanceVtable);

        auto* const bumpSpec2Slots = Tables::BumpSpec2Vtable;
        std::memcpy(bumpSpec2Slots, Tables::BumpSpecVtable, sizeof Tables::BumpSpecVtable);
        bumpSpec2Slots[0] = Local("?CreateInstance@MultiPassBumpSpec2Material@Jet@@UBAPAVMaterial@2@XZ");
        bumpSpec2Slots[1] = Local("??8MultiPassBumpSpec2Material@Jet@@UBA_NABVMaterial@1@@Z");
        bumpSpec2Slots[3] = Local("?GetType@MultiPassBumpSpec2Material@Jet@@UBAABVPString@2@XZ");
        bumpSpec2Slots[24] = Local("?AllocateGeometryMemory@MultiPassBumpSpec2Material@Jet@@MBAPAVGeometryChunk@2@IIIII@Z");
        InstanceSlots<0xe0, 0xd8, BumpDtor>(Tables::BumpSpec2InstanceVtable);

        PluginSlots(Tables::NoTexturePluginVtable,
                    &DeletingDtor<0x30, 0, NoTexturePluginDtor>,
                    "?IsSupported@MultiPassNoTextureMaterialPlugin@Jet@@UAA_NPAVDisplay@2@AAVPString@2@@Z",
                    "?CreateInstance@MultiPassNoTextureMaterialPlugin@Jet@@UBAPAVMaterial@2@PAVMaterialManager@2@PAVRenderKernel@2@@Z",
                    "?RegisterBuiltInPrograms@MultiPassNoTextureMaterialPlugin@Jet@@MBAXXZ");
        PluginSlots(Tables::OneTexturePluginVtable,
                    &DeletingDtor<0x70, 0, OneTexturePluginDtor>,
                    "?IsSupported@MultiPassOneTextureMaterialPlugin@Jet@@UAA_NPAVDisplay@2@AAVPString@2@@Z",
                    "?CreateInstance@MultiPassOneTextureMaterialPlugin@Jet@@UBAPAVMaterial@2@PAVMaterialManager@2@PAVRenderKernel@2@@Z",
                    "?InitializeLightRenders@MultiPassOneTextureMaterialPlugin@Jet@@MBA_NPAVRenderKernel@2@@Z");
        Tables::OneTexturePluginVtable[7] = Local("?InitializeFixedVertexType@MultiPassOneTextureMaterialPlugin@Jet@@MBAXPAVRenderKernel@2@@Z");
        Tables::OneTexturePluginVtable[8] = Local("?RegisterBuiltInPrograms@MultiPassOneTextureMaterialPlugin@Jet@@MBAXXZ");

        PluginSlots(Tables::BumpPluginVtable,
                    &DeletingDtor<0x70, 0, BumpPluginDtor>,
                    "?IsSupported@MultiPassBumpMaterialPlugin@Jet@@UAA_NPAVDisplay@2@AAVPString@2@@Z",
                    "?CreateInstance@MultiPassBumpMaterialPlugin@Jet@@UBAPAVMaterial@2@PAVMaterialManager@2@PAVRenderKernel@2@@Z",
                    "?InitializeCaches@MultiPassBumpMaterialPlugin@Jet@@MBA_NPAVRenderKernel@2@@Z");
        auto* const bump = Tables::BumpPluginVtable;
        bump[7] = Local("?InitializeLightRenders@MultiPassBumpMaterialPlugin@Jet@@MBA_NPAVRenderKernel@2@@Z");
        bump[8] = Local("?InitializeFixedVertexType@MultiPassBumpMaterialPlugin@Jet@@MBAXPAVRenderKernel@2@@Z");
        bump[9] = Local("?RegisterBuiltInPrograms@MultiPassBumpMaterialPlugin@Jet@@MBAXXZ");
        bump[10] = Local("?InitializeAmbientLightRenders@MultiPassBumpMaterialPlugin@Jet@@MBA_NPAVRenderKernel@2@@Z");
        bump[11] = Local("?InitializeParallelLightRenders@MultiPassBumpMaterialPlugin@Jet@@MBA_NPAVRenderKernel@2@@Z");
        bump[12] = Local("?InitializePointLightRenders@MultiPassBumpMaterialPlugin@Jet@@MBA_NPAVRenderKernel@2@@Z");
        bump[13] = Local("?InitializeSpotLightRenders@MultiPassBumpMaterialPlugin@Jet@@MBA_NPAVRenderKernel@2@@Z");
        bump[14] = Local("?InitializeCubeMapLightRenders@MultiPassBumpMaterialPlugin@Jet@@MBA_NPAVRenderKernel@2@@Z");
        bump[15] = Local("?InitializeCubeSpotLightRenders@MultiPassBumpMaterialPlugin@Jet@@MBA_NPAVRenderKernel@2@@Z");
        bump[16] = Local("?LoadLightPrograms@MultiPassBumpMaterialPlugin@Jet@@MBA_NPAVMultiPassLightRender@2@PAVRenderKernel@2@PBD2@Z");

        auto* const bump2 = Tables::Bump2PluginVtable;
        std::memcpy(bump2, bump, sizeof Tables::BumpPluginVtable);
        bump2[2] = reinterpret_cast<unsigned>(&DeletingDtor<0x70, 0, Bump2PluginDtor>);
        bump2[5] = Local("?CreateInstance@MultiPassBump2MaterialPlugin@Jet@@UBAPAVMaterial@2@PAVMaterialManager@2@PAVRenderKernel@2@@Z");
        bump2[8] = Local("?InitializeFixedVertexType@MultiPassBump2MaterialPlugin@Jet@@MBAXPAVRenderKernel@2@@Z");

        auto* const spec = Tables::BumpSpecPluginVtable;
        std::memcpy(spec, bump, sizeof Tables::BumpPluginVtable);
        spec[2] = reinterpret_cast<unsigned>(&DeletingDtor<0x70, 0, BumpSpecPluginDtor>);
        spec[4] = Local("?IsSupported@MultiPassBumpSpecMaterialPlugin@Jet@@UAA_NPAVDisplay@2@AAVPString@2@@Z");
        spec[5] = Local("?CreateInstance@MultiPassBumpSpecMaterialPlugin@Jet@@UBAPAVMaterial@2@PAVMaterialManager@2@PAVRenderKernel@2@@Z");
        spec[9] = Local("?RegisterBuiltInPrograms@MultiPassBumpSpecMaterialPlugin@Jet@@MBAXXZ");
        spec[11] = Local("?InitializeParallelLightRenders@MultiPassBumpSpecMaterialPlugin@Jet@@MBA_NPAVRenderKernel@2@@Z");
        spec[12] = Local("?InitializePointLightRenders@MultiPassBumpSpecMaterialPlugin@Jet@@MBA_NPAVRenderKernel@2@@Z");

        auto* const spec2 = Tables::BumpSpec2PluginVtable;
        std::memcpy(spec2, spec, sizeof Tables::BumpSpecPluginVtable);
        spec2[5] = Local("?CreateInstance@MultiPassBumpSpec2MaterialPlugin@Jet@@UBAPAVMaterial@2@PAVMaterialManager@2@PAVRenderKernel@2@@Z");
        spec2[8] = Local("?InitializeFixedVertexType@MultiPassBumpSpec2MaterialPlugin@Jet@@MBAXPAVRenderKernel@2@@Z");

        // The two local GeometryChunkTemplate instantiations supply all but
        // the deleting destructor and InitializeBuffers (slots 1 and 4).
        std::memcpy(Tables::BumpChunkTVtable, LocalExport(
            "??_7?$GeometryChunkTemplate@UPackedVertexPNTA@Jet@@VGeometryChunkSingleStream@2@@Jet@@6B@"),
            sizeof Tables::BumpChunkTVtable);
        std::memcpy(Tables::BumpChunkT2Vtable, LocalExport(
            "??_7?$GeometryChunkTemplate@UPackedVertexPNTTA@Jet@@VGeometryChunkSingleStream@2@@Jet@@6B@"),
            sizeof Tables::BumpChunkT2Vtable);
        Tables::BumpChunkTVtable[1] = reinterpret_cast<unsigned>(&DeletingDtor<0x64, 0, ChunkTDtor>);
        Tables::BumpChunkT2Vtable[1] = reinterpret_cast<unsigned>(&DeletingDtor<0x64, 0, ChunkT2Dtor>);
        Tables::BumpChunkTVtable[4] = Local("?InitializeBuffers@MultiPassBumpChunkT@Jet@@UAA_NPAVDisplay@2@_N@Z");
        Tables::BumpChunkT2Vtable[4] = Local("?InitializeBuffers@MultiPassBumpChunkT2@Jet@@UAA_NPAVDisplay@2@_N@Z");
        Tables::BumpChunkBaseVtable[0] = Tables::BumpChunkTBaseVtable[0] = Tables::BumpChunkT2BaseVtable[0] =
            Local("?CreateTangentVectors@MultiPassBumpChunkBase@Jet@@UAAXPAVGeometryChunk@2@@Z");

        Tables::LightRenderVtable[0] = Tables::MPLightRenderVtable[0] =
            Imported(GetModuleHandleA("KernelStandard_7c.dll"), "?DeleteThis@ReferenceCount@Jet@@MBAXXZ");
        Tables::LightRenderVtable[1] = reinterpret_cast<unsigned>(&DeletingDtor<0x38, 0, LightDtor>);
        Tables::MPLightRenderVtable[1] = reinterpret_cast<unsigned>(&DeletingDtor<0x50, 0, MPLightDtor>);
    }
};

Initialise initialise;

}  // namespace

}  // namespace FinalData
}  // namespace MultiPass

// The exported type names and identifiers. The texts are the original's (probe of the live module): the
// decorated names are the shortened "m." forms used by the material file syntax.
const PString MultiPassNoTextureMaterial::DECORATED_TYPE("m.mpnotex");
const PString MultiPassNoTextureMaterial::UNDECORATED_TYPE("mpnotex");
const PString MultiPassOneTextureMaterial::DECORATED_TYPE("m.mponetex");
const PString MultiPassOneTextureMaterial::UNDECORATED_TYPE("mponetex");
const PString MultiPassBumpMaterial::DECORATED_TYPE("m.mpbumptex");
const PString MultiPassBumpMaterial::UNDECORATED_TYPE("mpbumptex");
const PString MultiPassBump2Material::DECORATED_TYPE("m.mpbump2tex");
const PString MultiPassBump2Material::UNDECORATED_TYPE("mpbump2tex");
const PString MultiPassBumpSpecMaterial::DECORATED_TYPE("m.mpbumpspec");
const PString MultiPassBumpSpecMaterial::UNDECORATED_TYPE("mpbumpspec");
const PString MultiPassBumpSpec2Material::DECORATED_TYPE("m.mpbumpspec2");
const PString MultiPassBumpSpec2Material::UNDECORATED_TYPE("mpbumpspec2");

namespace {

const unsigned char kNoTextureUid[8] = {0x97, 0xd6, 0x74, 0x91, 0x4f, 0xb1, 0x70, 0x67};
const unsigned char kOneTextureUid[8] = {0x9c, 0x88, 0x23, 0xe9, 0x5c, 0xec, 0x1c, 0x9a};
const unsigned char kBumpUid[8] = {0xb1, 0xc0, 0x09, 0x62, 0x1e, 0x8f, 0x8a, 0xbe};
const unsigned char kBump2Uid[8] = {0xa1, 0xc1, 0x07, 0x52, 0x1e, 0x8f, 0xfd, 0xbc};
const unsigned char kBumpSpecUid[8] = {0xb1, 0xc0, 0x0a, 0x62, 0x1e, 0x8f, 0x8a, 0xce};
const unsigned char kBumpSpec2Uid[8] = {0xa1, 0xc1, 0x01, 0x52, 0x1e, 0x8f, 0xcd, 0xbc};

}  // namespace

const UId MultiPassNoTextureMaterial::UID(0x876282da, 0x2417, 0x4cc8, kNoTextureUid);
const UId MultiPassOneTextureMaterial::UID(0x6bc3a665, 0x6d12, 0x4f1c, kOneTextureUid);
const UId MultiPassBumpMaterial::UID(0xc39022f3, 0xc601, 0x40ba, kBumpUid);
const UId MultiPassBump2Material::UID(0xf39522a3, 0xc601, 0x52ca, kBump2Uid);
const UId MultiPassBumpSpecMaterial::UID(0xd39022f3, 0xc601, 0x40ba, kBumpSpecUid);
const UId MultiPassBumpSpec2Material::UID(0xe39522a3, 0xc601, 0x52ca, kBumpSpec2Uid);

}  // namespace Jet
