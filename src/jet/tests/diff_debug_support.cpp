// Win32 61388: run once in each isolated plugins.ini fixture, with normal DLL names. Compare stdout.
#define NOMINMAX
#include "UiRenderFixture.h"
#include <jet/InputSystem.h>
#include <jet/Modifier.h>
#include <jet/Render3DCoreCamera.h>
#include <cstring>
#include <typeinfo>

namespace {
using namespace Jet;
static_assert(sizeof(void*) == 4);
constexpr char dll[] = "DebugSupport_7c.dll";

void Check(bool ok, const char* message)
{
    if (!ok) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        std::exit(1);
    }
}

template<class F> F Proc(HMODULE module, const char* name)
{
    auto proc = GetProcAddress(module, name);
    Check(proc != nullptr, name);
    return reinterpret_cast<F>(proc);
}

template<class T> T& At(void* object, unsigned offset)
{
    return *reinterpret_cast<T*>(static_cast<unsigned char*>(object) + offset);
}

#define CONTROL(type, name, signature) Proc<type>(support, "?" #name "@DebugControl@Jet@@" signature)
using Read = bool(__cdecl*)(void*);
using Set = void(__cdecl*)(void*, bool);
struct Mode {
    const char* name;
    Read get;
    Set set;
    Read toggle;

