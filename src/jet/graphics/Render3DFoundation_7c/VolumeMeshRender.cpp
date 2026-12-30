#include "VolumeMesh.h"
#include "ShadowInfluenceMesh.h"
#include "ShadowPass.h"

#include <jet/Render3DCoreCamera.h>
#include <jet/Render3DCoreGeometry.h>

namespace Jet {

// The original exposes even the function-local switches and the pre-C++11 initialization guard.
extern "C" {
unsigned VolumeDebugGuard;
Vector4 VolumeDebugColor;
bool VolumeSetColor;
bool VolumeParallel = true;
bool VolumeLoadIdentity;
}
#if defined(_M_IX86)
#pragma comment(linker, "/alternatename:??_B?6??BindAnimatedVertexProgram@VolumeMesh@Jet@@IBAPBVVertexProgram@2@PAVGeometryChunk@2@@Z@56=_VolumeDebugGuard")
#pragma comment(linker, "/alternatename:?debugColor@?6??BindAnimatedVertexProgram@VolumeMesh@Jet@@IBAPBVVertexProgram@3@PAVGeometryChunk@3@@Z@4VVector4@3@A=_VolumeDebugColor")
#pragma comment(linker, "/alternatename:?set@?6??BindAnimatedVertexProgram@VolumeMesh@Jet@@IBAPBVVertexProgram@3@PAVGeometryChunk@3@@Z@4_NA=_VolumeSetColor")
#pragma comment(linker, "/alternatename:?parallel@?O@??BindAnimatedVertexProgram@VolumeMesh@Jet@@IBAPBVVertexProgram@3@PAVGeometryChunk@3@@Z@4_NA=_VolumeParallel")
#pragma comment(linker, "/alternatename:?loadIdentInf@?BD@??BindAnimatedVertexProgram@VolumeMesh@Jet@@IBAPBVVertexProgram@3@PAVGeometryChunk@3@@Z@4_NA=_VolumeLoadIdentity")
#endif

const VertexProgram* __cdecl VolumeMesh::BindVertexProgram(bool pass) const
{
    const int selection = programs.selection[(showShadowVolumes ? 2 : 0) + (pass ? 0 : 1)];
    if (selection < 1 || selection > 4) return nullptr;
    const auto* program = programs.shaders[selection - 1];
    VCall<bool>(program, 0x3c, true);
    program->SetLocalConstantDirect(selection & 1 ? apexPosReg : lightPosReg, light);
    return program;
}

const VertexProgram* __cdecl VolumeMesh::BindAnimatedVertexProgram(GeometryChunk* chunk) const
{
    const VertexProgram* program;
    if (showShadowVolumes) {
        program = static_cast<ShadowHWChunk*>(chunk)->GetDebugVertexProgram();
        if (!(VolumeDebugGuard & 1)) {
            VolumeDebugGuard |= 1;
            VolumeDebugColor = {1, 0, 0, 0.7f};
        }
        if (VolumeSetColor) program->SetLocalConstant(12, VolumeDebugColor);
    } else {
        program = chunk->GetVertexProgram(0);
    }
    VCall<bool>(program, 0x3c, true);
    if (extrudeReg < 0) extrudeReg = program->GetLocalConstantNumber(PString("extrudeBy"));
    if (lightDirReg < 0) lightDirReg = program->GetLocalConstantNumber(PString("lightDir"));
    program->SetLocalConstantDirect(extrudeReg, Vector4{distance, distance, distance, distance});
    program->SetLocalConstantDirect(VolumeParallel ? lightDirReg : lightPosReg, light);
    if (VolumeLoadIdentity) {
        const Matrix4 identity{{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}};
        VertexProgram::MatrixMap entries[4];
        Array<VertexProgram::MatrixMap*, 128> matrices;
        for (int i = 0; i < 4; ++i) {
            entries[i] = {&identity, i};
            matrices.Add(&entries[i]);
        }
        program->LoadInfluences(matrices);
    } else {
        program->LoadInfluences(chunk->GetInfluenceArray());
    }
    return program;
}

void __cdecl VolumeMesh::DrawIndexedArray(Display* display, const VertexType* type, int triangles, void* data,
                                          int vertexSize, unsigned short* indices, int indexSize)
{
    if (buffer && buffer->handle) {
        VCall<void>(display, 0xec, type, 3, triangles, data, vertexSize, indices, indexSize, buffer->handle,
                    buffer->uploaded, nullptr, false);
    } else {
        VCall<void>(display, 0xf0, type, 3, triangles, data, vertexSize, indices, indexSize);
    }
}

void __cdecl VolumeMesh::Render(Display* display, ViewPort& port, Matrix4& matrix, const ShadowVolumeGeom* geometry)
{
    bool clipped = false;
    if (!useVertexProgram) {
        const float* m = matrix.m;
        const auto axis = [](const float* row) { return (row[1] + row[0]) * 0.0f - row[2] * 1.0f; };
        const Vector3 normal{axis(m), axis(m + 4), axis(m + 8)};
        const auto origin = [m](const float* row) {
            return ((-m[14] * row[2] - m[13] * row[1]) - m[12] * row[0]);
        };
        const Vector3 point{origin(m) + normal.x * 1.1f, origin(m + 4) + normal.y * 1.1f,
                            origin(m + 8) + normal.z * 1.1f};
        clipped = Clip(Plane(normal, point));
    }
    StencilRender(display, port, matrix, clipped, geometry);
}

void __cdecl VolumeMesh::StencilRender(Display* display, ViewPort& port, Matrix4& matrix, bool clipped,
                                      const ShadowVolumeGeom* geometry)
{
    const Rect oldScissor = display->GetScissor();
    const bool oldScissorMode = display->GetScissorMode();
    if (enableScissorTest) {
        Rect scissor = CalculateSphereSize(port, true);
        port.WindowSpaceConvert(scissor);
        display->SetScissor(scissor);
        display->SetScissorMode(true);
        if (showScissorArea) DrawScreenQuad(port, display);
    }
    VCall<void>(display, 0x54, &matrix);
    const VertexProgram* program = nullptr;
    const VertexType* type;
    void* data;
    unsigned short* indices;
    int numVertices, numIndices;
    if (geometry->animation == 2) {
        GeometryChunk* chunk = geometry->influenceMesh->GetGeometryChunk();
        program = BindAnimatedVertexProgram(chunk);
        indices = chunk->GetIndexArray();
        numIndices = static_cast<int>(chunk->GetNumIndices());
        type = program->GetVertexType();
        numVertices = static_cast<int>(chunk->GetNumVertices());
        data = chunk->GetVertexArray(0, 0);
    } else if (useVertexProgram) {
        program = BindVertexProgram(zPass);
        auto& array = GetIndexArray(zPass);
        numIndices = static_cast<int>(array.count);
        indices = numIndices ? array.data : nullptr;
        type = program->GetVertexType();
        numVertices = buffer->vertexCount;
        data = buffer->data;
    } else {
        numVertices = clipped ? numClippedVerts : vertexCount;
        numIndices = 3 * (clipped ? numClippedFaces : faceCount);
        const auto& input = clipped ? clippedVerts : vertices;
        if (numVertices > vertexScratchPoolSize) {
            if (vertexScratchArray) Alloc::Delete(vertexScratchArray);
            vertexScratchArray = nullptr;
            const auto count = static_cast<unsigned>(numVertices);
            const unsigned bytes = count > UINT_MAX / sizeof(PackedVertexPC) ? UINT_MAX : count * sizeof(PackedVertexPC);
            vertexScratchArray = static_cast<PackedVertexPC*>(Alloc::New(bytes));
            vertexScratchPoolSize = numVertices;
        }
        unsigned long color = Display::ConvertColor({0, 0, 1, 0.1f});
        if (!(color >> 24)) color |= 0xff000000;
        type = VCall<const VertexType*>(display, 0x10c, 3);
        for (int i = 0; i < numVertices; ++i) {
            float* vertex = vertexScratchArray[i].v;
            GeometryChunkDetail::CopyNormalX87(reinterpret_cast<Vector3*>(vertex),
                                                reinterpret_cast<const unsigned char*>(&input.data[i]));
            std::memcpy(vertex + 3, &color, sizeof(color));
        }
        data = vertexScratchArray;
        indices = reinterpret_cast<unsigned short*>((clipped ? clippedFaces : faces).data);
    }
    const auto draw = [&] { DrawIndexedArray(display, type, numIndices / 3, data, numVertices, indices, numIndices); };
    const DCull cull = display->GetCullMode();
    const bool write = display->GetDepthWriteMode();
    const bool alphaTest = display->GetAlphaTestMode();
    const unsigned long mask = display->GetColorWriteMask();
    const DFunction depth = display->GetDepthFunction();
    const bool animated = geometry->animation == 2;
    display->SetDepthWriteMode(false);
    display->SetDepthFunction(zPass && !animated ? DFUNCTION_LESS_EQUAL : DFUNCTION_LESS);
    VCall<void>(display, 0xac, false);
    display->SetLightingMode(false);
    display->SetAlphaTestMode(false);
    if (showShadowVolumes) {
        const bool wireframe = display->GetWireFrameMode();
        display->SetWireFrameMode(wireframeVolumes);
        display->SetAlphaBlendFunction(cumulativeShadowVolumes ? Src::SRC_SRC_ALPHA : Src::SRC_ONE, Dst::DST_ONE);
        display->SetAlphaBlendMode(true);
        display->SetCullMode(DCULL_NONE);
        draw();
        display->SetAlphaBlendMode(false);
        display->SetWireFrameMode(wireframe);
    }
    display->SetColorWriteMask(0);
    display->SetStencilWriteMask(stencilMask, DFace(0));
    if (depthClamp) display->SetDepthClamp(true);
    const auto setup = [&](int face, int reference, int operation) {
        display->SetStencilSetup(DFUNCTION_ALWAYS, reference, stencilMask, DOperation(0),
                                 DOperation(zPass ? 0 : operation), DOperation(zPass ? operation : 0), DFace(face));
    };
    if (twoSidedStencil) {
        display->SetStencilWriteMask(stencilMask, DFace(1));
        display->SetStencilTestMode(true, true);
        display->SetCullMode(DCULL_NONE);
        setup(zPass ? 0 : 1, 1, 5);
        setup(zPass ? 1 : 0, 1, 6);
        draw();
    } else {
        display->SetStencilTestMode(true, false);
        const bool pass = zPass;
        setup(0, pass, 5);
        display->SetCullMode(DCull(pass ? 1 : 2));
        draw();
        setup(0, pass, 6);
        display->SetCullMode(DCull(pass ? 2 : 1));
        draw();
    }
    if (depthClamp) display->SetDepthClamp(false);
    if (program) program->End();
    display->SetScissor(oldScissor);
    display->SetScissorMode(oldScissorMode);
    display->SetDepthFunction(depth);
    display->SetStencilTestMode(false, false);
    display->SetCullMode(cull);
    display->SetDepthWriteMode(write);
    display->SetAlphaTestMode(alphaTest);
    display->SetColorWriteMask(mask);
    VCall<void>(display, 0xac, true);

    // Private debugger switch at 0x5a5be; the retail module never changes it itself.
    static volatile bool drawTestQuad;
    if (drawTestQuad) {
        VCall<void>(display, 0xac, false);
        VCall<void>(display, 0x50);
        struct Vertex { Vector3 position; unsigned long color; };
        constexpr float a = -0.2f, b = 0.2f, z = -2.0f;
        Vertex quad[] = {{{a,a,z}, ~0ul}, {{b,a,z}, ~0ul}, {{b,b,z}, ~0ul},
                         {{b,b,z}, ~0ul}, {{a,b,z}, ~0ul}, {{a,a,z}, ~0ul}};
        display->DrawUser(3, 3, 2, quad, 6);
        VCall<void>(display, 0xac, true);
    }
}

}
