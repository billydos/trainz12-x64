#include "DebugControl.h"
#include <jet/Render3DCorePrimitives.h>
#include <jet/Render3DCoreScene.h>
#include <jet/RenderSystem.h>

namespace Jet {

void __cdecl DebugControl::SetWireframe(bool on)
{
    if (singleton) display->SetWireFrameMode(on);
}

bool __cdecl DebugControl::GetWireframe() const { return singleton && display->GetWireFrameMode(); }

bool __cdecl DebugControl::ToggleWireframe()
{
    if (!singleton) return false;
    const bool on = !display->GetWireFrameMode();
    display->SetWireFrameMode(on);
    return on;
}

void __cdecl DebugControl::SetVertexNormals(bool on)
{
    if (singleton && display) display->SetVertexNormalsMode(on);
}

bool __cdecl DebugControl::GetVertexNormals() const { return singleton && display && display->GetVertexNormalsMode(); }

bool __cdecl DebugControl::ToggleVertexNormals()
{
    if (!singleton || !display) return false;
    const bool on = !display->GetVertexNormalsMode();
    display->SetVertexNormalsMode(on);
    return on;
}

void __cdecl DebugControl::SetFaceNormals(bool on)
{
    if (singleton && display) display->SetTriangleNormalsMode(on);
}

bool __cdecl DebugControl::GetFaceNormals() const { return singleton && display && display->GetTriangleNormalsMode(); }

bool __cdecl DebugControl::ToggleFaceNormals()
{
    if (!singleton || !display) return false;
    const bool on = !display->GetTriangleNormalsMode();
    display->SetTriangleNormalsMode(on);
    return on;
}

void __cdecl DebugControl::SetObjectAxis(bool on)
{
    if (singleton && display) display->SetLocalAxesMode(on);
}

bool __cdecl DebugControl::GetObjectAxis() const { return singleton && display && display->GetLocalAxesMode(); }

bool __cdecl DebugControl::ToggleObjectAxis()
{
    if (!singleton || !display) return false;
    const bool on = !display->GetLocalAxesMode();
    display->SetLocalAxesMode(on);
    return on;
}

void __cdecl DebugControl::SetTextureMode(bool on)
{
    if (singleton && display) VCall<void>(display, 0xc0, on);
}

bool __cdecl DebugControl::GetTextureMode() const { return singleton && display && VCall<bool>(display, 0xbc); }

bool __cdecl DebugControl::ToggleTextureMode()
{
    const bool on = !GetTextureMode();
    SetTextureMode(on);
    return on;  // 2339 also returns true without a display.
}

void __cdecl DebugControl::SetVSync(bool on)
{
    if (!singleton) return;
    vsync = on;
    VCall<void>(display, 0x10, vsync);
}

int __cdecl DebugControl::GetVSync() const { return singleton ? vsync : 0; }

bool __cdecl DebugControl::ToggleVSync()
{
    if (!singleton) return false;
    SetVSync(!vsync);
    return vsync == 1;
}

void __cdecl DebugControl::SetShowDynamicGeometry(bool on)
{
    if (singleton) display->SetDynamicGeometryDisplayMode(on);
}

bool __cdecl DebugControl::GetShowDynamicGeometry() const { return singleton && display->GetDynamicGeometryDisplayMode(); }

bool __cdecl DebugControl::ToggleShowDynamicGeometry()
{
    if (!singleton) return false;
    const bool on = !display->GetDynamicGeometryDisplayMode();
    display->SetDynamicGeometryDisplayMode(on);
    return on;
}

void __cdecl DebugControl::SetShowStaticGeometry(bool on)
{
    if (singleton) display->SetStaticGeometryDisplayMode(on);
}

bool __cdecl DebugControl::GetShowStaticGeometry() const { return singleton && display->GetStaticGeometryDisplayMode(); }

bool __cdecl DebugControl::ToggleShowStaticGeometry()
{
    if (!singleton) return false;
    const bool on = !display->GetStaticGeometryDisplayMode();
    display->SetStaticGeometryDisplayMode(on);
    return on;
}

void __cdecl DebugControl::SetPortalStencilMode(bool on)
{
    Portal::SetEnableGlobalStencil(on);
    if (!on && singleton) singleton->display->SetReflectionCull(false);
}

bool __cdecl DebugControl::GetPortalStencilMode() { return Portal::GetEnableGlobalStencil(); }

bool __cdecl DebugControl::TogglePortalStencilMode()
{
    const bool on = !GetPortalStencilMode();
    SetPortalStencilMode(on);
    return on;
}

void __cdecl DebugControl::SetDebugRenderLinesMode(bool on) { RenderLines::SetState(on); }
bool __cdecl DebugControl::GetDebugRenderLinesMode() { return RenderLines::GetState(); }
bool __cdecl DebugControl::ToggleDebugRenderLinesMode() { return RenderLines::Switch(); }

}  // namespace Jet
