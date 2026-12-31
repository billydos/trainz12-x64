#include "DebugControl.h"
#include <jet/Render3DCoreCamera.h>
#include "../../core/KernelStandard_7c/X87.h"

namespace Jet {
namespace {
void CopyTarget(Vector3& dst, const Vector3& src)
{
    X87Copy(dst.x, src.x);
    X87Copy(dst.y, src.y);
    X87Copy(dst.z, src.z);
}
}  // namespace

bool __cdecl DebugControl::CreateDebugViewport(ViewPort* source, const Rect& rect)
{
    if (!viewport) viewport = new DebugViewPort(source);
    viewport->SetSize(rect.w, rect.h);
    viewport->SetLocalPosition(rect.x, rect.y);
    return true;
}

DebugViewPort* __cdecl DebugControl::GetDebugViewport() const { return viewport; }

void __cdecl DebugControl::SetDebugViewportScreenPos(const Rect& rect)
{
    if (!viewport) return;
    viewport->SetSize(rect.w, rect.h);
    viewport->SetLocalPosition(rect.x, rect.y);
}

bool __cdecl DebugControl::GetDebugViewportState() const { return viewport && viewport->IsVisible(); }
void __cdecl DebugControl::SetDebugViewportState(bool show)
{
    if (viewport) viewport->SetVisible(show);
}

bool __cdecl DebugControl::ToggleDebugViewportState()
{
    if (!viewport) return false;
    const bool show = !viewport->IsVisible();
    viewport->SetVisible(show);
    return show;
}

Camera* __cdecl DebugControl::GetDebugViewportCamera() const { return viewport ? viewport->GetCamera() : nullptr; }

const Vector3& __cdecl DebugControl::GetDebugViewportCameraPos() const
{
    static const Vector3 origin(0, 0, 0);
    return viewport ? viewport->GetCamera()->GetPosition() : origin;
}

void __cdecl DebugControl::SetDebugViewportCameraPos(const Vector3& pos)
{
    if (viewport) viewport->GetCamera()->SetPosition(pos);
}

const Vector3& __cdecl DebugControl::GetDebugViewportCameraTarget() const { return *target; }
Vector3 __cdecl DebugControl::GetDebugViewportCameraTarget() { return *target; }
void __cdecl DebugControl::UseDebugViewportCameraTarget(Vector3* value) { target = value; }

void __cdecl DebugControl::SetDebugViewportCameraTarget(const Vector3& value)
{
    CopyTarget(*target, value);
    if (viewport) viewport->GetCamera()->AlignToTarget(value, Vector3(0, 0, 1));
}

void __cdecl DebugControl::SetDebugViewportAlignment(const Vector3& pos, const Vector3& value)
{
    CopyTarget(*target, value);
    if (!viewport) return;
    viewport->GetCamera()->SetPosition(pos);
    viewport->GetCamera()->AlignToTarget(value, Vector3(0, 0, 1));
}

void __cdecl DebugControl::ResetCamera()
{
    for (auto it = resetCameraArray.First(); it != resetCameraArray.End(); ++it) (*it)->ResetCamera();
}

void __cdecl DebugControl::ResetCamera(const Vector3& position, const Vector3& direction)
{
    for (auto it = resetCameraArray.First(); it != resetCameraArray.End(); ++it) (*it)->ResetCamera(position, direction);
}

}  // namespace Jet
