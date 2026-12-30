#include "LightTarget.h"

#include <jet/Render3DCoreCamera.h>
#include <jet/Render3DCoreLights.h>
#include <jet/RenderSystem.h>

namespace Jet {

LightTarget::LightTarget() = default;
LightTarget::~LightTarget() = default;

LightTarget::LightTarget(const LightTarget& source) : updateLighting(source.updateLighting)
{
    lights.AppendChunks(source.lights);
}

LightTarget& LightTarget::operator=(const LightTarget& source)
{
    lights.RemoveAll();
    lights.AppendChunks(source.lights);
    updateLighting = source.updateLighting;
    return *this;
}

void __cdecl LightTarget::InitInstance(LightTarget& target) const { target.updateLighting = true; }
bool __cdecl LightTarget::GetUpdateLighting() const { return updateLighting; }
void __cdecl LightTarget::SetUpdateLighting(bool value) { updateLighting = value; }
FastDynamicArray<DisplayLight*, 13>& __cdecl LightTarget::GetLights() { return lights; }
const FastDynamicArray<DisplayLight*, 13>& __cdecl LightTarget::GetLights() const { return lights; }
bool __cdecl LightTarget::HasLight(Light* light) { return lights.Find(light) != lights.End(); }

void __cdecl LightTarget::ClearLights()
{
    if (lights.First() == lights.End()) return;
    lights.RemoveAll();
    SetUpdateLighting(true);
}

void __cdecl LightTarget::AddLight(Light* light)
{
    lights.Add(light);
    SetUpdateLighting(true);
}

void __cdecl LightTarget::RemoveLight(Light* light)
{
    auto item = lights.Find(light);
    if (item == lights.End()) return;
    lights.Remove(item);
    SetUpdateLighting(true);
}

void __cdecl LightTarget::CalculateLighting(Display* display, ViewPort& port, const Matrix4& model, unsigned count,
                                            AutoReferenceArray<AutoReference<GeometryChunk>>& chunks,
                                            AutoReferenceArray<AutoReference<Material>>& materials)
{
    if (!count) return;
    const Color ambient = display->GetGlobalAmbient();
    for (unsigned i = 0; i < count; ++i)
        chunks.Data()[i].Get()->ResetToAmbient(display, materials.Data()[i].Get(), ambient);
    for (auto item = lights.First(); item != lights.End(); ++item) {
        auto* light = static_cast<Light*>(*item);
        if (!light->GetEnabled()) continue;
        light->SetLightingBegin();
        for (unsigned i = 0; i < count; ++i)
            chunks.Data()[i].Get()->UpdateLighting(display, light, materials.Data()[i].Get(),
                                                  port.GetCamera()->GetViewTransform(), model);
    }
}

}
