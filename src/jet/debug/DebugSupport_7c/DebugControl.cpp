#include "DebugControl.h"
#include "Consoles.h"
#include "DebugTextureView.h"
#include "../../ui/InterfaceSystem_7c/OSDProfile.h"
#include <jet/Render3DCoreCamera.h>

namespace Jet {

DebugControl* DebugControl::singleton = nullptr;

DebugControl::DebugControl(RenderKernel* owner)
    : Modifier(owner, PString("DebugControl"), 0.5f), kernel(owner), display(static_cast<const RenderKernel*>(owner)->GetDisplay())
{
}

namespace {
template<class T> void Destroy(T*& object)
{
    delete object;
    object = nullptr;
}
}  // namespace

DebugControl::~DebugControl()
{
    Modifier::SetHost(static_cast<ModifierHost*>(nullptr));
    Destroy(textures);
    Destroy(viewport);
    Destroy(portalList);
    Destroy(portalStats);
    Destroy(renderStats);
    Destroy(profiler);
}

bool __cdecl DebugControl::CreateDebugControl(RenderKernel* owner)
{
    if (singleton) singleton->AddReference();
    else singleton = new DebugControl(owner);
    return singleton != nullptr;
}

bool __cdecl DebugControl::DestroyDebugControl()
{
    if (singleton) {
        // 16ba..16d3 tests the old count. A final release leaves the retail pointer stale.
        const int before = singleton->GetReferenceCount();
        singleton->ReleaseReference();
        if (!before) singleton = nullptr;
    }
    return true;
}

DebugControl& __cdecl DebugControl::Get() { return *singleton; }
RenderKernel* __cdecl DebugControl::GetRenderKernel() const { return kernel; }

Modifier::Result __cdecl DebugControl::Update(float elapsed)
{
    static Profile::Info info{"DebugControl::Update", "C:/src/trainz/candidate/ts12_sp1/Jet/Src/Jet/DebugSupport/DebugControl.cpp",
                              0, 0, -1, 0x80000000u, 0, 0};
    Profile scope(&info);
    if (singleton) {
        if (renderStats && showRenderStats) renderStats->DisplayStats(elapsed);
        if (portalStats && showPortalStats) portalStats->DisplayStats(elapsed);
        if (portalList && showPortalList) portalList->DisplayStats(elapsed);
        if (profiler && profiling) profiler->Update(elapsed);
    }
    return 0;
}

void __cdecl DebugControl::DumpScreen()
{
    if (singleton && kernel) kernel->DumpScreen(0);
}

const Layer* __cdecl DebugControl::ProcessLayerState(const String&, const String&, const String&, const String&,
                                                     int&, int&) const
{
    return nullptr;  // 24c0: xor eax,eax; ret. Neither output is written.
}

bool __cdecl DebugControl::CreateRenderStatsConsole(const Point& pos, const Size& size, bool detail, float scale, bool show)
{
    Destroy(renderStats);
    renderStats = new RenderStatsConsole(kernel, pos, size, detail, scale);
    renderStats->SetVisible(show);
    showRenderStats = show;
    return true;
}

bool __cdecl DebugControl::CreatePortalStatsConsole(const Point& pos, const Size& size, bool detail, float scale, bool show)
{
    Destroy(portalStats);
    portalStats = new PortalStatsConsole(kernel, pos, size, detail, scale);
    portalStats->SetVisible(show);
    showPortalStats = show;
    return true;
}

bool __cdecl DebugControl::CreatePortalListConsole(const Point& pos, const Size& size, float scale, bool show)
{
    Destroy(portalList);
    portalList = new PortalListConsole(kernel, pos, size, scale);
    portalList->SetVisible(show);
    showPortalList = show;
    return true;
}

void __cdecl DebugControl::SetShowRenderStats(bool show)
{
    if (!singleton) return;
    showRenderStats = show;
    if (renderStats) renderStats->SetVisible(show);
}

void __cdecl DebugControl::SetShowPortalStats(bool show)
{
    if (!singleton) return;
    showPortalStats = show;
    if (portalStats) portalStats->SetVisible(show);
}

void __cdecl DebugControl::SetShowPortalList(bool show)
{
    if (!singleton) return;
    showPortalList = show;
    if (portalList) portalList->SetVisible(show);
}

bool __cdecl DebugControl::GetShowRenderStats() const { return singleton && showRenderStats; }
bool __cdecl DebugControl::GetShowPortalStats() const { return singleton && showPortalStats; }
bool __cdecl DebugControl::GetShowPortalList() const { return singleton && showPortalList; }

bool __cdecl DebugControl::ToggleRenderStats()
{
    SetShowRenderStats(!GetShowRenderStats());
    return GetShowRenderStats();
}

bool __cdecl DebugControl::TogglePortalStats()
{
    SetShowPortalStats(!GetShowPortalStats());
    return GetShowPortalStats();
}

bool __cdecl DebugControl::TogglePortalList()
{
    SetShowPortalList(!GetShowPortalList());
    return GetShowPortalList();
}

bool __cdecl DebugControl::CreateProfiler(const Point& pos, Profile::SortOption sort, bool children, bool show)
{
    if (!profiler) {
        profiler = new OSDProfile(PString("Profiling Display"), 100000);
        profiler->Init(PString("font8a.font"));
    }
    profiler->SetPos(pos);
    profiler->SetVisible(show);
    Profile::SortBy(sort);
    Profile::ChildTime(children);
    Profile::Enable(~0u);
    profiling = show;
    if (show) profiler->SetGraph(0);
    return true;
}

void __cdecl DebugControl::ProfilerObservesMouse(InputUIExtension* input)
{
    if (singleton && profiler) input->AddObserver(profiler, 1);
}

void __cdecl DebugControl::SetProfileState(bool show, int type)
{
    if (!singleton || !profiler) return;
    profiling = show;
    profiler->SetVisible(show);
    if (show) profiler->SetGraph(type);
}

bool __cdecl DebugControl::GetProfileState() const { return singleton && profiling; }
int __cdecl DebugControl::GetProfileType() const
{
    return singleton && profiler && profiling ? static_cast<int>(profiler->GetGraph()) : -1;
}

bool __cdecl DebugControl::ToggleProfiler()
{
    if (!singleton || !profiler) return true;
    const unsigned next = profiling ? profiler->GetGraph() + 1 : 0;
    SetProfileState(next != 5, next);
    return profiling;
}

DebugTextureView* __cdecl DebugControl::GetDebugTextureView()
{
    if (!textures) textures = new DebugTextureView;
    return textures;
}

// 2950 is a bare return. Clients create the singleton directly, not via a registered factory.
extern "C" void __cdecl JetGetPluginsDebugSupport() {}

}  // namespace Jet