    template<class Observe> void Exercise(void* self, Observe observe) const
    {
        set(self, true);
        Check(get(self) && observe(), name);
        Check(!toggle(self) && !get(self) && !observe(), name);
        Check(toggle(self) && get(self) && observe(), name);
        set(self, false);
        Check(!get(self) && !observe(), name);
    }
};
#define MODE(property, action) Mode{#property, CONTROL(Read, Get##property, "QBA_NXZ"), \
    CONTROL(Set, Set##property, "QAAX_N@Z"), CONTROL(Read, Toggle##action, "QAA_NXZ")}

void MissingModes(HMODULE support, void* self, bool singleton)
{
    const Mode guarded[] = {MODE(VertexNormals, VertexNormals), MODE(FaceNormals, FaceNormals),
                            MODE(ObjectAxis, ObjectAxis), MODE(TextureMode, TextureMode)};
    for (const Mode& m : guarded) {
        m.set(self, true);
        Check(!m.get(self) && m.toggle(self) == (m.toggle == guarded[3].toggle) && !m.get(self), m.name);
    }
    const Mode panels[] = {MODE(ShowPortalStats, PortalStats), MODE(ShowPortalList, PortalList),
                           MODE(ShowRenderStats, RenderStats)};
    for (const Mode& m : panels) {
        m.set(self, true);
        Check(m.get(self) == singleton && !m.toggle(self) && !m.get(self), m.name);
    }
    Check(CONTROL(Read, ToggleProfiler, "QAA_NXZ")(self) && !CONTROL(Read, GetProfileState, "QBA_NXZ")(self),
          "no profiler");
    Check(CONTROL(int(__cdecl*)(void*), GetProfileType, "QBAHXZ")(self) == -1, "no profile type");
    Check(!At<Modifier>(self, 4).Update(.125f).code, "empty modifier update");
}

void DisplayModes(HMODULE support, void* self, RenderKernel* kernel)
{
    auto* display = kernel->GetDisplay();
    Check(display != nullptr, "null renderer");
    MODE(Wireframe, Wireframe).Exercise(self, [&] { return display->GetWireFrameMode(); });
    MODE(VertexNormals, VertexNormals).Exercise(self, [&] { return display->GetVertexNormalsMode(); });
    MODE(FaceNormals, FaceNormals).Exercise(self, [&] { return display->GetTriangleNormalsMode(); });
    MODE(ObjectAxis, ObjectAxis).Exercise(self, [&] { return display->GetLocalAxesMode(); });
    MODE(ShowStaticGeometry, ShowStaticGeometry).Exercise(self, [&] { return display->GetStaticGeometryDisplayMode(); });
    MODE(ShowDynamicGeometry, ShowDynamicGeometry).Exercise(self, [&] { return display->GetDynamicGeometryDisplayMode(); });
    MODE(TextureMode, TextureMode).Exercise(self, [&] { return VCall<bool>(display, 0xbc); });

    auto sync = CONTROL(int(__cdecl*)(void*), GetVSync, "QBAHXZ");
    auto toggle = CONTROL(Read, ToggleVSync, "QAA_NXZ");
    Check(sync(self) == -1 && !toggle(self) && sync(self) == 0 && toggle(self) && sync(self) == 1, "vsync cycle");
    CONTROL(Set, SetVSync, "QAAX_N@Z")(self, false);
    Check(!sync(self), "vsync off");

    auto core = GetModuleHandleA("Render3DCore_7c.dll");
    auto stencil = Proc<bool*>(core, "?enableStencilMode@Portal@Jet@@0_NA");
    auto getStencil = CONTROL(bool(__cdecl*)(), GetPortalStencilMode, "SA_NXZ");
    auto setStencil = CONTROL(void(__cdecl*)(bool), SetPortalStencilMode, "SAX_N@Z");
    auto toggleStencil = CONTROL(bool(__cdecl*)(), TogglePortalStencilMode, "SA_NXZ");
    display->SetReflectionCull(true);
    setStencil(true);
    Check(getStencil() && *stencil && display->GetReflectionCull(), "enable stencil");
    Check(!toggleStencil() && !*stencil && !display->GetReflectionCull(), "toggle clears reflection");
    display->SetReflectionCull(true);
    setStencil(false);
    Check(!getStencil() && !display->GetReflectionCull(), "disable clears reflection");
    auto lines = Proc<bool(__cdecl*)()>(core, "?GetState@RenderLines@Jet@@SA_NXZ");
    auto getLines = CONTROL(bool(__cdecl*)(), GetDebugRenderLinesMode, "SA_NXZ");
    CONTROL(void(__cdecl*)(bool), SetDebugRenderLinesMode, "SAX_N@Z")(true);
    Check(lines() && getLines() && !CONTROL(bool(__cdecl*)(), ToggleDebugRenderLinesMode, "SA_NXZ")() &&
          !lines() && !getLines(), "render lines");

    using Process = const Layer*(__cdecl*)(void*, const String&, const String&, const String&, const String&, int&, int&);
    int x = 17, y = -42;
    const String name("DebugViewport"), empty;
    Check(!CONTROL(Process, ProcessLayerState, "QBAPBVLayer@2@ABVString@2@000AAH1@Z")(self, name, empty, empty, empty, x, y)
          && x == 17 && y == -42, "unsupported layer state");
    // Check the request queued for the next frame, without rendering or writing an image.
    CONTROL(void(__cdecl*)(void*), DumpScreen, "QAAXXZ")(self);
    Check(At<bool>(kernel, 0x99) && At<unsigned>(kernel, 0x9c) == display->GetCurrentFrame() + 1, "dump request");
}

// The two DebugResetCamera slots in call order at 2460 and 2410, respectively.
struct CameraSink {
    virtual void __cdecl Positioned(const Vector3& pos, const Vector3& target)
    {
        position = &pos;
        aim = &target;
        ++positioned;
    }
    virtual void __cdecl Reset() { ++resets; }
    const Vector3* position = nullptr;
    const Vector3* aim = nullptr;
    int resets = 0, positioned = 0;
};

void ResetCallbacks(HMODULE support, void* self)
{
    auto access = GetModuleHandleA("DebugInterface_7c.dll");
    using Register = void(__cdecl*)(void*, CameraSink*);
    auto add = Proc<Register>(access, "?AddResetCameraObject@DebugAccess@Jet@@QAAXPAVDebugResetCamera@2@@Z");
    auto remove = Proc<Register>(access, "?RemoveResetCameraObject@DebugAccess@Jet@@QAAXPAVDebugResetCamera@2@@Z");
    auto reset = CONTROL(void(__cdecl*)(), ResetCamera, "SAXXZ");
    auto aim = CONTROL(void(__cdecl*)(const Vector3&, const Vector3&), ResetCamera, "SAXABVVector3@2@0@Z");
    const Vector3 p{7, 9, 1}, t{-1, 4, 8};
    CameraSink sinks[15]; // cross the 13-entry chunk boundary
    for (auto& sink : sinks) add(self, &sink);
    add(self, &sinks[0]);
    reset();
    remove(self, &sinks[4]);
    aim(p, t);
    for (auto& sink : sinks) {
        Check(sink.resets == 1, "reset delivered exactly once");
        if (&sink == &sinks[4]) Check(!sink.positioned, "removed callback");
        else Check(sink.positioned == 1 && sink.position == &p && sink.aim == &t, "positioned reset arguments");
        remove(self, &sink);
    }
    reset();
    for (auto& sink : sinks) Check(sink.resets == 1, "empty reset list");
}

bool Same(const Vector3& a, const Vector3& b) { return a.x == b.x && a.y == b.y && a.z == b.z; }

void Viewport(HMODULE support, void* self, ViewPort& source)
{
    auto create = CONTROL(bool(__cdecl*)(void*, ViewPort*, const Rect&), CreateDebugViewport, "QAA_NPAVViewPort@2@ABURect@2@@Z");
    auto screen = CONTROL(void(__cdecl*)(void*, const Rect&), SetDebugViewportScreenPos, "QAAXABURect@2@@Z");
    auto view = CONTROL(DebugViewPort*(__cdecl*)(void*), GetDebugViewport, "QBAPAVDebugViewPort@2@XZ");
    auto camera = CONTROL(Camera*(__cdecl*)(void*), GetDebugViewportCamera, "QBAPAVCamera@2@XZ");
    using GetVector = const Vector3&(__cdecl*)(void*);
    using SetVector = void(__cdecl*)(void*, const Vector3&);
    auto position = CONTROL(GetVector, GetDebugViewportCameraPos, "QBAABVVector3@2@XZ");
    auto target = CONTROL(GetVector, GetDebugViewportCameraTarget, "QBAABVVector3@2@XZ");
    auto copy = CONTROL(Vector3*(__cdecl*)(void*, Vector3*), GetDebugViewportCameraTarget, "QAA?AVVector3@2@XZ");
    auto setPos = CONTROL(SetVector, SetDebugViewportCameraPos, "QAAXABVVector3@2@@Z");
    auto setTarget = CONTROL(SetVector, SetDebugViewportCameraTarget, "QAAXABVVector3@2@@Z");
    auto use = CONTROL(void(__cdecl*)(void*, Vector3*), UseDebugViewportCameraTarget, "QAAXPAVVector3@2@@Z");
    auto align = CONTROL(void(__cdecl*)(void*, const Vector3&, const Vector3&), SetDebugViewportAlignment,
                         "QAAXABVVector3@2@0@Z");
    const Mode visible = MODE(DebugViewportState, DebugViewportState);
    const Vector3 p{3, -6, 12}, t{14, 8, 7};
    const Rect first{12, 21, 320, 175}, second{-3, 5, 147, 84};
    visible.set(self, true);
    screen(self, first);
    setPos(self, p);
    Check(!view(self) && !camera(self) && !visible.get(self) && !visible.toggle(self), "missing viewport");
    Check(Same(position(self), {}) && Same(target(self), {0, -10, 0}), "default camera");
    align(self, p, t);
    Check(Same(position(self), {}) && Same(target(self), t), "alignment before viewport");
    auto* internal = &target(self);
    Check(create(self, &source, first), "viewport creation");
    auto* port = view(self);
    auto* cam = camera(self);
    Check(port && port->GetViewPort() == &source && cam && cam == port->GetCamera() && cam != source.GetCamera(),
          "separate debug camera");
    Check(&position(self) == &cam->GetPosition() && Same(position(self), {4, -5, 36}), "camera relative to source");
    Check(!std::memcmp(&port->GetLocalExtents(), &first, sizeof first), "viewport extents");
    visible.Exercise(self, [&] { return port->IsVisible(); });
    screen(self, second);
    Check(!std::memcmp(&port->GetLocalExtents(), &second, sizeof second), "screen position");
    Check(create(self, nullptr, first) && view(self) == port && camera(self) == cam && port->GetViewPort() == &source &&
          !std::memcmp(&port->GetLocalExtents(), &first, sizeof first), "viewport reuse");
    Vector3 external{}, saved{};
    use(self, &external);
    setPos(self, p);
    setTarget(self, t);
    Check(&target(self) == &external && Same(external, t) && Same(position(self), p), "external target");
    Check(copy(self, &saved) == &saved && Same(saved, t), "by-value camera target");
    const Quaternion before = cam->GetOrientation();
    align(self, t, p);
    const auto& q = cam->GetOrientation();
    Check(Same(external, p) && Same(saved, t) && Same(position(self), t) && std::memcmp(&q, &before, sizeof q),
          "camera realigned without changing target copy");
    std::printf("camera orientation %.6f %.6f %.6f %.6f\n", q.x, q.y, q.z, q.w);
    use(self, const_cast<Vector3*>(internal));
    Check(Same(target(self), t), "internal target retained");
}

void Panels(HMODULE support, void* self, Modifier& modifier, LayerGroup& root)
{
    using Stats = bool(__cdecl*)(void*, const Point&, const Size&, bool, float, bool);
    using List = bool(__cdecl*)(void*, const Point&, const Size&, float, bool);
    auto render = CONTROL(Stats, CreateRenderStatsConsole, "QAA_NABUPoint@2@ABUSize@2@_NM2@Z");
    auto portal = CONTROL(Stats, CreatePortalStatsConsole, "QAA_NABUPoint@2@ABUSize@2@_NM2@Z");
    auto list = CONTROL(List, CreatePortalListConsole, "QAA_NABUPoint@2@ABUSize@2@M_N@Z");
    auto ui = GetModuleHandleA("InterfaceSystem_7c.dll");
    auto pos = Proc<const Point&(__cdecl*)(Layer*)>(ui, "?GetPos@OSD@Jet@@QBAABUPoint@2@XZ");
    auto* traversed = Proc<unsigned*>(GetModuleHandleA("Render3DCore_7c.dll"), "?traversed@Portal@Jet@@0IA");
    const Mode modes[] = {MODE(ShowRenderStats, RenderStats), MODE(ShowPortalStats, PortalStats),
                          MODE(ShowPortalList, PortalList)};
    const char* names[] = {"RenderConsole", "PortalStatsConsole", "PortalListConsole"};
    for (int pass = 0; pass < 2; ++pass) {
        const Point start{14 + pass, 23};
        const Size size{100, 32 + pass};
        Check(render(self, start, size, pass != 0, .75f, !pass) && portal(self, start, size, false, .5f, pass != 0) &&
              list(self, start, size, .25f, !pass), "create or replace panels");
        Console* buffers[3];
        for (int i = 0; i < 3; ++i) {
            auto* layer = root.FindLayer(PString(names[i]));
            Check(layer && layer->IsVisible() == (pass == (i == 1)) && modes[i].get(self) == layer->IsVisible(), names[i]);
            Check(pos(layer).x == start.x && pos(layer).y == start.y, "panel position");
            auto& buffer = At<Console>(layer, 0x58);
            Check(buffer.width == size.w && buffer.height == size.h && buffer.buffer, "panel dimensions");
            buffers[i] = &buffer;
            modes[i].Exercise(self, [&] { return layer->IsVisible(); });
        }
        *traversed = 37;
        Check(!modifier.Update(.25f).code && *traversed == 37, "hidden panels preserve portal counters");
        for (const auto& mode : modes) mode.set(self, true);
        auto* stats = Proc<unsigned*>(GetModuleHandleA("Render3DCore_7c.dll"), "?stats@Cell@Jet@@0PAIA");
        if (pass) {
            stats[0] = 9000;
            stats[2] = 77;
            stats[4] = 26;
            stats[13] = 4800;
            stats[14] = 1700;
            stats[15] = 331;
            stats[16] = 913;
            stats[17] = 12;
        }
        Check(!modifier.Update(pass ? .8f : .25f).code && !*traversed, "visible panel consumes portal counters");
        const char* headings[] = {pass ? "Frame time" : "Frames per second:", "Objects:", "PortalListConsole was compiled"};
        for (int i = 0; i < 3; ++i) {
            Check(!std::memcmp(buffers[i]->buffer, headings[i], std::strlen(headings[i])), names[i]);
            std::printf("%s: %.32s %08lx\n", names[i], reinterpret_cast<char*>(buffers[i]->buffer),
                        Crc::Calc(buffers[i]->buffer, size.w * size.h, 0));
            modes[i].set(self, false);
        }
    }
}

void Profiler(HMODULE support, void* self, Modifier& modifier, LayerGroup& root)
{
    using Create = bool(__cdecl*)(void*, const Point&, Profile::SortOption, bool, bool);
    auto create = CONTROL(Create, CreateProfiler, "QAA_NABUPoint@2@W4SortOption@Profile@2@_N2@Z");
    auto set = CONTROL(void(__cdecl*)(void*, bool, int), SetProfileState, "QAAX_NH@Z");
    auto state = CONTROL(Read, GetProfileState, "QBA_NXZ");
    auto type = CONTROL(int(__cdecl*)(void*), GetProfileType, "QBAHXZ");
    auto toggle = CONTROL(Read, ToggleProfiler, "QAA_NXZ");
    auto observe = CONTROL(void(__cdecl*)(void*, InputUIExtension*), ProfilerObservesMouse, "QAAXPAVInputUIExtension@2@@Z");
    InputUIExtension input;
    observe(self, &input);
    set(self, true, 3);
    Check(!input.Count() && !state(self) && type(self) == -1, "profile requests before creation");
    const PString name("Profiling Display");
    Check(create(self, {0, 0}, Profile::SORT_TOTAL, false, false) && !Profile::GetChildTime(), "create hidden profile");
    auto* layer = root.FindLayer(name);
    Check(layer && !layer->IsVisible() && !state(self), "profile hidden");
    const Point start{11, 23};
    Check(create(self, start, Profile::SORT_COUNT, true, true) && Profile::GetChildTime() && root.FindLayer(name) == layer &&
          state(self) && layer->IsVisible() && type(self) == 0, "reuse profiler");
    set(self, false, 4);
    for (int i = 0; i <= 5; ++i) {
        const bool on = i < 5;
        Check(toggle(self) == on && state(self) == on && layer->IsVisible() == on && type(self) == (on ? i : -1),
              "profile graph cycle");
    }
    set(self, true, 2);
    Check(type(self) == 2 && toggle(self) && type(self) == 3, "explicit graph selection");
    observe(self, &input);
    observe(self, &input);
    Check(input.Count() == 1, "single profile observer");
    auto first = input.FirstObserver();
    auto* observer = *first;
    Check(first.observer.node->priority == 1 && dynamic_cast<void*>(observer) == layer, "profile input priority and owner");
    Check(!modifier.Update(2.f).code, "profile update");
    bool sampled = false;
    for (int i = 0; i < Profile::GetFuncsCount(); ++i) {
        const auto* info = Profile::GetFuncs()[i];
        if (!std::strcmp(info->name, "DebugControl::Update")) sampled = true;
    }
    Check(sampled, "profiled debug modifier");
    const unsigned click = MouseEvent::MOUSE_CLICK << 16;
    Check(observer->OnMouseEvent({click, 0, start.x + 170, start.y}) == InputEvent::PROPAGATE && type(self) == 3,
          "unmodified click");
    Check(observer->OnMouseEvent({click | 3, 0, start.x + 170, start.y}) == InputEvent::PROPAGATE && type(self) == 0,
          "modified click selects graph");
    input.RemoveObserver(observer);
    Check(!input.Count(), "profile observer detached");
    Profile::Disable();
}

void Run(RenderKernel* kernel, bool initialized)
{
    auto support = LoadLibraryA(dll);
    Check(support != nullptr, dll);
    Proc<void(__cdecl*)()>(support, "JetGetPluginsDebugSupport")();
    auto singleton = CONTROL(void**, singleton, "1PAV12@A");
    auto get = CONTROL(void*(__cdecl*)(), Get, "SAAAV12@XZ");
    auto create = CONTROL(bool(__cdecl*)(RenderKernel*), CreateDebugControl, "SA_NPAVRenderKernel@2@@Z");
    auto destroy = CONTROL(bool(__cdecl*)(), DestroyDebugControl, "SA_NXZ");
    auto owner = CONTROL(RenderKernel*(__cdecl*)(void*), GetRenderKernel, "QBAPAVRenderKernel@2@XZ");
    Check(!*singleton && !get() && destroy(), "initial singleton");
    alignas(void*) unsigned char storage[0x64]{};
    auto construct = Proc<void*(__thiscall*)(void*, RenderKernel*)>(support, "??0DebugControl@Jet@@IAE@PAVRenderKernel@1@@Z");
    Check(construct(storage, kernel) == storage && owner(storage) == kernel && !get(), "independent control");
    MissingModes(support, storage, false);
    Proc<void(__thiscall*)(void*)>(support, "??1DebugControl@Jet@@MAE@XZ")(storage);

    Check(create(kernel), "create singleton");
    auto* self = get();
    Check(self && self == *singleton && owner(self) == kernel, "singleton identity");
    auto& modifier = At<Modifier>(self, 4);
    auto& observer = At<InputUIExtensionObserver>(self, 0x1c);
    auto& refs = At<ReferenceCount>(self, 0x20);
    Check(At<void*>(self, 0) == Proc<void*>(support, "??_7DebugControl@Jet@@6BDebugAccess@1@@") &&
          At<void*>(self, 4) == Proc<void*>(support, "??_7DebugControl@Jet@@6BModifier@1@@") &&
          At<void*>(self, 0x1c) == Proc<void*>(support, "??_7DebugControl@Jet@@6BInputUIExtensionObserver@1@@") &&
          At<void*>(self, 0x20) == Proc<void*>(support, "??_7DebugControl@Jet@@6BReferenceCount@1@@"), "control vtables");
    Check(!std::strcmp(typeid(refs).raw_name(), ".?AVDebugControl@Jet@@") && dynamic_cast<void*>(&refs) == self &&
          dynamic_cast<Modifier*>(&refs) == &modifier && dynamic_cast<InputUIExtensionObserver*>(&refs) == &observer,
          "control RTTI and cross-casts");
    Check(refs.GetReferenceCount() == 1 && create(kernel) && get() == self && refs.GetReferenceCount() == 2,
          "repeated creation retains singleton");
    Check(destroy() && get() == self && refs.GetReferenceCount() == 1, "intermediate release");
    auto* host = modifier.GetHost();
    const PString name("DebugControl");
    Check(host && host->Find(name) == &modifier && modifier.GetName() == name && modifier.GetPriority() == .5f,
          "scene modifier registered");
    modifier.SetPriority(.25f);
    modifier.SetName(PString("debug probe"));
    Check(modifier.GetPriority() == .25f && host->Find(PString("debug probe")) == &modifier, "modifier virtual setters");
    modifier.SetName(name);
    observer.OnInputGetEvent();
    Check(observer.OnKeyboardEvent({0x1e0080}) == InputEvent::PROPAGATE && observer.OnCharEvent({0, 'a'}) == InputEvent::PROPAGATE &&
          observer.OnMouseEvent({MouseEvent::MOUSE_DOWN << 16, 1, 7, 9}) == InputEvent::PROPAGATE, "control input propagation");
    observer.OnInputLostEvent();
    if (!initialized) {
        MissingModes(support, self, true);
    } else {
        auto osd = Proc<ReferenceCount**>(GetModuleHandleA("InterfaceSystem_7c.dll"), "?osdSys@OSD@Jet@@0PAVOSDSystem@2@A");
        Check(!*osd, "no overlays before creation");
        DisplayModes(support, self, kernel);
        ResetCallbacks(support, self);
        Camera camera;
        camera.SetPosition({4, 5, 6});
        ViewPort source(&camera, {0, 0, 640, 480}, nullptr);
        auto* root = source.GetParent();
        Check(root != nullptr, "render layer root");
        Viewport(support, self, source);
        Panels(support, self, modifier, *root);
        Profiler(support, self, modifier, *root);
        Check(*osd && (*osd)->GetReferenceCount() == 4, "three panels and profiler");
        Check(destroy() && !*osd && !root->FindLayer(PString("DebugViewport")), "overlay and viewport shutdown");
    }
    if (!initialized) Check(destroy(), "destroy before renderer initialization");
    // Retail checks the pre-release count at 16BA. Compare the stale address, never dereference it.
    Check(*singleton == self && get() == self && !host->Find(name), "final release removes modifier but retains address");
    std::printf("%s: released and detached\n", initialized ? "null renderer" : "no display");
    // Unload before the second cycle. Once profiling starts, KernelStandard retains pointers into the DLL.
    if (!initialized) Check(FreeLibrary(support) && !GetModuleHandleA(dll), "unload before reinitialization");
}
} // namespace

int main()
{
    PluginCollection keep(UId(0));
    Profile::Disable();
    auto render = GetModuleHandleA("RenderSystem_7c.dll");
    alignas(void*) unsigned char storage[0xe8]{};
    auto make = Proc<RenderKernel*(__thiscall*)(void*, SceneGraph*, float)>(render,
        "??0RenderKernel@Jet@@QAE@PAVSceneGraph@1@M@Z");
    auto* kernel = make(storage, nullptr, 0.f);
    Check(kernel && !kernel->GetDisplay(), "uninitialized render kernel");
    Run(kernel, false);
    Proc<void(__thiscall*)(RenderKernel*)>(render, "??1RenderKernel@Jet@@UAE@XZ")(kernel);
    UiRenderFixture fixture;
    Run(static_cast<RenderKernel*>(fixture.kernel), true);
}
