#include "ShadowInfluenceMesh.h"
#include "ShadowPass.h"

#include <jet/RenderSystem.h>

#include <cstring>

namespace Jet {

ShadowInfluenceMesh::ShadowInfluenceMesh() = default;

ShadowInfluenceMesh::~ShadowInfluenceMesh()
{
    if (ownsMesh) {
        delete influences;
        influences = nullptr;
    }
}

void __cdecl ShadowInfluenceMesh::SetInfluenceMesh(InfluenceMesh* mesh, bool own)
{
    influences = mesh;
    ownsMesh = own;
}

InfluenceMesh* __cdecl ShadowInfluenceMesh::GetInfluenceMesh() const { return influences; }
void __cdecl ShadowInfluenceMesh::SetGeometryChunk(GeometryChunk* value) { chunk = value; }
GeometryChunk* __cdecl ShadowInfluenceMesh::GetGeometryChunk() { return chunk.Get(); }
const GeometryChunk* __cdecl ShadowInfluenceMesh::GetGeometryChunk() const { return chunk.Get(); }
AutoReference<GeometryChunk>* __cdecl ShadowInfluenceMesh::GetChunkArray() { return &chunk; }
const AutoReference<GeometryChunk>* __cdecl ShadowInfluenceMesh::GetChunkArray() const { return &chunk; }

void __cdecl ShadowInfluenceMesh::UpdateInfluences(Display* display)
{
    // InfluenceMesh::UpdateInfluences is protected, slot 3.
    VCall<void>(influences, 0x0c, 1u, &chunk, display->GetCurrentFrame(), 0u);
}

void __cdecl ShadowInfluenceMesh::AssignChunkHardwareInfluences(RenderKernel* kernel, unsigned int count,
    AutoReference<GeometryChunk>* chunks, const InfluenceMesh* source)
{
    const unsigned int boneCount = influences->boneCount;
    const auto* bones = influences->bones;
    for (unsigned int i = 0; i < count; ++i) {
        auto* target = static_cast<ShadowHWChunk*>(chunks[i].Get());
        auto* used = static_cast<unsigned char*>(Alloc::New(boneCount));
        std::memset(used, 0, boneCount);
        const auto stream = chunks[i].Get()->GetUDwordArray(static_cast<VertexItemType>(10), 0);
        const auto* cursor = reinterpret_cast<const unsigned char*>(stream.data);
        int maximum = 0;
        for (int n = static_cast<int>(target->GetNumVertices()); n > 0; --n, cursor += stream.stride) {
            unsigned int packed;
            std::memcpy(&packed, cursor, sizeof(packed));
            int valid = 0;
            for (int j = 0; j < 4 && (packed & 0xff) != 0xfe; ++j, packed >>= 8) {
                const unsigned int bone = (packed & 0xff) / 3;
                if (bone >= boneCount) continue;
                used[bone] = 1;
                ++valid;
            }
            if (valid > maximum) maximum = valid;
        }
        for (unsigned int bone = 0; bone < boneCount; ++bone) {
            if (!used[bone]) continue;
            for (unsigned int j = 0; j < source->boneCount; ++j) {
                if (bones[bone].GetName() != source->bones[j].GetName()) continue;
                target->AddInfluenceMatrix(bone);
                target->AssignInfluenceMatrix(bone, source->bones[j].GetTransform());
                break;
            }
        }
        target->SetInfluenceParameters(maximum);
        target->InitializeVertexPrograms(kernel);
        if (used) Alloc::Delete(used);
    }
}

}
