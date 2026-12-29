// Portal traversal, stencil passes and warp cameras (build 61388).
#include "SimpleRemain.h"
#include <jet/Render3DCoreScene.h>

#include <jet/Render3DCoreCamera.h>
#include <jet/Render3DCoreParticle.h>
#include <jet/RenderSystem.h>

#include <jet/SmallTypes.h>

#include <new>

namespace Jet {

namespace {

struct PortalVertex {
    Vector3 position;
    unsigned long color;
};

// 0x542d0 / 0x54690. The depth fill on entry covers the far plane, but on exit it covers
// the portal itself. The order of state changes is observable by the display backend.
void StencilPass(Display& d, Camera* camera, const Vector2& size, Matrix4& matrix,
                 unsigned depth, unsigned flags)
{
    const bool enter = camera != nullptr;
    const Color color = enter ? Color{depth & 1 ? 0.6f : 0.f, depth & 2 ? 0.6f : 0.f,
                                      depth & 4 ? 0.6f : 0.f, 0.5f}
                              : Color{1.f, 1.f, 1.f, 0.4f};
    unsigned long packed = Display::ConvertColor(color);
    if (!(packed >> 24)) packed |= 0xff000000;
    const float x = size.x, z = size.y;
    PortalVertex quad[] = {{{-x, 0, -z}, packed}, {{-x, 0, z}, packed},
                           {{x, 0, z}, packed}, {{x, 0, -z}, packed}};
    VCall<void>(&d, 0x54, &matrix);
    const DCull cull = d.GetCullMode();
    const bool write = d.GetDepthWriteMode();
    const bool lighting = d.GetLightingMode();
    d.SetDepthWriteMode(false);
    d.SetDepthFunction(DFUNCTION_LESS_EQUAL);
    VCall<void>(&d, 0xac, false);
    d.SetLightingMode(false);
    const unsigned long mask = d.GetColorWriteMask();
    d.SetColorWriteMask(0);

    constexpr DOperation keep = DOperation(0), increment = DOperation(3), decrement = DOperation(4);
    constexpr DFace front = DFace(0);
    if (enter) {
        if (depth == 1) d.SetStencilTestMode(true, false);
        d.SetStencilSetup(DFUNCTION_EQUAL, depth - 1, ~0ul, keep, keep, increment, front);
    }
    const bool wire = d.GetWireFrameMode();
    d.SetWireFrameMode(false);
    if (!enter) d.SetStencilSetup(DFUNCTION_EQUAL, depth, ~0ul, keep, keep, decrement, front);
    d.SetCullMode(DCULL_NONE);
    d.DrawUser(3, 5, 2, quad, 4);
    d.SetStencilSetup(DFUNCTION_EQUAL, enter ? depth : depth - 1, ~0ul, keep, keep, keep, front);
    if (enter) {
        VCall<void>(&d, 0x50);
        const float farZ = -camera->GetFarClipDistance() - 0.0001f;
        const Vector2 extent = camera->PortalFarExtents();
        quad[0].position = {-extent.x, -extent.y, farZ};
        quad[1].position = {-extent.x,  extent.y, farZ};
        quad[2].position = { extent.x,  extent.y, farZ};
        quad[3].position = { extent.x, -extent.y, farZ};
    }
    d.SetDepthFunction(enter ? DFUNCTION_ALWAYS : DFUNCTION_LESS_EQUAL);
    d.SetDepthWriteMode(true);
    d.DrawUser(3, 5, 2, quad, 4);
    if (enter) d.SetWireFrameMode(wire);
    d.SetColorWriteMask(mask);
    if (!enter) d.SetWireFrameMode(wire);
    d.SetDepthFunction(DFUNCTION_LESS_EQUAL);
    d.SetCullMode(cull);
    d.SetDepthWriteMode(write);
    VCall<void>(&d, 0xac, true);
    d.SetLightingMode(lighting);
    if (!enter && depth == 1) d.SetStencilTestMode(false, false);
    if (flags & 1) d.SetReflectionCull(!d.GetReflectionCull());
}

void Identity(Matrix4& m)
{
    for (int i = 0; i < 16; ++i) m.m[i] = (i % 5 == 0) ? 1.0f : 0.0f;
}

}  // namespace

// 0x53f30: the source quad is in the portal's XZ plane, not in the caller's model-view space.
void __cdecl PhysicalPortal::Traverse(ViewPoint& view, const Matrix4&, Camera* camera)
{
    ++traversed;
    Matrix4 model, identity;
    Identity(identity);
    GetModelView(model, identity);
    Vector3 points[] = {{-size.x, 0, -size.y}, {-size.x, 0, size.y},
                        { size.x, 0,  size.y}, { size.x, 0, -size.y}};
    for (Vector3& p : points) p = CameraDetail::TransformPoint(model, p);
    if (camera->Clip3D(points, 4) == BACK) return;

    alignas(Camera) unsigned char storage[sizeof(Camera)];
    Matrix4 warp;
    Camera* child = CreateCamera(camera, points, storage, warp);
    child->SetScene(destination);
    view.Update(child);
    child->~Camera();
}

void __cdecl PhysicalPortal::Enter(Display* display, ViewPort& port, Matrix4& m, unsigned depth, unsigned flags)
{
    Portal::Enter(display, port, m, depth, flags);
    if (GetStencil()) StencilPass(*display, port.GetCamera(), size, m, depth, flags);
}

void __cdecl PhysicalPortal::Leave(Display* display, ViewPort& port, Matrix4& m, unsigned depth, unsigned flags)
{
    Portal::Leave(display, port, m, depth, flags);
    if (GetStencil()) StencilPass(*display, nullptr, size, m, depth, flags);
}

Camera* __cdecl VirtualPortal::CreateCamera(Camera* camera, const Vector3* position, void* data,
                                            Matrix4& result) const
{
    Matrix4 identity, source, target;
    Identity(identity);
    GetModelView(source, identity);
    reference->GetModelView(target, identity);
    result = CameraDetail::MultiplyMatrix(source.Invert(), target);
    if (!data) return nullptr;
    return ::new (data) Camera(*camera, position, result, GetPosition(), camera->IsReflectionCull());
}

// 0x2bcc0: the reflection matrix of the camera's model view, then the warped camera.
Camera* __cdecl Mirror::CreateCamera(Camera* camera, const Vector3* position, void* data, Matrix4& result) const
{
    Matrix4 view;
    Identity(view);
    Matrix4 model;
    const_cast<Mirror*>(this)->GetModelView(model, view);
    const float m0 = model.m[0], m1 = model.m[1], m2 = model.m[2];
    const float m4 = model.m[4], m5 = model.m[5], m6 = model.m[6];
    const float m8 = model.m[8], m9 = model.m[9], m10 = model.m[10];
    const float m12 = model.m[12], m13 = model.m[13], m14 = model.m[14];
    const float nx = (m8 + m0) * 0.0f - m4 * 1.0f;
    const float ny = (m9 + m1) * 0.0f - m5 * 1.0f;
    const float nz = (m10 + m2) * 0.0f - m6 * 1.0f;
    const float d = m14 * nz + m13 * ny + m12 * nx;
    result.m[0] = 1.0f - nx * nx * 2.0f;
    result.m[1] = ny * nx * -2.0f;
    result.m[2] = nz * nx * -2.0f;
    result.m[3] = 0.0f;
    result.m[4] = ny * nx * -2.0f;
    result.m[5] = 1.0f - ny * ny * 2.0f;
    result.m[6] = nz * ny * -2.0f;
    result.m[7] = 0.0f;
    result.m[8] = nz * nx * -2.0f;
    result.m[9] = nz * ny * -2.0f;
    result.m[10] = 1.0f - nz * nz * 2.0f;
    result.m[11] = 0.0f;
    result.m[12] = nx * d * 2.0f;
    result.m[13] = ny * d * 2.0f;
    result.m[14] = nz * d * 2.0f;
    result.m[15] = 1.0f;
    if (!data) return nullptr;
    return ::new (data) Camera(*camera, position, result, GetPosition(), !camera->IsReflectionCull());
}

}  // namespace Jet
