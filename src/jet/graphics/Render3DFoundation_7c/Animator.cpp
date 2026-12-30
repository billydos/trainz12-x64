#include "Animator.h"

#include "../../core/KernelStandard_7c/X87.h"

class AnimationMaintenanceObserver : public Jet::AnimationObserver {
    void __cdecl OnAnimationEvent(const Jet::AnimationEvent& event) override
    {
        if (animator && event.GetType() == 9) animator->Remove(event.GetAnimationModifier());
    }
};

namespace Jet {

struct ResultTable {
    const char* name;
    const char* desc;
};

const ResultTable Animator::resultsTable[] = {
    {"RES_UNKNOWN", "Unknown animator error"},
    {"RES_NO_SKELETON", "Skeleton not found"},
    {"RES_ANIM_NOT_FOUND", "Animation not found"},
    {"RES_ANIM_OBSERVER_NOT_FOUND", "Animation observer not found"},
    {}
};
const ResultTable* const Animator::results = resultsTable;
const ResultTable AnimationModifier::resultsTable[] = {
    {"RES_UNKNOWN", "Unknown animator error"},
    {"RES_ANIM_OBSERVER_NOT_FOUND", "Animation observer not found"},
    {}
};
const ResultTable* const AnimationModifier::results = resultsTable;

AnimationObserver::AnimationObserver() : animator(nullptr) {}
AnimationObserver::AnimationObserver(const AnimationObserver&) = default;
AnimationObserver& AnimationObserver::operator=(const AnimationObserver&) = default;
AnimationObserver::~AnimationObserver()
{
    if (animator) animator->RemoveObserver(this);
}
void __cdecl AnimationObserver::AnimatorDestroyed() { animator = nullptr; }
void __cdecl AnimationObserver::SetAnimator(Animator* value) { animator = value; }
Animator* __cdecl AnimationObserver::GetAnimator() { return animator; }

AnimationObservers::AnimationObservers(const AnimationObservers& other) : depth(other.depth)
{
    entries.AppendChunks(other.entries);
}

AnimationObservers& AnimationObservers::operator=(const AnimationObservers& other)
{
    depth = other.depth;
    entries.RemoveAll();
    entries.AppendChunks(other.entries);
    return *this;
}

AnimationObservers::Walk::~Walk()
{
    if (--list.depth) return;
    auto& entries = list.entries;
    for (auto it = entries.First(); it != entries.End();) {
        if ((*it).live) ++it;
        else it = entries.Remove(it);
    }
}

void AnimationObservers::Add(AnimationObserver* observer)
{
    for (auto it = entries.First(); it != entries.End(); ++it)
        if ((*it).live && (*it).observer == observer) return;
    entries.Add({true, observer});
}

bool AnimationObservers::Remove(AnimationObserver* observer)
{
    for (auto it = entries.First(); it != entries.End(); ++it) {
        if (!(*it).live || (*it).observer != observer) continue;
        if (depth) (*it).live = false;
        else entries.Remove(it);
        return true;
    }
    return false;
}

void AnimationObservers::Notify(const AnimationEvent& event)
{
    Walk walk(*this);
    // Last registered first, so completion reaches the maintenance observer last.
    if (!entries.head) return;
    for (auto* chunk = entries.head->prev;; chunk = chunk->prev) {
        for (auto index = chunk->count; index; --index) {
            Entry& entry = chunk->data[index - 1];
            if (entry.live) entry.observer->OnAnimationEvent(event);
        }
        if (chunk == entries.head) break;
    }
}

void AnimationObservers::Attach(AnimationModifier& animation)
{
    Walk walk(*this);
    for (auto it = entries.First(); it != entries.End(); ++it)
        if ((*it).live) animation.AddObserver((*it).observer);
}

void AnimationObservers::Destroyed()
{
    Walk walk(*this);
    for (auto it = entries.First(); it != entries.End(); ++it)
        if ((*it).live) (*it).observer->AnimatorDestroyed();
}

Animator::Animator(Display* display, const ResourceDatabase* db, SkeletonModifier* skeleton)
    : display(display), db(db), skeleton(skeleton), maintenance(new AnimationMaintenanceObserver)
{
    AddObserver(maintenance);
}

// Like the original these copies share the observer and modifier pointers, not the array chunks.
Animator::Animator(const Animator& other)
    : display(other.display), db(other.db), skeleton(other.skeleton), maintenance(other.maintenance),
      observers(other.observers)
{
    animations.AppendChunks(other.animations);
}

Animator& Animator::operator=(const Animator& other)
{
    display = other.display;
    db = other.db;
    skeleton = other.skeleton;
    maintenance = other.maintenance;
    observers = other.observers;
    animations.RemoveAll();
    animations.AppendChunks(other.animations);
    return *this;
}

Animator::~Animator()
{
    maintenance->SetAnimator(nullptr);
    RemoveObserver(maintenance);
    delete maintenance;
    observers.Destroyed();
    for (auto it = animations.First(); it != animations.End(); ++it) {
        skeleton->Remove(*it);
        delete *it;
    }
}

const ResourceDatabase* __cdecl Animator::GetResourceDatabase() { return db; }
void __cdecl Animator::SetResourceDatabase(const ResourceDatabase* value) { db = value; }
SkeletonModifier* __cdecl Animator::GetSkeletonModifier() { return skeleton; }

// Lookups prefer the newest matching channel. Removal by name scans oldest first.
template<class Match>
static AnimationModifier* Latest(const FastDynamicArray<AnimationModifier*>& animations, Match match)
{
    if (!animations.head) return nullptr;
    for (auto* chunk = animations.head->prev;; chunk = chunk->prev) {
        for (auto i = chunk->count; i; --i) {
            auto* animation = chunk->data[i - 1];
            if (match(animation)) return animation;
        }
        if (chunk == animations.head) return nullptr;
    }
}

AnimationModifier* Animator::Find(const PString& name) const
{
    return Latest(animations, [&](AnimationModifier* a) { return a->GetName() == name; });
}

Animator::Result __cdecl Animator::GetSpeed(const PString& name, float& value) const
{
    auto* a = Find(name);
    if (!a) return NotFound;
    // Unlike the modifier's x87 accessor, this inlined path uses single precision.
    value = a->speed;
    if (a->GetFlag(AnimationModifier::DistanceSpeed)) {
        if (a->totalTime < 0x1p-23f) {
            value = 1;
            return 0;
        }
        value = (a->totalDistance / a->totalTime) * a->speed;
    }
    if (a->speed < 0) value = -value;
    return 0;
}

Animator::Result __cdecl Animator::SetSpeed(const PString& name, float value)
{
    auto* a = Find(name);
    if (!a) return NotFound;
    a->SetSpeed(value);
    return 0;
}

Animator::Result __cdecl Animator::SetSpeedAll(unsigned long allowed, float value)
{
    for (auto it = animations.First(); it != animations.End(); ++it)
        if (!((*it)->GetFlags() & ~allowed)) (*it)->SetSpeed(value);
    return NotFound;  // 0xb7bb: even when some animations changed
}

Animator::Result __cdecl Animator::GetFlag(const PString& name, unsigned long mask, bool& value) const
{
    auto* a = Find(name);
    if (!a) return NotFound;
    value = a->GetFlag(mask);
    return 0;
}

Animator::Result __cdecl Animator::GetFlags(const PString& name, unsigned long& value) const
{
    auto* a = Find(name);
    if (!a) return NotFound;
    value = a->GetFlags();
    return 0;
}

Animator::Result __cdecl Animator::SetFlag(const PString& name, unsigned long mask, bool value)
{
    auto* a = Find(name);
    if (!a) return NotFound;
    a->SetFlag(mask, value);
    return 0;
}

Animator::Result __cdecl Animator::SetFlags(const PString& name, unsigned long value)
{
    auto* a = Find(name);
    if (!a) return NotFound;
    a->SetFlags(value);
    return 0;
}

Animator::Result __cdecl Animator::GetProgress(float& value, const PString& name) const
{
    auto* a = Find(name);
    if (!a) return NotFound;
    value = a->GetProgress();
    return 0;
}

Animator::Result __cdecl Animator::GetAnimation(AnimationModifier** out, const PString& name)
{
    auto* a = Find(name);
    if (!a) return NotFound;
    *out = a;
    return 0;
}

Animator::Result __cdecl Animator::GetPrimaryAnimation(AnimationModifier** out)
{
    if (!skeleton) return NoSkeleton;
    const PString root = skeleton->GetRootBone();
    auto* a = Latest(animations, [&](AnimationModifier* candidate) { return candidate->GetRootBone() == root; });
    if (!a) return NotFound;
    *out = a;
    return 0;
}

void Animator::GetAnimations(DynamicArray<PString>& names)
{
    names.RemoveAll();
    for (auto it = animations.First(); it != animations.End(); ++it) names.Add((*it)->GetName());
}

AnimationModifier* __cdecl Animator::CreateAnimation(const PString& name, unsigned long flags)
{
    return AnimationModifier::CreateInstance(db, name, flags);
}

Animator::Result __cdecl Animator::Add(AnimationModifier** out, const PString& name, unsigned long flags, float speed,
                                       float start, float end, float inTime, float outTime, float limit)
{
    return Add(out, name, PString(), flags, speed, start, end, 0, 0, false, inTime, outTime, limit);
}

Animator::Result __cdecl Animator::Add(AnimationModifier** out, const PString& name, unsigned long flags, float speed,
                                       int first, int last, float inTime, float outTime, float limit)
{
    return Add(out, name, PString(), flags, speed, 0, 1, first, last, true, inTime, outTime, limit);
}

Animator::Result __cdecl Animator::Add(AnimationModifier** out, const PString& name, const PString& root,
                                       unsigned long flags, float speed, float start, float end,
                                       float inTime, float outTime, float limit)
{
    return Add(out, name, root, flags, speed, start, end, 0, 0, false, inTime, outTime, limit);
}

Animator::Result __cdecl Animator::Add(AnimationModifier** out, const PString& name, const PString& root,
                                       unsigned long flags, float speed, int first, int last,
                                       float inTime, float outTime, float limit)
{
    return Add(out, name, root, flags, speed, 0, 1, first, last, true, inTime, outTime, limit);
}

Animator::Result Animator::Add(AnimationModifier** out, const PString& name, const PString& root, unsigned long flags,
                               float speed, float start, float end, int first, int last, bool byFrame,
                               float inTime, float outTime, float limit)
{
    auto* a = CreateAnimation(name, flags);
    if (!a) return NotFound;
    return Attach(a, out, root, speed, start, end, first, last, byFrame, inTime, outTime, limit);
}

Animator::Result Animator::Attach(AnimationModifier* a, AnimationModifier** out, const PString& root, float speed,
                                  float start, float end, int first, int last, bool byFrame,
                                  float inTime, float outTime, float limit)
{
    a->SetInfluenceLimit(root, limit);
    a->SetInfluenceInTime(root, inTime);
    a->SetInfluenceOutTime(root, outTime);
    a->SetRootBone(root);
    if (byFrame) {
        a->SetCurrentFrame(first);
        a->SetLastFrame(last);
    } else {
        if (a->GetFlag(AnimationModifier::Reverse) && end >= start) {
            start = 1;
            end = 0;
        } else if (start >= end) {
            start = 0;
            end = 1;
        }
        a->SetProgress(start);
        a->SetProgressEnd(end);
    }
    a->SetSpeed(speed);
    skeleton->Add(a);
    observers.Attach(*a);
    animations.Add(a);
    if (out) *out = a;
    return 0;
}

Animator::Result __cdecl Animator::Remove(const PString& name)
{
    for (auto it = animations.First(); it != animations.End(); ++it) {
        if ((*it)->GetName() != name) continue;
        (*it)->SetComplete(true);
        animations.Remove(it);
        return 0;
    }
    return NotFound;
}

Animator::Result __cdecl Animator::Remove(const AnimationModifier* animation)
{
    for (auto it = animations.First(); it != animations.End(); ++it) {
        if (*it != animation) continue;
        (*it)->SetComplete(true);
        animations.Remove(it);
        return 0;
    }
    return NotFound;
}

void __cdecl Animator::RemoveAll()
{
    while (animations.head) animations.Pop()->SetComplete(true);
}

void __cdecl Animator::AddObserver(AnimationObserver* observer)
{
    observer->SetAnimator(this);
    observers.Add(observer);
    for (auto it = animations.First(); it != animations.End(); ++it) (*it)->AddObserver(observer);
}

Animator::Result __cdecl Animator::RemoveObserver(AnimationObserver* observer)
{
    for (auto it = animations.First(); it != animations.End(); ++it) (*it)->RemoveObserver(observer);
    if (!observers.Remove(observer)) return ObserverNotFound;
    observer->SetAnimator(nullptr);
    return 0;
}

AnimatorChannels::AnimatorChannels(Display* display, const ResourceDatabase* db, SkeletonModifier* skeleton)
    : Animator(display, db, skeleton), channel(1), channelInfluence(1) {}
AnimatorChannels::AnimatorChannels(const AnimatorChannels& other) : Animator(other)
{
    X87Copy(channel, other.channel);
    X87Copy(channelInfluence, other.channelInfluence);
}
AnimatorChannels& AnimatorChannels::operator=(const AnimatorChannels& other)
{
    Animator::operator=(other);
    X87Copy(channel, other.channel);
    X87Copy(channelInfluence, other.channelInfluence);
    return *this;
}
AnimatorChannels::~AnimatorChannels() = default;
void AnimatorChannels::SetActiveChannel(float value, float influence)
{
    channel = value;
    channelInfluence = influence;
}
float AnimatorChannels::GetActiveChannel() { return channel; }
float AnimatorChannels::GetActiveChannelInfluence() { return channelInfluence; }
void AnimatorChannels::DestroyChannelAnimations(float value)
{
    for (auto it = animations.First(); it != animations.End(); ++it)
        if ((*it)->GetPriority() == value) (*it)->SetComplete(true);
}
Animator::Result AnimatorChannels::Add(AnimationModifier** out, const PString& name, const PString& root,
                                       unsigned long flags, float speed, float start, float end, int first,
                                       int last, bool byFrame, float inTime, float outTime, float limit)
{
    auto* a = CreateAnimation(name, flags);
    if (!a) return NotFound;
    a->SetPriority(channel);
    return Attach(a, out, root, speed, start, end, first, last, byFrame, inTime, outTime, channelInfluence * limit);
}

}  // namespace Jet
