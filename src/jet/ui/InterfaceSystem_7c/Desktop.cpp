#include "Desktop.h"
#include "Dialog.h"

namespace Jet::UI {

const UId& InterfaceSystem::uid = UId("290B8A20-EAFB-11d4-9AD8-0001025364B8");
DesktopContext Desktop::defaultContext;

Desktop::Desktop() : context(&defaultContext)
{
    mouse.pos = previousMouse.pos = {};
    mouse.modifiers = mouse.buttons = previousMouse.modifiers = previousMouse.buttons = 0;
    // The input reference and region tree belong to the shared context, not this constructor.
    context->group = nullptr;
    context->width = context->height = 0;
    context->console = nullptr;
    context->state = nullptr;
    context->root = nullptr;
    context->manager = nullptr;
    context->cursor = nullptr;
    context->cursorVisible = false;
    flags &= 0x28;
}

// Done owns the live context and registered references. Destruction just releases member storage.
Desktop::~Desktop() = default;

State* __cdecl Desktop::GetState() const
{
    return context->state;
}

Region* __cdecl Desktop::AllocRegionType(const PString& name, bool)
{
    return Region::CreateInstance(name);
}

void __cdecl Desktop::RegisterState(State* state)
{
    state->AddReference();
    states.Add(state);
    state->Init();
}

void __cdecl Desktop::SetState(State* state)
{
    if (context->state) {
        context->state->SetKeyFocus(nullptr);
        context->state->SetFocus(nullptr);
    }
    State* previous = context->state;
    if (previous == state) return;
    if (previous) previous->Close(mouse, state);
    context->state = state;
    if (state) state->Open(mouse, previous);
    else flags |= 4;
}

void __cdecl Desktop::SetMousePos(int x, int y)
{
    if (auto* input = context->input.Get()) input->GetMouse()->SetPosition({x, y});
}

State* __cdecl Desktop::FindState(const PString& name)
{
    for (auto it = states.First(); it != states.End(); ++it) {
        if ((*it)->GetName() == name) return *it;
    }
    return nullptr;
}

void __cdecl Desktop::SetState(const PString& name)
{
    SetState(FindState(name));
}

void Desktop::SetMouseLock(bool lock)
{
    flags = (flags & 0x3f) | (lock ? 0x40 : 0);
    if (!lock) SetMousePos(mouse.pos.x, mouse.pos.y);
}

void Desktop::RefreshMouse()
{
    if (context->state) {
        context->state->Refresh();
        context->state->Moved(mouse, {});
    }
}

Region* Desktop::FindRegionAt(const Point& point, unsigned long mask)
{
    Region* last = context->regions.Last();
    if (!last) return nullptr;
    Rect bounds{0, 0, context->width, context->height};
    return last->FindRegionAt(point, bounds, bounds, mask);
}

void Desktop::HideDialog(Dialog* dialog)
{
    if (context->state) context->state->CheckFocus(dialog);
    if (context->state) context->state->CheckKeyFocus(dialog);
    Region* underMouse = FindRegionAt(mouse.pos, 1);
    if (underMouse && context->state) context->state->SetFocus(underMouse);
}

Region* Desktop::CreateControl(const ConfigData& data, bool edit)
{
    return Region::CreateInstance(data, edit);
}

void Desktop::UnlinkRegion(Region* region)
{
    if (context->state) context->state->CheckKeyFocus(region);
    if (context->state) context->state->CheckFocus(region);
    timer.Remove(region);
    if (context->state) context->state->Invalidate(region);
    if (dynamic_cast<Dialog*>(region)) region->SetChildrenDirty();
    region->Unlink();
}

void Desktop::ReleaseTree(Region* region)
{
    for (Region* child = region->FirstChild(); child;) {
        Region* next = child->Next();
        ReleaseTree(child);
        child = next;
    }
    region->ReleaseReference();
}

void Desktop::Free(Region* region)
{
    UnlinkRegion(region);
    ReleaseTree(region);
}

InterfaceTask::InterfaceTask(Desktop* owner) : Task(PString("Interface"), 3.0f, true), desktop(owner) {}

Desktop* InterfaceTask::GetDesktop()
{
    return desktop;
}

Task::UpdateCode __cdecl InterfaceTask::Update(float dt)
{
    return desktop->Update(dt) ? EXIT : CONTINUE;
}

unsigned __cdecl InterfaceTask::GetInterval() const
{
    return 1000;
}

CursorStack::~CursorStack()
{
    if (!head) return;
    for (Chunk* chunk = head->next; chunk != head;) {
        Chunk* next = chunk->next;
        delete chunk;
        chunk = next;
    }
    delete head;
}

void CursorStack::Push(const Value& cursor)
{
    if (!head) {
        head = new Chunk;
        head->next = head->prev = head;
    } else if (head->prev->count == 9) {
        Chunk* chunk = new Chunk;
        chunk->prev = head->prev;
        chunk->next = head;
        head->prev->next = chunk;
        head->prev = chunk;
    }
    Chunk* tail = head->prev;
    tail->data[tail->count++] = cursor;
}

CursorStack::Value CursorStack::Pop()
{
    Chunk* tail = head->prev;
    // A popped slot keeps its reference until overwritten or the nine-slot block is freed.
    Value cursor = tail->data[--tail->count];
    if (!tail->count) {
        if (tail == head) head = nullptr;
        else {
            tail->prev->next = head;
            head->prev = tail->prev;
        }
        delete tail;
    }
    return cursor;
}

bool Timer::RegionEvent::Fire()
{
    deadline += period;
    return region->Timer();
}

Region* Timer::RegionEvent::GetRegion()
{
    return region;
}

void Timer::RegionEvent::Dump(Console& console)
{
    console.Printf("%10lu %5lu Region", deadline, period);
}

Timer::~Timer()
{
    events.Clear();
}

Timer::RegionEvent* Timer::Find(Region* region) const
{
    for (auto* event = events.First(); event; event = events.Next(event)) {
        if (event->GetRegion() == region) return event;
    }
    return nullptr;
}

void Timer::Insert(RegionEvent* event)
{
    auto* before = events.First();
    while (before && before->deadline < event->deadline) before = events.Next(before);
    if (!before) return events.Add(event);
    event->next = before;
    event->prev = before->prev;
    if (before->prev) before->prev->next = event;
    else events.first = event;
    before->prev = event;
    ++events.count;
}

void Timer::Add(Region* region, unsigned long period, unsigned long deadline)
{
    if (auto* old = Find(region)) {
        events.Remove(old);
        delete old;
    }
    auto* event = new RegionEvent;
    event->region = region;
    event->period = period;
    event->deadline = deadline;
    Insert(event);
}

void Timer::Remove(Region* region)
{
    for (auto* event = events.First(); event;) {
        auto* next = events.Next(event);
        for (auto* owner = event->GetRegion(); owner; owner = owner->Parent()) {
            if (owner == region) {
                events.Remove(event);
                delete event;
                break;
            }
        }
        event = next;
    }
}

void Timer::Update()
{
    unsigned long now = Time::Ms();
    // Hold recurring events aside so a timer can fire at most once in this update.
    Timer pending;
    while (auto* event = events.First()) {
        if (event->deadline >= now) break;
        events.Remove(event);
        if (event->Fire()) delete event;
        else pending.events.Add(event);
    }
    while (auto* event = pending.events.First()) {
        pending.events.Remove(event);
        Insert(event);
    }
}

}  // namespace Jet::UI
