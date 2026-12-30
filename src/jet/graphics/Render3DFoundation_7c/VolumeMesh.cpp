#include "VolumeMesh.h"
#include "ShadowPass.h"

#include <jet/Render3DCoreGeometry.h>
#include <jet/Render3DCorePlane.h>
#include <jet/Render3DCoreLines.h>
#include <jet/RenderSystem.h>

#include <cfloat>

namespace Jet {

bool VolumeMesh::showShadowVolumes;
bool VolumeMesh::cumulativeShadowVolumes;
bool VolumeMesh::wireframeVolumes;
bool VolumeMesh::enableScissorTest = true;
bool VolumeMesh::showScissorArea;
bool VolumeMesh::twoSidedStencil;
bool VolumeMesh::stencilWrap;
bool VolumeMesh::depthClamp;
bool VolumeMesh::useVertexProgram;
int VolumeMesh::numStencilBits;
int VolumeMesh::numberVolumeMeshes;
unsigned long VolumeMesh::stencilMask = ~0ul;
int VolumeMesh::apexPosReg = -1;
int VolumeMesh::lightPosReg = -1;
int VolumeMesh::lightDirReg = -1;
int VolumeMesh::slimReg = -1;
int VolumeMesh::extrudeReg = -1;
float VolumeMesh::slimShadowBy = 0.001f;
PackedVertexPC* VolumeMesh::vertexScratchArray;
int VolumeMesh::vertexScratchPoolSize;
StaticShadowArray<char> VolumeMesh::vertClip;
StaticShadowArray<Vector3> VolumeMesh::clippedVerts;
StaticShadowArray<SVFace> VolumeMesh::clippedFaces;
int VolumeMesh::numClippedVerts;
int VolumeMesh::numClippedFaces;

namespace {

void CopyVector(Vector3& destination, const Vector3& source)
{
    GeometryChunkDetail::CopyNormalX87(&destination, reinterpret_cast<const unsigned char*>(&source));
}

float CopyFloat(float value)
{
#if defined(_M_IX86)
    __asm {
        fld dword ptr [value]
        fstp dword ptr [value]
    }
#endif
    return value;
}

}

VolumeMesh::VolumeMesh(RenderKernel* kernel, ShadowType type, AnimatedShadow animation)
    : shadowType(type), zPass(true), zPassValid(false), zFailValid(false), buffer(nullptr), light{}, distance(0),
      height(-FLT_MAX), sphere({}, 0), apex{}, programs{}, vertexCount(0), faceCount(0), capVertexCount(0), capCount(0)
{
    ShadowProgramStore::Reference();
    if (numberVolumeMeshes++ == 0) {
        vertexScratchPoolSize = 0;
        vertexScratchArray = nullptr;
        Display* display = static_cast<const RenderKernel*>(kernel)->GetDisplay();
        numStencilBits = VCall<int>(display, 0x118);
        twoSidedStencil = VCall<bool>(display, 0x1c, 12);
        stencilWrap = VCall<bool>(display, 0x1c, 13);
        depthClamp = VCall<bool>(display, 0x1c, 16);
        useVertexProgram = ShadowTypes::GetShadowVertexProgramSupport(kernel);
    }
    if (!useVertexProgram || animation == 2) return;

    const auto* store = ShadowProgramStore::Get();
    for (int i = 0; i < 4; ++i) {
        const auto kind = static_cast<ShadowProgramStore::ShadowProgramTypes>(1 + i % 2);
        programs.shaders[i] = store->GetNonAnimatedProgram(kernel, kind, i >= 2);
    }
    if (apexPosReg < 0) apexPosReg = programs.shaders[0]->GetLocalConstantNumber(PString("apexPos"));
    if (lightPosReg < 0) lightPosReg = programs.shaders[1]->GetLocalConstantNumber(PString("lightPos"));
    if (type == 1 || type == 3) {
        programs.selection[0] = 1;
        programs.selection[1] = type == 1 ? 2 : 1;
        programs.selection[2] = 3;
        programs.selection[3] = type == 1 ? 4 : 3;
    }
}

// Retail copies the hardware index arrays but leaves both software storage descriptors untouched.
// Neither copy path takes a reference to the store or the shader pointers.
VolumeMesh::VolumeMesh(const VolumeMesh& other)
    : shadowType(other.shadowType), zPass(other.zPass), zPassValid(other.zPassValid), zFailValid(other.zFailValid),
      zPassIndices(other.zPassIndices), zFailIndices(other.zFailIndices), buffer(other.buffer), light(other.light),
      distance(CopyFloat(other.distance)), height(CopyFloat(other.height)), sphere(other.sphere), apex(other.apex),
      programs(other.programs), vertices(StaticShadowArray<Vector3>::Uninitialized{}), vertexCount(other.vertexCount),
      faces(StaticShadowArray<SVFace>::Uninitialized{}), faceCount(other.faceCount),
      capVertexCount(other.capVertexCount), capCount(other.capCount)
{
}

VolumeMesh& VolumeMesh::operator=(const VolumeMesh& other)
{
    shadowType = other.shadowType;
    zPass = other.zPass;
    zPassValid = other.zPassValid;
    zFailValid = other.zFailValid;
    zPassIndices = other.zPassIndices;
    zFailIndices = other.zFailIndices;
    buffer = other.buffer;
    CopyVector(light, other.light);
    distance = CopyFloat(other.distance);
    height = CopyFloat(other.height);
    sphere = other.sphere;
    CopyVector(apex, other.apex);
    programs = other.programs;
    vertexCount = other.vertexCount;
    faceCount = other.faceCount;
    capVertexCount = other.capVertexCount;
    capCount = other.capCount;
    return *this;
}

VolumeMesh::~VolumeMesh()
{
    ShadowProgramStore::UnReference();
    if (vertices.data) vertices.Resize(0);
    if (faces.data) faces.Resize(0);
    for (auto* shader : programs.shaders) if (shader) shader->ReleaseReference();
    if (--numberVolumeMeshes == 0) {
        if (vertexScratchArray) Alloc::Delete(vertexScratchArray);
        vertexScratchArray = nullptr;
        vertexScratchPoolSize = 0;
    }
}

ShadowType __cdecl VolumeMesh::GetShadowType() const { return shadowType; }
void __cdecl VolumeMesh::UseAlgorithm(bool pass) { zPass = pass; }

void __cdecl VolumeMesh::SetRenderData(bool pass, const Vector3& position, const Sphere& bounds,
                                      const Vector3& direction, StaticBufferData* data, float, float extrusion)
{
    (pass ? zPassValid : zFailValid) = true;
    zPass = pass;
    CopyVector(light, position);
    distance = extrusion;
    sphere = bounds;
    CopyVector(apex, direction);
    buffer = data;
}

void __cdecl VolumeMesh::ClearIndexDataValid() { zPassValid = zFailValid = false; }
bool __cdecl VolumeMesh::GetRenderDataValid(bool pass) const { return pass ? zPassValid : zFailValid; }
Array<unsigned short, 128>& __cdecl VolumeMesh::GetIndexArray(bool pass) { return pass ? zPassIndices : zFailIndices; }
const Array<unsigned short, 128>& __cdecl VolumeMesh::GetIndexArray(bool pass) const
{
    return pass ? zPassIndices : zFailIndices;
}

void __cdecl VolumeMesh::ShowShadowVolumes(bool on) { showShadowVolumes = on; }
bool __cdecl VolumeMesh::GetShowShadowVolumes() { return showShadowVolumes; }
void __cdecl VolumeMesh::SetCumulativeVolumes(bool on) { cumulativeShadowVolumes = on; }
bool __cdecl VolumeMesh::GetCumulativeVolumes() { return cumulativeShadowVolumes; }
void __cdecl VolumeMesh::SetWireframeVolumes(bool on) { wireframeVolumes = on; }
bool __cdecl VolumeMesh::GetWireframeVolumes() { return wireframeVolumes; }
void __cdecl VolumeMesh::SetScissorTestMode(bool on) { enableScissorTest = on; }
bool __cdecl VolumeMesh::GetScissorTestMode() { return enableScissorTest; }
void __cdecl VolumeMesh::SetShowScissorArea(bool on) { showScissorArea = on; }
bool __cdecl VolumeMesh::GetShowScissorArea() { return showScissorArea; }

bool __cdecl VolumeMesh::Clip(const Plane& plane)
{
    if (vertClip.count < vertexCount) vertClip.Resize(vertexCount, true);
    const int maxVertices = vertexCount + 2 * faceCount;
    if (clippedVerts.count < maxVertices) clippedVerts.Resize(maxVertices, true);
    if (clippedFaces.count < 3 * faceCount) clippedFaces.Resize(3 * faceCount, true);
    int sides = 0;
    for (int i = 0; i < vertexCount; ++i) {
        const ClipResult side = plane.WhichSide(vertices.data[i]);
        vertClip.data[i] = side == FRONT ? 2 : side == BACK ? 1 : 0;
        sides |= vertClip.data[i];
    }
    if (sides != 3) return false;

    numClippedVerts = vertexCount;
    numClippedFaces = 0;
    for (int i = 0; i < faceCount; ++i) {
        const auto* triangle = faces.data[i].vertices;
        const int a = vertClip.data[triangle[0]], b = vertClip.data[triangle[1]], c = vertClip.data[triangle[2]];
        const int mask = a | b | c;
        if (mask == 3) ClipFace(plane, i, a == 1, b == 1, c == 1);
        else if (i < capCount || mask == 1) clippedFaces.data[numClippedFaces++] = faces.data[i];
    }

    const Vector3 n = plane.normal;
    const auto dot = [n](const Vector3& v) { return (v.y * n.y + v.z * n.z) + v.x * n.x; };
    const float offset = dot(plane.GetPoint());
    for (int i = 0; i < vertexCount; ++i) {
        const auto& v = vertices.data[i];
        if (vertClip.data[i] == 1) {
            const float d = dot(v) - offset;
            clippedVerts.data[i] = {v.x - n.x * d, v.y - n.y * d, v.z - n.z * d};
        } else {
            CopyVector(clippedVerts.data[i], v);
        }
    }
    return true;
}

void __cdecl VolumeMesh::ClipFace(const Plane& plane, int face, bool a, bool b, bool c)
{
    const auto* v = faces.data[face].vertices;
    const auto first = static_cast<unsigned short>(numClippedVerts);
    const auto second = static_cast<unsigned short>(numClippedVerts + 1);
    if (a != b) {
        ClipEdge(plane, face, 0, 1);
        if (a != c) ClipEdge(plane, face, 2, 0);
        else ClipEdge(plane, face, 1, 2);
        clippedFaces.data[numClippedFaces++] = {{v[0], first, second}};
        clippedFaces.data[numClippedFaces++] = {{v[1], second, first}};
        clippedFaces.data[numClippedFaces++] = {{a != c ? v[1] : v[2], a != c ? v[2] : v[0], second}};
    } else {
        ClipEdge(plane, face, 1, 2);
        ClipEdge(plane, face, 2, 0);
        clippedFaces.data[numClippedFaces++] = {{v[0], v[1], first}};
        clippedFaces.data[numClippedFaces++] = {{v[0], first, second}};
        clippedFaces.data[numClippedFaces++] = {{v[2], second, first}};
    }
}

void __cdecl VolumeMesh::ClipEdge(const Plane& plane, int face, int start, int end)
{
    // Intersect shared edges in the same order irrespective of face winding.
    const auto* v = faces.data[face].vertices;
    const auto i = v[start], j = v[end];
    const Vector3& p = vertices.data[i < j ? i : j];
    const Vector3& q = vertices.data[i < j ? j : i];
    const Line line({q.x - p.x, q.y - p.y, q.z - p.z}, p);
    clippedVerts.data[numClippedVerts++] = plane.Intersect(line);
}

}
