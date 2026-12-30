#pragma once

#include "InfluenceMesh.h"

#include <jet/InputSystem.h>

namespace Jet {

class RenderKernel;

class ShadowInfluenceMesh : public ReferenceCount {
public:
    JET_HEAP_OBJECT
    ShadowInfluenceMesh();
    void __cdecl SetInfluenceMesh(InfluenceMesh* mesh, bool own);
    InfluenceMesh* __cdecl GetInfluenceMesh() const;
    void __cdecl SetGeometryChunk(GeometryChunk* value);
    GeometryChunk* __cdecl GetGeometryChunk();
    const GeometryChunk* __cdecl GetGeometryChunk() const;
    AutoReference<GeometryChunk>* __cdecl GetChunkArray();
    const AutoReference<GeometryChunk>* __cdecl GetChunkArray() const;
    void __cdecl AssignChunkHardwareInfluences(RenderKernel* kernel, unsigned int count,
                                               AutoReference<GeometryChunk>* chunks, const InfluenceMesh* source);
    void __cdecl UpdateInfluences(Display* display);

protected:
    ~ShadowInfluenceMesh() override;

private:
    InfluenceMesh* influences = nullptr;
    bool ownsMesh = false;
    AutoReference<GeometryChunk> chunk;
};
JET_LAYOUT32(sizeof(ShadowInfluenceMesh) == 0x14);

}
