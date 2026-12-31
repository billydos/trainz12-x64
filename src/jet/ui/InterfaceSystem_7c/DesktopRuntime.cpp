#include "Desktop.h"
#include "DialogUtils.h"
#include "DragNDropState.h"
#include "NormalState.h"
#include "OSDLines.h"
#include "RegionDisplay.h"

namespace Jet::UI {
namespace {

constexpr unsigned char Mono = 0x10;

void SetDimensions(DesktopContext& context, const RenderKernel& kernel)
{
    if (context.group) {
        const Rect& view = context.group->GetViewRect();
        context.width = view.w;
        context.height = view.h;
    } else {
        const Size& size = kernel.GetDisplay()->GetWindowSize();
        context.width = size.w;
        context.height = size.h;
    }
}

Rect Bounds(const DesktopContext& context)
{
    return {0, 0, context.width, context.height};
}

void InitInput(Desktop& desktop, const AutoReference<InputUIExtension>& input)
{
    SetDimensions(*desktop.context, *desktop.kernel);
    desktop.context->input = input;
    if (auto* extension = input.Get()) {
        extension->AddObserver(&desktop, 0);
        extension->GetMouse()->SetBoundings(Bounds(*desktop.context));
    }
}

void OpenContext(Desktop& desktop, OS* os)
{
    DesktopContext& context = *desktop.context;
    context.state = desktop.normalState;
    context.manager = new RegionDisplayManager(context.group);
    if (os) Region::SetDesktop(&desktop);
    context.cursor = new Cursor;
    context.cursor->Init(desktop.database, PString("Arrow.cursor"), context.group);
    context.cursor->SetPriority(30000);

    // Only the initial context reads the option; additional contexts inherit it.
    if (os) {
        bool mono;
        os->GetOptions()->Get("Mono", mono, false);
        desktop.flags = (desktop.flags & ~Mono) | (mono ? Mono : 0);
    }
    if (desktop.flags & Mono) {
        FontInstance font;
        font.Init(desktop.database, PString("font8a.tga.font"));
        const PString name("Interface Kit Console");
        context.console = os ? new OSDConsole(name, 100000) : new OSDConsole(context.group, name, 100000);
        context.console->Init(font);
        context.console->Init(Size{80, 30});
        context.console->SetOpacity(0.6f);
        context.console->SetPos({5, 50});
    }
    context.state->Open(desktop.mouse, nullptr);
    context.root = new DialogPopup;
    context.root->SetName(PString("PopUps"));
    context.root->Init();
    desktop.AddDialog(context.root);
}

void ResetSelections(Desktop& desktop)
{
    for (auto it = desktop.states.First(); it != desktop.states.End(); ++it) (*it)->ResetSelection();
}

void SuspendContext(Desktop& desktop)
{
    DesktopContext& context = *desktop.context;
    context.cursorVisible = context.cursor->IsVisible();
    context.cursor->SetVisible(false);
    context.state->Cancel();
    ResetSelections(desktop);
    if (auto* input = context.input.Get()) input->RemoveObserver(&desktop);
}

void ReleaseRegions(DesktopContext& context)
{
    while (Region* root = context.regions.First()) {
        context.regions.Unlink(root);
        Desktop::ReleaseTree(root);
    }
}

void ReleaseContext(Desktop& desktop, DesktopContext& context)
{
    delete context.console;
    context.console = nullptr;
    if (auto* input = context.input.Get()) {
        input->RemoveObserver(&desktop);
        context.input = nullptr;
    }
    delete context.manager;
    context.manager = nullptr;
    delete context.cursor;
    context.cursor = nullptr;
}

}  // namespace

bool __cdecl Desktop::Init(OS* os, RenderKernel* render, Input& input)
{
    if (kernel) return false;
    AutoReference<InputUIExtension> extension;
    extension = new InputUIExtension;
    return extension.Get()->Init(input) && Init(os, render, extension);
}

bool __cdecl Desktop::Init(OS* os, RenderKernel* render, InputUIExtension* input)
{
    if (kernel || !input) return false;
    AutoReference<InputUIExtension> extension;
    input->AddReference();
    extension = input;
    return Init(os, render, extension);
}

bool __cdecl Desktop::Init(OS* os, RenderKernel* render, AutoReference<InputUIExtension> input)
{
    if (kernel) return false;
    kernel = render;
    InitInput(*this, input);
    State::SetDesktop(this);
    PString path;
    os->GetOptions()->Get("Jet", path);
    File::Path resources(path.Text());
    resources.AddPath("Resources");
    database = new ResourceNamelessDatabase(PString(resources), PString("AuranJetResources"));
    if (!os->GetOptions()->Get("UIWarnings")) database->SetWarnings(false);

    dragState = new DragNDropState;
    RegisterState(dragState);
    normalState = new NormalState;
    RegisterState(normalState);
    OpenContext(*this, os);
    task = new InterfaceTask(this);
    return true;
}

DesktopContext* __cdecl Desktop::CreateContext(OS*, AutoReference<InputUIExtension> input, LayerGroup* group)
{
    if (!kernel) return nullptr;
    auto* created = new DesktopContext{};
    created->group = group;
    if (context) SuspendContext(*this);
    context = created;
    InitInput(*this, input);
    OpenContext(*this, nullptr);
    return created;
}

void __cdecl Desktop::SetContext(DesktopContext* target)
{
    if (target == context) return;
    if (context) SuspendContext(*this);
    context = target ? target : &defaultContext;
    if (auto* input = context->input.Get()) input->AddObserver(this, 0);
    RegionDisplayManager::current = context->manager;
    context->cursor->SetVisible(context->cursorVisible);
    Resize();
}

void __cdecl Desktop::DestroyContext(DesktopContext* target)
{
    DesktopContext* previous = context;
    // Free inactive displays under their own manager without suspending the active state.
    if (target != previous) {
        context = target;
        RegionDisplayManager::current = target->manager;
    }
    if (context->root) context->root->ClosePopups();
    ReleaseRegions(*context);
    ReleaseContext(*this, *context);
    delete context;
    context = nullptr;
    if (target == previous) {
        SetContext(&defaultContext);
    } else {
        context = previous;
        RegionDisplayManager::current = previous->manager;
    }
}

void __cdecl Desktop::Done()
{
    delete task;
    task = nullptr;
    if (context != &defaultContext) DestroyContext(context);
    if (defaultContext.root) defaultContext.root->ClosePopups();
    ResetSelections(*this);
    ReleaseRegions(defaultContext);
    for (auto it = states.First(); it != states.End(); it = states.Remove(it)) {
        (*it)->Done();
        (*it)->ReleaseReference();
    }
    ReleaseContext(*this, defaultContext);
    if (normalState) normalState->ReleaseReference();
    normalState = nullptr;
    if (dragState) dragState->ReleaseReference();
    dragState = nullptr;
    delete database;
}

void __cdecl Desktop::Resize()
{
    if (!kernel) return;
    SetDimensions(*context, *kernel);
    if (auto* input = context->input.Get()) input->GetMouse()->SetBoundings(Bounds(*context));
    for (Region* root = context->regions.First(); root; root = root->Next())
        root->SetViewPortSize(Bounds(*context));
}

void Desktop::RemoveDeleted(Region* region)
{
    if (!region) region = context->regions.First();
    while (region) {
        Region* next = region->Next();
        if (region->IsDeleted()) Free(region);
        else if (Region* child = region->FirstChild()) RemoveDeleted(child);
        region = next;
    }
    flags &= ~2;
}

bool Desktop::Update(float dt)
{
    if (flags & 2) {
        RemoveDeleted(nullptr);
        RefreshMouse();
    }
    if (jobs) jobs->Update();
    timer.Update();
    if (previousMouse.pos.x != mouse.pos.x || previousMouse.pos.y != mouse.pos.y) {
        if (context->state)
            context->state->Moved(mouse, {mouse.pos.x - previousMouse.pos.x, mouse.pos.y - previousMouse.pos.y});
        previousMouse = mouse;
    }
    if (context->state) context->state->Update(dt);
    if (context->state) context->state->UpdateAutomatic(mouse);
    Paint(dt);
    return (flags & 4) != 0;
}

void Desktop::Paint(float dt)
{
    if ((flags & 1) || (context->state && context->state->IsAnimate())) {
        if (context->state->IsAnimate()) context->state->Animate();
        context->state->PrePaint();
    }
    context->manager->Update(dt);
    if (context->state) context->state->Paint();
    *context->cursor = mouse.pos;
    if ((flags & Mono) && context->state) {
        Console& console = *context->console;
        console.Clear();
        console.Printf("Mouse    : %4dx%4d  Buttons: %s%s%s-%s%s\n", mouse.pos.x, mouse.pos.y,
                       mouse.modifiers & 4 ? "Shift " : "", mouse.modifiers & 1 ? "Alt " : "",
                       mouse.modifiers & 2 ? "Ctrl " : "", mouse.buttons & 1 ? "Left " : "",
                       mouse.buttons & 2 ? "Right " : "");
        context->state->MonoStats(console);
        static unsigned frames;
        ++frames;
    }
}

}  // namespace Jet::UI
