// Water material factories inherit the six-slot MaterialPlugin ABI, including its bare CreateInstance.
#pragma once

#include <jet/Render3DCoreMaterials.h>

namespace Jet {

class Display;
class MaterialManager;
class RenderKernel;
class VertexType;

class WaterBumpMaterialPlugin : public MaterialPlugin {
public:
    WaterBumpMaterialPlugin();
    WaterBumpMaterialPlugin(const WaterBumpMaterialPlugin&);
    ~WaterBumpMaterialPlugin() override;
    WaterBumpMaterialPlugin& operator=(const WaterBumpMaterialPlugin&);
    bool __cdecl IsSupported(Display*, PString&) override;
    Material* __cdecl CreateInstance(MaterialManager*, RenderKernel*) const override;
    JET_HEAP_ARRAYS
protected:
    WaterBumpMaterialPlugin(const PString&, const UId&);
};
JET_LAYOUT32(sizeof(WaterBumpMaterialPlugin) == 0x20);

class WaterOceanMaterialPlugin : public MaterialPlugin {
public:
    WaterOceanMaterialPlugin();
    WaterOceanMaterialPlugin(const WaterOceanMaterialPlugin&);
    ~WaterOceanMaterialPlugin() override;
    WaterOceanMaterialPlugin& operator=(const WaterOceanMaterialPlugin&);
    bool __cdecl IsSupported(Display*, PString&) override;
    Material* __cdecl CreateInstance(MaterialManager*, RenderKernel*) const override;
    JET_HEAP_ARRAYS
protected:
    WaterOceanMaterialPlugin(const PString&, const UId&);
};
JET_LAYOUT32(sizeof(WaterOceanMaterialPlugin) == 0x20);

class WaterMaterialFresWavePlugin : public MaterialPlugin {
public:
    WaterMaterialFresWavePlugin();
    WaterMaterialFresWavePlugin(const WaterMaterialFresWavePlugin& other);
    ~WaterMaterialFresWavePlugin() override;
    WaterMaterialFresWavePlugin& operator=(const WaterMaterialFresWavePlugin& other);

    Material* __cdecl CreateInstance(MaterialManager* manager, RenderKernel* kernel) const override;
    bool __cdecl IsSupported(Display* display, PString& reason) override;
    JET_HEAP_ARRAYS
protected:
    WaterMaterialFresWavePlugin(const PString& name, const UId& id);
    void CreatePluginResources(RenderKernel* kernel) const;

public:
    Display* display;        // +0x20
    VertexType* vertexType;  // +0x24
    void* stageNodes[10];    // +0x28 .. +0x4c
};

JET_LAYOUT32(sizeof(WaterMaterialFresWavePlugin) == 0x50);
JET_LAYOUT32(offsetof(WaterMaterialFresWavePlugin, display) == 0x20);
JET_LAYOUT32(offsetof(WaterMaterialFresWavePlugin, vertexType) == 0x24);
JET_LAYOUT32(offsetof(WaterMaterialFresWavePlugin, stageNodes) == 0x28);

// 0x20 bytes
class WaterMaterialOneTexPlugin : public MaterialPlugin {
public:
    WaterMaterialOneTexPlugin();
    WaterMaterialOneTexPlugin(const WaterMaterialOneTexPlugin&);
    ~WaterMaterialOneTexPlugin() override;
    WaterMaterialOneTexPlugin& operator=(const WaterMaterialOneTexPlugin&);
    JET_HEAP_ARRAYS
    Material* __cdecl CreateInstance(MaterialManager* manager, RenderKernel* kernel) const override;
    bool __cdecl IsSupported(Display* display, PString& reason) override;
};
JET_LAYOUT32(sizeof(WaterMaterialOneTexPlugin) == 0x20);

}  // namespace Jet


