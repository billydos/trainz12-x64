#pragma once

#include <jet/Render3DCoreMaterials.h>

namespace Jet {

class HazeChunkCache;
class PreHazeChunkCache;

class HazeMaterial : public Material {
public:
    static const PString DECORATED_TYPE;
    static const PString UNDECORATED_TYPE;
    static const UId UID;
    static bool __cdecl IsSupported(Display* display);

    HazeMaterial(MaterialManager* manager, HazeChunkCache* cache);
    ~HazeMaterial() override;
    Material* __cdecl CreateInstance() const override;
    bool __cdecl operator==(const Material& other) const override;
    const PString& __cdecl GetType() const override;
    void __cdecl Activate(int detail) override;
    GeometryChunk* __cdecl CreateGeometryChunk(unsigned vertices, unsigned primitives, unsigned indices,
                                               unsigned faceNormals, GeometryType type,
                                               GeometryChunkCreateHint* hint) const override;
    Result __cdecl DuplicateTexture(int type) override;
    Texture* __cdecl GetTexture(int type) override;
    const Texture* __cdecl GetTexture(int type) const override;
    Result __cdecl SetTexture(int type, const ResourceDatabase* db, const PString& name, float amount,
                              const String& request) override;
    Result __cdecl SetTexture(int type, const AutoReference<Texture>& texture, float amount) override;
    void __cdecl Bind(Display* display, ViewPort* view, unsigned pass) override;
    void __cdecl Unbind(Display* display, ViewPort* view, unsigned pass) override;
    void __cdecl CacheChunk(Display* display, ViewPort* view, GeometryChunk* chunk,
                            const DisplayLightPtrList* lights, const Matrix4* modelView) const override;
    void __cdecl RenderChunk(Display* display, ViewPort* view, GeometryChunk* chunk,
                             const DisplayLightPtrList* lights, const Matrix4* modelView, int pass) const override;
    void __cdecl RenderNumChunks(Display* display, ViewPort* view, GeometryChunk** chunks,
                                 const DisplayLightPtrList** lights, const Matrix4** modelViews,
                                 unsigned count, int pass) const override;
    void __cdecl RenderPrimitives(Display* display, ViewPort* view, GeometryChunk* chunk,
                                  const DisplayLightPtrList* lights, const Matrix4* modelView,
                                  unsigned count, const unsigned short* indices, unsigned primitives,
                                  DPrimitive primitive, int pass) const override;

protected:
    bool __cdecl Equals(const HazeMaterial& other) const;
    void __cdecl InitInstance(HazeMaterial& instance) const;
    void __cdecl SetDisplayState(Display* display) const;
    void __cdecl ClearDisplayState(Display* display) const;

private:
    HazeChunkCache* cache;
};

class HazeOneTextureMaterial : public OneTextureMaterial {
public:
    static const PString DECORATED_TYPE;
    static const PString UNDECORATED_TYPE;
    static const UId UID;

    HazeOneTextureMaterial(MaterialManager* manager, PreHazeChunkCache* cache, AlphaBlendCache* blend);
    ~HazeOneTextureMaterial() override;
    Material* __cdecl CreateInstance() const override;
    const PString& __cdecl GetType() const override;
    void __cdecl CacheChunk(Display* display, ViewPort* view, GeometryChunk* chunk,
                            const DisplayLightPtrList* lights, const Matrix4* modelView) const override;

private:
    PreHazeChunkCache* cache;
};

class HazeMaterialPlugin : public MaterialPlugin {
public:
    HazeMaterialPlugin();
    HazeMaterialPlugin(const HazeMaterialPlugin& other);
    HazeMaterialPlugin& operator=(const HazeMaterialPlugin& other);
    ~HazeMaterialPlugin() override;
    bool __cdecl IsSupported(Display* display, PString& reason) override;
    Material* __cdecl CreateInstance(MaterialManager* manager, RenderKernel* kernel) const override;

private:
    mutable HazeChunkCache* cache = nullptr;
};

class HazeOneTextureMaterialPlugin : public OneTextureMaterialPlugin {
public:
    HazeOneTextureMaterialPlugin();
    HazeOneTextureMaterialPlugin(const HazeOneTextureMaterialPlugin& other);
    HazeOneTextureMaterialPlugin& operator=(const HazeOneTextureMaterialPlugin& other);
    ~HazeOneTextureMaterialPlugin() override;
    Material* __cdecl CreateInstance(MaterialManager* manager, RenderKernel* kernel) const override;

protected:
    HazeOneTextureMaterialPlugin(const PString& name, const UId& id);

private:
    // Core's exported constructor and assignment own this tail of OneTextureMaterialPlugin.
    MaterialChunkCache* chunks;
    AlphaMaskCache* mask;
    AlphaBlendCache* blend;
    void* stage;
    Display* display;
    mutable PreHazeChunkCache* cache = nullptr;
};

JET_LAYOUT32(sizeof(HazeMaterial) == 0xac);
JET_LAYOUT32(sizeof(HazeOneTextureMaterial) == 0xb8);
JET_LAYOUT32(sizeof(HazeMaterialPlugin) == 0x24);
JET_LAYOUT32(sizeof(HazeOneTextureMaterialPlugin) == 0x38);

}  // namespace Jet
