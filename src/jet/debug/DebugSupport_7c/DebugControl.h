#pragma once

#include <jet/DebugInterface.h>
#include <jet/InputSystem.h>
#include <jet/Math.h>
#include <jet/Modifier.h>

namespace Jet {
class Camera;
class DebugTextureView;
class DebugViewPort;
class Display;
class Layer;
class OSDProfile;
class PortalListConsole;
class PortalStatsConsole;
class RenderStatsConsole;
class ViewPort;

// Four independent vfptrs at +0, +4, +1c and +20. The observer uses InputSystem's defaults.
class DebugControl : public DebugAccess, public Modifier, public InputUIExtensionObserver, public ReferenceCount {
public:
    JET_HEAP_OBJECT
    JET_HEAP_ARRAYS
    static bool __cdecl CreateDebugControl(RenderKernel* kernel);
    static bool __cdecl DestroyDebugControl();
    static DebugControl& __cdecl Get();
    RenderKernel* __cdecl GetRenderKernel() const;
    Result __cdecl Update(float elapsed) override;
    void __cdecl DumpScreen();
    const Layer* __cdecl ProcessLayerState(const String&, const String&, const String&, const String&, int&, int&) const;

    bool __cdecl CreateRenderStatsConsole(const Point&, const Size&, bool, float, bool);
    bool __cdecl CreatePortalStatsConsole(const Point&, const Size&, bool, float, bool);
    bool __cdecl CreatePortalListConsole(const Point&, const Size&, float, bool);
    void __cdecl SetShowRenderStats(bool);
    bool __cdecl GetShowRenderStats() const;
    bool __cdecl ToggleRenderStats();
    void __cdecl SetShowPortalStats(bool);
    bool __cdecl GetShowPortalStats() const;
    bool __cdecl TogglePortalStats();
    void __cdecl SetShowPortalList(bool);
    bool __cdecl GetShowPortalList() const;
    bool __cdecl TogglePortalList();

    bool __cdecl CreateProfiler(const Point&, Profile::SortOption, bool, bool);
    void __cdecl ProfilerObservesMouse(InputUIExtension*);
    void __cdecl SetProfileState(bool, int);
    bool __cdecl GetProfileState() const;
    int __cdecl GetProfileType() const;
    bool __cdecl ToggleProfiler();

    DebugTextureView* __cdecl GetDebugTextureView();
    bool __cdecl CreateDebugViewport(ViewPort*, const Rect&);
    DebugViewPort* __cdecl GetDebugViewport() const;
    void __cdecl SetDebugViewportScreenPos(const Rect&);
    bool __cdecl GetDebugViewportState() const;
    void __cdecl SetDebugViewportState(bool);
    bool __cdecl ToggleDebugViewportState();
    Camera* __cdecl GetDebugViewportCamera() const;
    const Vector3& __cdecl GetDebugViewportCameraPos() const;
    const Vector3& __cdecl GetDebugViewportCameraTarget() const;
    Vector3 __cdecl GetDebugViewportCameraTarget();
    void __cdecl SetDebugViewportCameraPos(const Vector3&);
    void __cdecl SetDebugViewportCameraTarget(const Vector3&);
    void __cdecl SetDebugViewportAlignment(const Vector3&, const Vector3&);
    void __cdecl UseDebugViewportCameraTarget(Vector3*);
    static void __cdecl ResetCamera();
    static void __cdecl ResetCamera(const Vector3&, const Vector3&);

    void __cdecl SetWireframe(bool);
    bool __cdecl GetWireframe() const;
    bool __cdecl ToggleWireframe();
    void __cdecl SetVertexNormals(bool);
    bool __cdecl GetVertexNormals() const;
    bool __cdecl ToggleVertexNormals();
    void __cdecl SetFaceNormals(bool);
    bool __cdecl GetFaceNormals() const;
    bool __cdecl ToggleFaceNormals();
    void __cdecl SetObjectAxis(bool);
    bool __cdecl GetObjectAxis() const;
    bool __cdecl ToggleObjectAxis();
    void __cdecl SetTextureMode(bool);
    bool __cdecl GetTextureMode() const;
    bool __cdecl ToggleTextureMode();
    void __cdecl SetVSync(bool);
    int __cdecl GetVSync() const;
    bool __cdecl ToggleVSync();
    void __cdecl SetShowDynamicGeometry(bool);
    bool __cdecl GetShowDynamicGeometry() const;
    bool __cdecl ToggleShowDynamicGeometry();
    void __cdecl SetShowStaticGeometry(bool);
    bool __cdecl GetShowStaticGeometry() const;
    bool __cdecl ToggleShowStaticGeometry();
    static void __cdecl SetPortalStencilMode(bool);
    static bool __cdecl GetPortalStencilMode();
    static bool __cdecl TogglePortalStencilMode();
    static void __cdecl SetDebugRenderLinesMode(bool);
    static bool __cdecl GetDebugRenderLinesMode();
    static bool __cdecl ToggleDebugRenderLinesMode();

protected:
    explicit DebugControl(RenderKernel*);
    __declspec(dllexport) ~DebugControl() override;
    static DebugControl* singleton;

private:
    RenderKernel* kernel;
    Display* display;
    RenderStatsConsole* renderStats = nullptr;
    PortalStatsConsole* portalStats = nullptr;
    PortalListConsole* portalList = nullptr;
    OSDProfile* profiler = nullptr;
    DebugViewPort* viewport = nullptr;
    DebugTextureView* textures = nullptr;
    Vector3 defaultTarget{0, -10, 0};
    Vector3* target = &defaultTarget;  // +54, may alias a caller's vector
    bool profiling = false;
    int vsync = -1;
    bool showRenderStats = false;
    bool showPortalStats = false;
    bool showPortalList = false;
};
JET_LAYOUT32(sizeof(DebugControl) == 0x64);
}  // namespace Jet
