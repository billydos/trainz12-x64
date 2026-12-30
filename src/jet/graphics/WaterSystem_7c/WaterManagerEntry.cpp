// Unit U10: JetGetPluginsWaterSystem, the module's plugin entry. Registration order follows the original at
// 0x100162f0: the four material factories, the WaterAnimationPN factory, then the ocean-simulation and generic
// water manager factories under WaterManager::groupUid.
#include "WaterMaterialFresWavePlugin.h"

#include "WaterManager.h"
#include "WaterManagerGeneric.h"
#include "WaterManagerOceanSim.h"

#include <jet/GfxLanguage.h>
#include <jet/Plugin.h>
#include <jet/PString.h>
#include <jet/UId.h>
#include <jet/WaterAnimation.h>
#include <jet/WaterMaterial.h>

namespace {

#include "WaterPrograms.inc"

// 0x15dc0: the programs are shared by all factories and registered only once per module.
void RegisterWaterPrograms()
{
    using namespace Jet;
    static bool registered;
    if (registered) return;
    VertexProgramManager::RegisterBuiltInPrograms(WaterMaterial::vsWaterMat, kVsWaterMat);
    VertexProgramManager::RegisterBuiltInPrograms(WaterMaterial::vsWaterTexInterp, kVsWaterTexInterp);
    TextureCombinerManager::RegisterBuiltInPrograms(WaterMaterial::psWaterMatWaveAnim, kPsWaterMatWaveAnim);
    TextureCombinerManager::RegisterBuiltInPrograms(WaterMaterial::psWaterMatWaveAnimRefl, kPsWaterMatWaveAnimRefl);
    TextureCombinerManager::RegisterBuiltInPrograms(WaterMaterial::psWaterMatWaveRefl, kPsWaterMatWaveRefl);
    TextureCombinerManager::RegisterBuiltInPrograms(WaterMaterial::psWaterMatInterp, kPsWaterMatInterp);
    registered = true;
}

}  // namespace

extern "C" void __cdecl WsJetGetPluginsWaterSystem()
{
    // 0x10015f10, 0x10015f90, 0x10016010, 0x10016270
    new Jet::WaterBumpMaterialPlugin;
    RegisterWaterPrograms();
    new Jet::WaterOceanMaterialPlugin;
    new Jet::WaterMaterialFresWavePlugin;
    new Jet::WaterMaterialOneTexPlugin;

    // 0x100160c0
    Jet::RegisterWaterAnimationFactory();

    // 0x10016150, 0x100161e0
    new Jet::PluginFactoryOf<Jet::WaterManagerOceanSim, Jet::WaterManager>(
        Jet::WaterManagerOceanSim::MANAGER_NAME, Jet::UId("FBE986AD-89CD-4298-84C3-7B2D2F347899"),
        Jet::WaterManager::groupUid);
    new Jet::PluginFactoryOf<Jet::WaterManagerGeneric, Jet::WaterManager>(
        Jet::WaterManagerGeneric::MANAGER_NAME, Jet::UId("00A106DC-1BBC-4078-AE59-99EA0AF8042A"),
        Jet::WaterManager::groupUid);
}
