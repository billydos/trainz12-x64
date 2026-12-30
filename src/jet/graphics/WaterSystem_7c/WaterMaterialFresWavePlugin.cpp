// FresWave factory resources and material creation.
#include "WaterMaterialFresWavePlugin.h"

#include <jet/Geometry.h>
#include <jet/RenderSystem.h>
#include <jet/VCall.h>

#include "WaterMaterialFresWave.h"

namespace Jet {

// 0x10012a00
WaterMaterialFresWavePlugin::WaterMaterialFresWavePlugin()
    : MaterialPlugin(WaterMaterialFresWave::UNDECORATED_TYPE, WaterMaterialFresWave::uid),
      display(nullptr), vertexType(nullptr), stageNodes{} {}

// 0x12a50 (protected: the factory the plugin system makes by name and id)
WaterMaterialFresWavePlugin::WaterMaterialFresWavePlugin(const PString& name, const UId& id)
    : MaterialPlugin(name, id), display(nullptr), vertexType(nullptr) {}

// 0x12900
WaterMaterialFresWavePlugin::WaterMaterialFresWavePlugin(const WaterMaterialFresWavePlugin&) = default;
WaterMaterialFresWavePlugin& WaterMaterialFresWavePlugin::operator=(const WaterMaterialFresWavePlugin&) = default;

// 0x12a80
WaterMaterialFresWavePlugin::~WaterMaterialFresWavePlugin()
{
    if (vertexType) vertexType->ReleaseReference();
    if (display) {
        for (void* node : stageNodes)
            if (node) VCall<void>(display, 0x124, node);
    }
}

// 0x13f10 (the shared always-true body)
bool __cdecl WaterMaterialFresWavePlugin::IsSupported(Display*, PString&) { return true; }

// 0x12b20
void WaterMaterialFresWavePlugin::CreatePluginResources(RenderKernel* kernel) const
{
    if (vertexType || !kernel) return;
    auto* const self = const_cast<WaterMaterialFresWavePlugin*>(this);
    self->display = kernel->GetDisplay();
    if (!self->display) return;

    void* const memory = Alloc::New(0x24);
    auto* const type = memory ? ::new (memory) VertexType(static_cast<VertexTypeID>(99)) : nullptr;
    self->vertexType = type;
    if (!type) return;
    type->CreateStreams(1);
    type->CreateItems(0, 4);
    const PString empty;
    type->AddItem(0, static_cast<VertexItemType>(1), -1, static_cast<DVertexItemDataType>(0),
                  static_cast<VertexItemSemanticType>(1), empty, -1, static_cast<VertexType::BoolEnum>(-1));
    type->AddItem(0, static_cast<VertexItemType>(0x18), 2, static_cast<DVertexItemDataType>(7),
                  static_cast<VertexItemSemanticType>(1), empty, -1, static_cast<VertexType::BoolEnum>(-1));
    type->AddItem(0, static_cast<VertexItemType>(0x19), 4, static_cast<DVertexItemDataType>(7),
                  static_cast<VertexItemSemanticType>(1), empty, -1, static_cast<VertexType::BoolEnum>(-1));
    type->AddItem(0, static_cast<VertexItemType>(0xf), -1, static_cast<DVertexItemDataType>(0),
                  static_cast<VertexItemSemanticType>(1), empty, -1, static_cast<VertexType::BoolEnum>(-1));
    type->RegisterName(WaterMaterialFresWave::vertexName);
    VCall<void>(self->display, 0x38, type, 0, 0);

    auto create = [self](int slot, int flag, int first, int second) {
        void* const node = CreateWaterStageNode(self->display, flag, first, second);
        self->stageNodes[(slot - 0x28) / 4] = node;
        return node != nullptr;
    };
    auto destroy = [self](int slot) {
        void*& node = self->stageNodes[(slot - 0x28) / 4];
        if (node) VCall<void>(self->display, 0x124, node);
        node = nullptr;
    };

    if (create(0x28, 0, 0, 1) && !create(0x2c, 1, 2, 3)) destroy(0x28);
    if (create(0x30, 0, 10, 11) && !create(0x34, 1, 12, 13)) destroy(0x30);
    if (create(0x40, 0, 14, 16)) {
        create(0x44, 0, 15, 16);
        create(0x48, 1, 17, 18);
        if (!stageNodes[7] || !stageNodes[8]) {
            destroy(0x30);
            destroy(0x44);
            destroy(0x48);
        }
    }
    create(0x4c, 0, 4, 5);
    if (!create(0x38, 0, 6, 7)) return;
    if (!create(0x3c, 1, 8, 9)) destroy(0x38);
}

// 0x12f00
Material* __cdecl WaterMaterialFresWavePlugin::CreateInstance(MaterialManager* manager, RenderKernel* kernel) const
{
    CreatePluginResources(kernel);
    auto* material = new WaterMaterialFresWave(manager, const_cast<void**>(stageNodes));
    AssignFactory(material);
    return material;
}

}  // namespace Jet
