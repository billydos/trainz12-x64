// JFP4.1: real material registry, RenderKernel and DisplayNull. No import or vtable patches.
#include <jet/Render3DCoreMaterials.h>
#include <jet/RenderSystem.h>
#include <jet/VCall.h>
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>

using namespace Jet;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "material:%d: %s\n", __LINE__, #expr); std::exit(2); } } while (0)

template<class F> static F render(const char* name)
{
    const auto address = GetProcAddress(GetModuleHandleA("RenderSystem_7c.dll"), name);
    CHECK(address);
    return reinterpret_cast<F>(address);
}

static void bind(Material& material, Display& display)
{
    const auto blend = render<void(__cdecl*)(Material*, Src::Factor, Dst::Factor)>(
        "?SetBlendMode@Material@Jet@@QAAXW4Factor@Src@2@W43Dst@2@@Z");
    const auto twoSided = render<void(__cdecl*)(Material*, bool)>("?SetTwoSided@Material@Jet@@QAAX_N@Z");
    blend(&material, Src::SRC_SRC_ALPHA, Dst::DST_ONE_MINUS_SRC_ALPHA);
    twoSided(&material, true);
    auto state = [&](bool enabled, Src::Factor source, Dst::Factor destination, int cull) {
        Src::Factor s;
        Dst::Factor d;
        display.GetAlphaBlendFunction(s, d);
        CHECK(display.GetAlphaBlendMode() == enabled && s == source && d == destination);
        CHECK(display.GetCullMode() == cull);
        std::printf(" %d:%d/%d/%d", enabled, s, d, cull);
    };
    for (Dst::Factor previous : {Dst::DST_ZERO, Dst::DST_ONE}) {
        display.SetCullMode(static_cast<DCull>(1));
        display.SetAlphaBlendMode(false);
        display.SetAlphaBlendFunction(Src::SRC_ONE, previous);
        std::printf("blend");
        material.Bind(&display, nullptr, 1);
        state(false, Src::SRC_ONE, previous, 1);
        material.Bind(&display, nullptr, 0);
        state(true, Src::SRC_SRC_ALPHA, Dst::DST_ONE_MINUS_SRC_ALPHA, 0);
        material.Unbind(&display, nullptr, 1);
        state(true, Src::SRC_SRC_ALPHA, Dst::DST_ONE_MINUS_SRC_ALPHA, 0);
        material.Unbind(&display, nullptr, 0);
        state(false, Src::SRC_ONE, previous, 1);
        std::puts("");
    }
}

static void exercise()
{
    OS os("material", "", nullptr, nullptr);
    os.GetOptions()->ProcessRaw("-NullRender");
    alignas(void*) unsigned char storage[0xe8]{};
    auto* kernel = render<RenderKernel*(__thiscall*)(void*, SceneGraph*, float)>(
        "??0RenderKernel@Jet@@QAE@PAVSceneGraph@1@M@Z")(storage, nullptr, 0);
    CHECK(VCall<bool>(kernel, 0x14, &os, nullptr));
    auto* manager = kernel->GetMaterialManager();
    CHECK(manager && manager->kernel == kernel && manager->textures == kernel->GetTextureManager());
    const int base = manager->GetReferenceCount();
    const unsigned count = manager->materials.count;
    Material* material = nullptr;
    CHECK(manager->Create(material, PString("untyped")).code == 6 && !material);
    CHECK(manager->Create(material, PString("badm.jfp_missing")).code == 2 && !material);
    CHECK(manager->materials.count == count && manager->GetReferenceCount() == base);
    const PString name("RoOFm.notex"), next("sidem.notex"), plain("side"), type("notex");
    CHECK(!manager->Find(name) && manager->Create(material, name).code == 0 && material);
    CHECK(GetModuleHandleA("Render3DCore_7c.dll") && material->GetType() == type);
    CHECK(material->materialManager == manager && material->GetReferenceCount() == 1);
    CHECK(material->decoratedName == name && material->undecoratedName == PString("roof"));
    CHECK(material->creationType == type && material->requestName == name);
    CHECK(manager->GetReferenceCount() == base + 1 && manager->materials.count == count + 1);
    Material* second = nullptr;
    CHECK(manager->Create(second, name).code == 0 && second == material && second->GetReferenceCount() == 2);
    CHECK(!second->ReleaseReference() && material->GetReferenceCount() == 1);
    std::printf("reject=6,2 type=%s plain=%s hit-refs=2,1\n", material->GetType().Text(), material->undecoratedName.Text());

    const PString key("jfp.tint"), color("blue");
    bool found = true;
    const auto& absent = material->GetPropertyString(key, found);
    CHECK(!found && &absent == &Material::STRING_NOT_FOUND);
    material->AddProperty(key, PString("red"));
    material->AddProperty(key, color);
    CHECK(material->GetPropertyString(key, found) == color && found && material->GetNumProperties() == 1);
    const auto rename = render<bool(__cdecl*)(Material*, const PString&, const PString&)>(
        "?Rename@Material@Jet@@QAA_NABVPString@2@0@Z");
    CHECK(!rename(material, name, plain) && manager->Find(name) == material);
    CHECK(rename(material, next, plain) && !manager->Find(name) && manager->Find(next) == material);
    CHECK(material->undecoratedName == plain && material->requestName == name);
    std::printf("renamed=%s request=%s property=%s\n", material->decoratedName.Text(),
                material->requestName.Text(), material->GetPropertyString(key).Text());
    CHECK(kernel->GetDisplay() && material->GetNumPasses() == 1);
    bind(*material, *kernel->GetDisplay());
    CHECK(material->ReleaseReference() && !manager->Find(next));
    CHECK(manager->GetReferenceCount() == base && manager->materials.count == count);
    render<void(__thiscall*)(RenderKernel*)>("??1RenderKernel@Jet@@UAE@XZ")(kernel);
}

int main()
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    exercise();
    std::puts("complete");
}
