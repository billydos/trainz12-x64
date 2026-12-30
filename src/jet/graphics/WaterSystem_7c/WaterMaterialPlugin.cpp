#include "WaterMaterialFresWavePlugin.h"
#include "WaterMaterialOneTex.h"

namespace Jet {

// 0x15a70: Bump and Ocean require both vertex programs and texture combiners.
static bool SupportsWaterPrograms(Display* display)
{
    const auto* bytes = reinterpret_cast<const unsigned char*>(display);
    return bytes[0x212] && bytes[0x211];
}

WaterBumpMaterialPlugin::WaterBumpMaterialPlugin()
    : MaterialPlugin(WaterBumpMaterial::UNDECORATED_TYPE, WaterBumpMaterial::uid) {}
WaterBumpMaterialPlugin::WaterBumpMaterialPlugin(const PString& name, const UId& id) : MaterialPlugin(name, id) {}
WaterBumpMaterialPlugin::WaterBumpMaterialPlugin(const WaterBumpMaterialPlugin&) = default;
WaterBumpMaterialPlugin::~WaterBumpMaterialPlugin() = default;
WaterBumpMaterialPlugin& WaterBumpMaterialPlugin::operator=(const WaterBumpMaterialPlugin&) = default;

bool __cdecl WaterBumpMaterialPlugin::IsSupported(Display* display, PString&) { return SupportsWaterPrograms(display); }

Material* __cdecl WaterBumpMaterialPlugin::CreateInstance(MaterialManager* manager, RenderKernel*) const
{
    auto* material = new WaterBumpMaterial(manager);
    AssignFactory(material);
    return material;
}

WaterOceanMaterialPlugin::WaterOceanMaterialPlugin()
    : MaterialPlugin(WaterOceanMaterial::UNDECORATED_TYPE, WaterOceanMaterial::uid) {}
WaterOceanMaterialPlugin::WaterOceanMaterialPlugin(const PString& name, const UId& id) : MaterialPlugin(name, id) {}
WaterOceanMaterialPlugin::WaterOceanMaterialPlugin(const WaterOceanMaterialPlugin&) = default;
WaterOceanMaterialPlugin::~WaterOceanMaterialPlugin() = default;
WaterOceanMaterialPlugin& WaterOceanMaterialPlugin::operator=(const WaterOceanMaterialPlugin&) = default;

bool __cdecl WaterOceanMaterialPlugin::IsSupported(Display* display, PString&) { return SupportsWaterPrograms(display); }

Material* __cdecl WaterOceanMaterialPlugin::CreateInstance(MaterialManager* manager, RenderKernel*) const
{
    auto* material = new WaterOceanMaterial(manager);
    AssignFactory(material);
    return material;
}

WaterMaterialOneTexPlugin::WaterMaterialOneTexPlugin()
    : MaterialPlugin(WaterMaterialOneTex::UNDECORATED_TYPE, WaterMaterialOneTex::uid) {}
WaterMaterialOneTexPlugin::WaterMaterialOneTexPlugin(const WaterMaterialOneTexPlugin&) = default;
WaterMaterialOneTexPlugin::~WaterMaterialOneTexPlugin() = default;
WaterMaterialOneTexPlugin& WaterMaterialOneTexPlugin::operator=(const WaterMaterialOneTexPlugin&) = default;

bool __cdecl WaterMaterialOneTexPlugin::IsSupported(Display*, PString&) { return true; }

Material* __cdecl WaterMaterialOneTexPlugin::CreateInstance(MaterialManager* manager, RenderKernel*) const
{
    auto* material = new WaterMaterialOneTex(manager);
    AssignFactory(material);
    return material;
}

}  // namespace Jet
