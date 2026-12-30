#pragma once

#include <jet/Geometry.h>
#include <jet/InputSystem.h>

namespace Jet {

class Light;

class LightTarget {
public:
    LightTarget();
    LightTarget(const LightTarget& source);
    LightTarget& operator=(const LightTarget& source);
    ~LightTarget();

    virtual bool __cdecl GetUpdateLighting() const;
    virtual void __cdecl SetUpdateLighting(bool value);
    virtual void __cdecl ClearLights();
    virtual void __cdecl AddLight(Light* light);
    virtual void __cdecl RemoveLight(Light* light);
    virtual bool __cdecl HasLight(Light* light);
    virtual void __cdecl UpdateLighting(Display*, ViewPort&, const Matrix4&, bool) = 0;

    FastDynamicArray<DisplayLight*, 13>& __cdecl GetLights();
    const FastDynamicArray<DisplayLight*, 13>& __cdecl GetLights() const;

    FastDynamicArray<DisplayLight*, 13> lights;
    bool updateLighting = true;

protected:
    void __cdecl InitInstance(LightTarget& target) const;
    virtual void __cdecl CalculateLighting(Display* display, ViewPort& port, const Matrix4& model, unsigned count,
                                           AutoReferenceArray<AutoReference<GeometryChunk>>& chunks,
                                           AutoReferenceArray<AutoReference<Material>>& materials);
};
JET_LAYOUT32(sizeof(LightTarget) == 0xc && offsetof(LightTarget, updateLighting) == 8);

}
