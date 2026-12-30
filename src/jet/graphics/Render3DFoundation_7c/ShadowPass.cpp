#include "ShadowPass.h"

#include <jet/RenderSystem.h>
#include <jet/VCall.h>

namespace Jet {
namespace {
#include "ShadowPrograms.inc"

VertexProgramManager* Programs(Display* display)
{
    return VCall<VertexProgramManager*>(display, 0x140);
}
}

// The pass borrows the volume's storage; there is no separate vertex buffer to duplicate or upload.
ShadowBaseChunk::ShadowBaseChunk() = default;
ShadowBaseChunk::ShadowBaseChunk(int count) : GeometryChunkSingleStream(count, 0, 0, 0, 4) {}
ShadowBaseChunk::~ShadowBaseChunk() = default;
GeometryChunk* __cdecl ShadowBaseChunk::CreateInstance() const { return nullptr; }
GeometryChunk* __cdecl ShadowBaseChunk::CreateInstance(unsigned, unsigned, unsigned, unsigned) const { return nullptr; }
bool __cdecl ShadowBaseChunk::InitializeBuffers(Display*, bool) { return false; }
bool __cdecl ShadowBaseChunk::LoadBuffers(Display*) { return false; }
void __cdecl ShadowBaseChunk::DuplicateVertexArray(Display*, int, int) {}
VertexTypeID __cdecl ShadowBaseChunk::GetVertexTypeID(int) const { return VertexTypeID{}; }
int __cdecl ShadowBaseChunk::GetVertexSize(int) const { return sizeof(Vector3); }
int __cdecl ShadowBaseChunk::GetItemOffset(VertexItemType, int) const { return 0; }
GeometryChunk::Vector2Ptr __cdecl ShadowBaseChunk::GetVector2Array(VertexItemType, int) { return {}; }
GeometryChunk::ConstVector2Ptr __cdecl ShadowBaseChunk::GetVector2Array(VertexItemType, int) const { return {}; }
GeometryChunk::Vector3Ptr __cdecl ShadowBaseChunk::GetVector3Array(VertexItemType, int) { return {}; }
GeometryChunk::ConstVector3Ptr __cdecl ShadowBaseChunk::GetVector3Array(VertexItemType, int) const { return {}; }
GeometryChunk::Vector4Ptr __cdecl ShadowBaseChunk::GetVector4Array(VertexItemType, int) { return {}; }
GeometryChunk::ConstVector4Ptr __cdecl ShadowBaseChunk::GetVector4Array(VertexItemType, int) const { return {}; }
GeometryChunk::FloatPtr __cdecl ShadowBaseChunk::GetFloatArray(VertexItemType, int) { return {}; }
GeometryChunk::ConstFloatPtr __cdecl ShadowBaseChunk::GetFloatArray(VertexItemType, int) const { return {}; }
GeometryChunk::UDwordPtr __cdecl ShadowBaseChunk::GetUDwordArray(VertexItemType, int) { return {}; }
GeometryChunk::ConstUDwordPtr __cdecl ShadowBaseChunk::GetUDwordArray(VertexItemType, int) const { return {}; }

ShadowSWChunk::ShadowSWChunk() = default;
ShadowSWChunk::ShadowSWChunk(Vector3* data, int count) : ShadowBaseChunk(count), vertices(data) {}
ShadowSWChunk::~ShadowSWChunk() = default;

GeometryChunk* __cdecl ShadowSWChunk::CreateInstance() const
{
    auto* copy = new ShadowSWChunk;
    InitInstance(*copy);
    return copy;
}

void __cdecl ShadowSWChunk::InitInstance(ShadowSWChunk& to) const
{
    to.vertices = vertices;
    GeometryChunkSingleStream::InitInstance(to);
}

const VertexType* __cdecl ShadowSWChunk::AssignVertexType(Display* display) const
{
    return VCall<VertexType*>(display, 0x10c, 0);
}

void* __cdecl ShadowSWChunk::GetVertexArray(int, int) { return vertices; }
const void* __cdecl ShadowSWChunk::GetVertexArray(int, int) const { return vertices; }

GeometryChunk::Vector3Ptr __cdecl ShadowSWChunk::GetVector3Array(VertexItemType type, int)
{
    return type == VIT_POSITION ? Vector3Ptr{sizeof(Vector3), vertices} : Vector3Ptr{};
}

GeometryChunk::ConstVector3Ptr __cdecl ShadowSWChunk::GetVector3Array(VertexItemType type, int) const
{
    return type == VIT_POSITION ? ConstVector3Ptr{sizeof(Vector3), vertices} : ConstVector3Ptr{};
}

ShadowHWChunk::ShadowHWChunk() { ShadowProgramStore::Reference(); }
ShadowHWChunk::ShadowHWChunk(PackedVertexPWb4IN* data, int count) : ShadowBaseChunk(count), vertices(data)
{
    ShadowProgramStore::Reference();
}

ShadowHWChunk::~ShadowHWChunk()
{
    ShadowProgramStore::UnReference();
    if (debugProgram) debugProgram->ReleaseReference();
}

GeometryChunk* __cdecl ShadowHWChunk::CreateInstance() const
{
    auto* copy = new ShadowHWChunk;
    InitInstance(*copy);
    return copy;
}

void __cdecl ShadowHWChunk::InitInstance(ShadowHWChunk& to) const
{
    to.vertices = vertices;
    GeometryChunkSingleStream::InitInstance(to);
}

const VertexType* __cdecl ShadowHWChunk::AssignVertexType(Display* display) const
{
    return VCall<VertexType*>(display, 0x10c, 8);
}

void* __cdecl ShadowHWChunk::GetVertexArray(int, int) { return vertices; }
const void* __cdecl ShadowHWChunk::GetVertexArray(int, int) const { return vertices; }

GeometryChunk::UDwordPtr __cdecl ShadowHWChunk::GetUDwordArray(VertexItemType type, int)
{
    if (type != 10) return {};
    return {sizeof(*vertices), reinterpret_cast<unsigned long*>(reinterpret_cast<uintptr_t>(vertices) + 0x10)};
}

GeometryChunk::ConstUDwordPtr __cdecl ShadowHWChunk::GetUDwordArray(VertexItemType type, int) const
{
    if (type != 10) return {};
    return {sizeof(*vertices), reinterpret_cast<const unsigned long*>(reinterpret_cast<uintptr_t>(vertices) + 0x10)};
}

int __cdecl ShadowHWChunk::GetNumInfluence() const { return static_cast<int>(influences.Count()); }
void __cdecl ShadowHWChunk::ResetInfluenceArray() { ResetMatrixArray(); }
void __cdecl ShadowHWChunk::SetInfluenceParameters(int value) { maxInfluence = value; }
int __cdecl ShadowHWChunk::GetMaxInfluencePerVertex() const { return maxInfluence; }
const VertexProgram* __cdecl ShadowHWChunk::GetDebugVertexProgram() const { return debugProgram; }

void __cdecl ShadowHWChunk::SetDebugVertexProgram(VertexProgram* value) const
{
    if (value) value->AddReference();
    if (debugProgram) debugProgram->ReleaseReference();
    debugProgram = value;
}

bool __cdecl ShadowHWChunk::InitializeVertexPrograms(RenderKernel* kernel)
{
    auto* normal = ShadowProgramStore::Get()->GetAnimatedProgram(kernel, false, maxInfluence, GetNumInfluence());
    if (!normal) return false;
    SetVertexProgram(normal, 0);
    normal->ReleaseReference();
    auto* debug = ShadowProgramStore::Get()->GetAnimatedProgram(kernel, true, maxInfluence, GetNumInfluence());
    if (!debug) return false;
    SetDebugVertexProgram(debug);
    debug->ReleaseReference();
    return true;
}

const PString ShadowProgramStore::programNameMap[2][2] = {
    {PString("triangleExtrude"), PString("triangleExtrudeCol")},
    {PString("quadExtrudePoint"), PString("quadExtrudePointCol")}
};
ShadowProgramStore* ShadowProgramStore::singleton;

ShadowProgramStore::ShadowProgramStore()
{
    VertexProgramManager::RegisterBuiltInPrograms(PString("VolumeShadows"), kVolumeShadows);
    VertexProgramManager::RegisterBuiltInPrograms(PString("VolumeAnimatedShadows"), kVolumeAnimatedShadows);
}

ShadowProgramStore::~ShadowProgramStore()
{
    if (singleton == this) singleton = nullptr;
    FlushProgramStore();
}

ShadowProgramStore* __cdecl ShadowProgramStore::Get()
{
    if (!singleton) singleton = new ShadowProgramStore;
    return singleton;
}

void __cdecl ShadowProgramStore::Reference()
{
    if (singleton) singleton->AddReference();
    else Get();
}

void __cdecl ShadowProgramStore::UnReference()
{
    if (singleton) singleton->ReleaseReference();
}

void __cdecl ShadowProgramStore::FlushProgramStore()
{
    for (int color = 0; color < 2; ++color) {
        // Retail releases the fixed entries without clearing them, then destroys each animated ring.
        for (auto& pair : programs) {
            if (pair[color]) pair[color]->ReleaseReference();
        }
        for (auto& pair : animated) {
            auto& list = pair[color];
            for (auto it = list.First(); it != list.End(); ++it) {
                if (*it) {
                    (*it)->program->ReleaseReference();
                    delete *it;
                    *it = nullptr;
                }
            }
            list.RemoveAll();
        }
    }
}

VertexProgram* __cdecl ShadowProgramStore::GetNonAnimatedProgram(RenderKernel* kernel, ShadowProgramTypes type,
                                                                 bool color) const
{
    if (type != Triangle && type != QuadPoint) return nullptr;
    auto*& result = programs[type - 1][color];
    if (!result) {
        auto* manager = Programs(kernel->GetDisplay());
        const auto& name = programNameMap[type - 1][color];
        if (manager->Create(kernel, result, nullptr, false, name, PString(""), nullptr, nullptr).code) {
            // Avoid retail's null AddReference after a failed program load (0x24873).
            result = nullptr;
            return nullptr;
        }
    }
    result->AddReference();
    return result;
}

VertexProgram* __cdecl ShadowProgramStore::GetAnimatedProgram(RenderKernel* kernel, bool color, int weights,
                                                              int matrices) const
{
    // Retail indexes four rows by 1..4 (0x248ec); use the unused zero row instead of overrunning the store.
    if (weights < 1 || weights > 4) return nullptr;
    auto& list = animated[weights == 4 ? 0 : weights][color];
    for (auto it = list.First(); it != list.End(); ++it) {
        if ((*it)->matrices == matrices) {
            (*it)->program->AddReference();
            return (*it)->program;
        }
    }
    Display* display = kernel->GetDisplay();
    const int registers = static_cast<int>(3u * matrices + 14u);
    if (registers >= VertexProgram::GetMaxLocalRegisters(display)) return nullptr;
    PreProcessorArray defines;
    AnsiString limit;
    limit.Setf("%d", registers);
    defines.Add(PreProcessorDefine("%MAXCONST", limit));
    auto* manager = Programs(display);
    PString name;
    name.Setf("animParallel%dExtrude%s", weights, color ? "Col" : "");
    VertexProgram* result = nullptr;
    if (manager->Create(kernel, result, nullptr, false, name, PString(""), nullptr, &defines).code) return nullptr;
    auto* entry = new AnimatedProgram{result, matrices};
    result->AddReference();
    list.Add(entry);
    result->AddReference();
    return result;
}

}
