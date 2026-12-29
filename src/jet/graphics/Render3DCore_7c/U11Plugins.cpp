// Render3DCore_7c U11: factory registration (0x608e0) and its two private template instances.
#include "Tails2.h"

#include <jet/GfxLanguage.h>
#include <jet/Render3DCoreMaterials.h>
#include <jet/Render3DCoreMultiPass.h>

namespace Jet {
namespace {

// RegisterBuiltInPrograms retains the text pointer after parsing the list (0x60050).
constexpr char kAnimationProgram[] = {
#include "AnimatedLit.inc"
};

// The exported constructors are __thiscall aliases. Preserve Jet's new-expression cleanup on a throw.
template <class... Args>
void* Construct(unsigned size, const char* name, Args... args)
{
    using Ctor = void*(__thiscall*)(void*, Args...);
    const auto ctor = reinterpret_cast<Ctor>(MultiPass::LocalExport(name));
    void* memory = Alloc::New(size);
    if (!memory) return nullptr;
    try {
        return ctor(memory, args...);
    } catch (...) {
        Alloc::Delete(memory);
        throw;
    }
}

void AnimatedPlugin(unsigned size, const char* constructor)
{
    Construct(size, constructor);
    VertexProgramManager::RegisterBuiltInPrograms(PString("AnimationProgram"), kAnimationProgram);
}

}  // namespace

// 0x60310 / 0x60930: unlike AutoTex, Billboard's material constructor is an exported thunk.
template <>
class StdMaterialPluginTemplate<BillboardMaterial> : public StdMaterialPlugin {
public:
    StdMaterialPluginTemplate() : StdMaterialPlugin(BillboardMaterial::UNDECORATED_TYPE, BillboardMaterial::UID) {}

    Material* __cdecl CreateInstance(MaterialManager* manager, RenderKernel* kernel) const override
    {
        CreatePluginResources(kernel);
        auto* material = static_cast<Material*>(Construct(sizeof(BillboardMaterial),
            "??0BillboardMaterial@Jet@@QAE@PAVMaterialManager@1@PAVMaterialChunkCache@1@PAVAlphaMaskCache@1@PAVAlphaBlendCache@1@@Z",
            manager, chunks, mask, blend, true));
        AssignFactory(material);
        return material;
    }

private:
    MaterialChunkCache* chunks = nullptr;
    AlphaBlendCache* blend = nullptr;
    AlphaMaskCache* mask = nullptr;
};
JET_LAYOUT32(sizeof(StdMaterialPluginTemplate<BillboardMaterial>) == 0x2c);
JET_LAYOUT32(sizeof(BillboardMaterial) == 0xb4);

extern "C" void __cdecl JetGetPluginsRender3DCore()
{
    AnimatedPlugin(0x2c, "??0AutoTexMaterialPlugin@Jet@@QAE@XZ");
    AnimatedPlugin(0x30, "??0NoTextureMaterialPlugin@Jet@@QAE@XZ");
    AnimatedPlugin(0x34, "??0OneTextureMaterialPlugin@Jet@@QAE@XZ");
    AnimatedPlugin(0x34, "??0OneTextureNoAlphaMaterialPlugin@Jet@@QAE@XZ");
    new StdMaterialPluginTemplate<BillboardMaterial>;
    Construct(0x5c, "??0GlossMaterialPlugin@Jet@@QAE@XZ");
    Construct(0x28, "??0GenericShaderMaterialPlugin@Jet@@QAE@XZ");
    Construct(0x5c, "??0ReflectiveMaterialPlugin@Jet@@QAE@XZ");
    Construct(0x70, "??0MultiPassBumpMaterialPlugin@Jet@@QAE@XZ");
    Construct(0x70, "??0MultiPassBump2MaterialPlugin@Jet@@QAE@XZ");
    Construct(0x70, "??0MultiPassBumpSpecMaterialPlugin@Jet@@QAE@XZ");
    Construct(0x70, "??0MultiPassBumpSpec2MaterialPlugin@Jet@@QAE@XZ");
    Construct(0x30, "??0MultiPassNoTextureMaterialPlugin@Jet@@QAE@XZ");
    Construct(0x70, "??0MultiPassOneTextureMaterialPlugin@Jet@@QAE@XZ");
    const UId resourceGroup("4C414E80-BBDA-11d4-9AD7-0001025364B8");
    new ResourceType<SplineResource>{PString("spline.txt"), UId("5DF2F752-7B88-4851-972E-89650705F901"), resourceGroup};
    Construct(0x34, "??0ColorOneTextureMaterialPlugin@Jet@@QAE@XZ");
}

}  // namespace Jet
