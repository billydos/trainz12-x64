#pragma once

#include "ShadowTypes.h"
#include "ShadowVolumeGeom.h"

#include <jet/DynamicArray.h>
#include <jet/Render3DCoreSolids.h>

namespace Jet {

class Display;
class GeometryChunk;
class VertexProgram;
class VertexType;
class ViewPort;
struct PackedVertexPC;

class VolumeMesh {
public:
    JET_HEAP_OBJECT
    VolumeMesh(RenderKernel* kernel, ShadowType type, AnimatedShadow animation);
    VolumeMesh(const VolumeMesh& other);
    VolumeMesh& operator=(const VolumeMesh& other);
    ~VolumeMesh();

    ShadowType __cdecl GetShadowType() const;
    void __cdecl UseAlgorithm(bool pass);
    void __cdecl SetRenderData(bool pass, const Vector3& position, const Sphere& bounds, const Vector3& direction,
                               StaticBufferData* data, float minimumHeight, float extrusion);
    void __cdecl ClearIndexDataValid();
    bool __cdecl GetRenderDataValid(bool pass) const;
    Array<unsigned short, 128>& __cdecl GetIndexArray(bool pass);
    const Array<unsigned short, 128>& __cdecl GetIndexArray(bool pass) const;
    void __cdecl Render(Display* display, ViewPort& port, Matrix4& matrix, const ShadowVolumeGeom* geometry);

    static void __cdecl ShowShadowVolumes(bool on);
    static bool __cdecl GetShowShadowVolumes();
    static void __cdecl SetCumulativeVolumes(bool on);
    static bool __cdecl GetCumulativeVolumes();
    static void __cdecl SetWireframeVolumes(bool on);
    static bool __cdecl GetWireframeVolumes();
    static void __cdecl SetScissorTestMode(bool on);
    static bool __cdecl GetScissorTestMode();
    static void __cdecl SetShowScissorArea(bool on);
    static bool __cdecl GetShowScissorArea();

    ShadowType shadowType;
    bool zPass, zPassValid, zFailValid;
    Array<unsigned short, 128> zPassIndices, zFailIndices;
    StaticBufferData* buffer;
    Vector3 light;
    float distance, height;
    Sphere sphere;
    Vector3 apex;
    struct Programs {
        int selection[4];  // pass, fail, debug pass, debug fail; 1-based indices into shaders
        VertexProgram* shaders[4];
    } programs;
    StaticShadowArray<Vector3> vertices;
    int vertexCount;
    StaticShadowArray<SVFace> faces;
    int faceCount, capVertexCount, capCount;

protected:
    bool __cdecl Clip(const Plane& plane);
    void __cdecl ClipFace(const Plane& plane, int face, bool a, bool b, bool c);
    void __cdecl ClipEdge(const Plane& plane, int face, int start, int end);
    void __cdecl StencilRender(Display* display, ViewPort& port, Matrix4& matrix, bool clipped,
                               const ShadowVolumeGeom* geometry);
    const VertexProgram* __cdecl BindVertexProgram(bool pass) const;
    const VertexProgram* __cdecl BindAnimatedVertexProgram(GeometryChunk* chunk) const;
    void __cdecl DrawIndexedArray(Display* display, const VertexType* type, int triangles, void* data,
                                  int vertexSize, unsigned short* indices, int indexSize);
    Rect __cdecl CalculateSphereSize(ViewPort& port, bool extrude) const;
    void __cdecl DrawScreenQuad(ViewPort& port, Display* display) const;

private:
    static bool showShadowVolumes, cumulativeShadowVolumes, wireframeVolumes, enableScissorTest, showScissorArea;
    static bool twoSidedStencil, stencilWrap, depthClamp, useVertexProgram;
    static int numStencilBits, numberVolumeMeshes;
    static unsigned long stencilMask;
    static int apexPosReg, lightPosReg, lightDirReg, slimReg, extrudeReg;
    static float slimShadowBy;
    static PackedVertexPC* vertexScratchArray;
    static int vertexScratchPoolSize;
    static StaticShadowArray<char> vertClip;
    static StaticShadowArray<Vector3> clippedVerts;
    static StaticShadowArray<SVFace> clippedFaces;
    static int numClippedVerts, numClippedFaces;
};
JET_LAYOUT32(sizeof(VolumeMesh) == 0x98 && offsetof(VolumeMesh, buffer) == 0x20);
JET_LAYOUT32(offsetof(VolumeMesh, sphere) == 0x38 && offsetof(VolumeMesh, programs) == 0x58);
JET_LAYOUT32(offsetof(VolumeMesh, vertices) == 0x78 && offsetof(VolumeMesh, faces) == 0x84);

}
