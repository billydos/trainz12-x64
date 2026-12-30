#include "AnimationFiles.h"

#include "../../core/KernelStandard_7c/X87.h"
#include <windows.h>

namespace Jet {
namespace {

const PString& NullBone()
{
    // The reference itself is a data export, not a local empty string.
    static auto* const value = reinterpret_cast<PString**>(
        GetProcAddress(GetModuleHandleA("Render3DCore_7c.dll"), "?nullString@BoneModifier@Jet@@2AAVPString@2@A"));
    return **value;
}

void AssignName(PString& target, const PString& value)
{
    if (target.node) PString::Cache()->Destroy(target.node);
    ::new (&target) PString(value);
}

}  // namespace

AnimationEvent::AnimationEvent() = default;
AnimationEvent::AnimationEvent(const PString& name, unsigned long type, unsigned long frame, AnimationModifier* modifier)
    : name(name), type(type), frame(frame), modifier(modifier) {}
AnimationEvent::AnimationEvent(const AnimationEvent&) = default;
AnimationEvent::~AnimationEvent() = default;
AnimationEvent& __cdecl AnimationEvent::operator=(const AnimationEvent& other)
{
    // Assignment changes the payload but leaves the destination's owner in place.
    SetName(other.name);
    type = other.type;
    frame = other.frame;
    return *this;
}
const PString& __cdecl AnimationEvent::GetName() const { return name; }
unsigned long __cdecl AnimationEvent::GetType() const { return type; }
unsigned long __cdecl AnimationEvent::GetFrame() const { return frame; }
const AnimationModifier* __cdecl AnimationEvent::GetAnimationModifier() const { return modifier; }
void __cdecl AnimationEvent::SetName(const PString& value) { AssignName(name, value); }
void __cdecl AnimationEvent::SetType(unsigned long value) { type = value; }
void __cdecl AnimationEvent::SetFrame(unsigned long value) { frame = value; }
void __cdecl AnimationEvent::SetAnimationModifier(AnimationModifier* value) { modifier = value; }

AnimationModifier::AnimationModifier(const PString& name, float priority)
    : BoneModifier(name, priority, NullBone(), 0), display(nullptr), bones(nullptr), events(nullptr), eventCount(0),
      flags(0), influence(1), influenceLimit(1), influenceInTime(1), influenceOutTime(1), progress(0), progressEnd(1),
      playing(false), elapsed(0), speed(1), previousFrame(0), fromFrame(0), toFrame(0), fraction(0), totalFrames(0),
      totalTime(0), totalDistance(0), defaultSpeed(1), sharedBones(0), reachedLimit(0), relativeLocalFrame(0) {}

// Copy construction/assignment copy even the owning pointers. CreateInstance, below, is
// the operation which actually shares the skeleton and rebinds a private set of events.
AnimationModifier::AnimationModifier(const AnimationModifier& other) : BoneModifier(other)
{
    CopyState(other);
}

AnimationModifier& AnimationModifier::operator=(const AnimationModifier& other)
{
    BoneModifier::operator=(other);
    CopyState(other);
    return *this;
}

void AnimationModifier::CopyState(const AnimationModifier& other)
{
    display = other.display;
    bones = other.bones;
    observers = other.observers;
    events = other.events;
    eventCount = other.eventCount;
    flags = other.flags;
    X87Copy(influence, other.influence);
    X87Copy(influenceLimit, other.influenceLimit);
    X87Copy(influenceInTime, other.influenceInTime);
    X87Copy(influenceOutTime, other.influenceOutTime);
    X87Copy(progress, other.progress);
    X87Copy(progressEnd, other.progressEnd);
    playing = other.playing;
    X87Copy(elapsed, other.elapsed);
    X87Copy(speed, other.speed);
    previousFrame = other.previousFrame;
    fromFrame = other.fromFrame;
    toFrame = other.toFrame;
    X87Copy(fraction, other.fraction);
    totalFrames = other.totalFrames;
    X87Copy(totalTime, other.totalTime);
    X87Copy(totalDistance, other.totalDistance);
    X87Copy(defaultSpeed, other.defaultSpeed);
    unitType = other.unitType;
    sharedBones = other.sharedBones;
    reachedLimit = other.reachedLimit;
    relativeLocalFrame = other.relativeLocalFrame;
    resource = other.resource;
    SetXRefFileName(other.xRefFileName);
}

AnimationModifier::~AnimationModifier()
{
    if (!(flags & SuppressEvents)) {
        AnimationEvent event(Modifier::GetName(), 11, GetFinalFrame(), this);
        NotifyObservers(event);
    }
    SetBoneDataArray(nullptr);
    SetEventArray(nullptr, 0);
    if (resource.Get()) resource.Get()->Unlock();
}

AnimationModifier* __cdecl AnimationModifier::CreateInstance(const ResourceDatabase* db, const PString& name,
                                                             unsigned long flags)
{
    AutoReference<const AnimationResource> source;
    source = static_cast<const AnimationResource*>(db->Get(name, 0));
    if (!source.Get() || source.Get()->Lock().code) return nullptr;
    auto* instance = source.Get()->GetAnim()->CreateInstance(flags);
    instance->resource = source;
    return instance;
}

AnimationModifier* __cdecl AnimationModifier::CreateInstance(unsigned long value) const
{
    auto* instance = new AnimationModifier(Modifier::GetName(), 0.5f);
    X87Copy(instance->defaultSpeed, defaultSpeed);
    X87Copy(instance->totalTime, totalTime);
    X87Copy(instance->totalDistance, totalDistance);
    instance->totalFrames = totalFrames;
    instance->bones = bones;
    instance->unitType = unitType;
    instance->relativeLocalFrame = relativeLocalFrame;
    if (eventCount) instance->CopyEventArray(events, eventCount);
    instance->sharedBones = true;
    instance->SetFlags(value);
    if ((value & (Reverse | Loop)) == Reverse) {
        instance->progress = 1;
        instance->progressEnd = 0;
    }
    return instance;
}

const AnimationResource* __cdecl AnimationModifier::GetResource() const { return resource.Get(); }
Display* __cdecl AnimationModifier::GetDisplay() const { return display; }
void __cdecl AnimationModifier::SetDisplay(Display* value) { display = value; }
const PString& __cdecl AnimationModifier::GetXRefFileName() const { return xRefFileName; }
void __cdecl AnimationModifier::SetXRefFileName(const PString& value) { AssignName(xRefFileName, value); }
unsigned long __cdecl AnimationModifier::GetUnitType() const { return unitType; }
void __cdecl AnimationModifier::SetUnitType(unsigned long value) { unitType = value; }
float __cdecl AnimationModifier::GetUnitScale() const
{
    switch (unitType) {
    case 1: return 0.001f;
    case 2: return 0.01f;
    case 3: return 1;
    case 4: return 1000;
    default: return 0;
    }
}

const AnimationEvent* __cdecl AnimationModifier::GetEventArray() const { return events; }
unsigned long __cdecl AnimationModifier::GetEventNum() const { return eventCount; }
void __cdecl AnimationModifier::SetEventArray(AnimationEvent* value, unsigned long count)
{
    delete[] events;
    events = value;
    eventCount = count;
}

void __cdecl AnimationModifier::CopyEventArray(const AnimationEvent* value, unsigned long count)
{
    delete[] events;
    events = nullptr;
    events = new AnimationEvent[count];
    eventCount = count;
    for (unsigned long i = 0; i < count; ++i) {
        events[i].modifier = this;
        events[i] = value[i];
    }
}

void __cdecl AnimationModifier::AddEvent(const AnimationEvent& event)
{
    auto* next = new AnimationEvent[eventCount + 1];
    unsigned long out = 0;
    for (unsigned long i = 0; i < eventCount; ++i) {
        const auto& old = events[i];
        if (old.frame == event.frame && old.type == event.type && old.name == event.name) {
            delete[] next;
            return;
        }
        if (i == out && old.frame > event.frame) {
            next[out] = event;
            next[out++].modifier = this;
        }
        next[out] = old;
        next[out++].modifier = this;
    }
    if (out == eventCount) {
        next[out] = event;
        // 0x4979 appends without writing the owner; only the first entry takes the 0x49d4 path.
        if (!eventCount) next[out].modifier = this;
    }
    SetEventArray(next, eventCount + 1);
}

void __cdecl AnimationModifier::DeleteEvent(int index)
{
    if (!events || index >= static_cast<int>(eventCount)) return;
    auto* next = new AnimationEvent[eventCount - 1];
    for (int i = 0; i < static_cast<int>(eventCount) - 1; ++i) {
        next[i] = events[i + (i >= index)];
        next[i].modifier = this;
    }
    SetEventArray(next, eventCount - 1);
}

void __cdecl AnimationModifier::ModifyEvent(int index, const AnimationEvent& event)
{
    if (!events || index < 0 || index >= static_cast<int>(eventCount)) return;
    if (events[index].frame == event.frame) {
        events[index] = event;
    } else {
        DeleteEvent(index);
        AddEvent(event);
    }
}

void __cdecl AnimationModifier::AddObserver(AnimationObserver* observer) { observers.Add(observer); }
AnimationModifier::Result __cdecl AnimationModifier::RemoveObserver(AnimationObserver* observer)
{
    return observers.Remove(observer) ? 0 : 2;
}
void __cdecl AnimationModifier::NotifyObservers(AnimationEvent& event) { observers.Notify(event); }

void __cdecl AnimationModifier::SendCompletionEvent()
{
    AnimationEvent event(PString(), 9, GetFinalFrame(), this);
    NotifyObservers(event);
}

void __cdecl AnimationModifier::SendLoopCompletionEvent()
{
    if (flags & SuppressEvents) return;
    AnimationEvent event(PString(), 10, GetFinalFrame(), this);
    NotifyObservers(event);
}

void __cdecl AnimationModifier::ProcessEvents(unsigned long from, unsigned long to)
{
    if (!events || !eventCount || (flags & SuppressEvents)) return;
    if (flags & Reverse) {
        const auto temp = from;
        from = to;
        to = temp;
    }
    if (to < from) return;
    for (unsigned long i = 0; i != eventCount; ++i)
        if (events[i].frame > from && events[i].frame <= to) NotifyObservers(events[i]);
}

void __cdecl AnimationModifier::ProcessEvents(unsigned long from, unsigned long to, int loops)
{
    const unsigned long first = GetFirstFrame(), last = GetFinalFrame();
    if (!loops) return ProcessEvents(from, to);
    do {
        ProcessEvents(from, last);
        if (!(flags & Loop)) break;
        SendLoopCompletionEvent();
        ProcessEvents(first, to);
        from = to;
    } while (--loops);
}

}  // namespace Jet
