#pragma once

#include <jet/InputSystem.h>
#include <jet/Render3DCoreBones.h>

namespace Jet {

class AnimationModifier;
class AnimationResource;
class Animator;
class ResourceDatabase;

class AnimationEvent {
public:
    AnimationEvent();
    AnimationEvent(const PString& name, unsigned long type, unsigned long frame, AnimationModifier* modifier);
    AnimationEvent(const AnimationEvent& other);
    AnimationEvent& __cdecl operator=(const AnimationEvent& other);
    ~AnimationEvent();
    const PString& __cdecl GetName() const;
    unsigned long __cdecl GetType() const;
    unsigned long __cdecl GetFrame() const;
    const AnimationModifier* __cdecl GetAnimationModifier() const;
    void __cdecl SetName(const PString& value);
    void __cdecl SetType(unsigned long value);
    void __cdecl SetFrame(unsigned long value);
    void __cdecl SetAnimationModifier(AnimationModifier* value);
    JET_HEAP_ARRAYS

private:
    friend class AnimationModifier;
    friend class AnimationModifierLoader;
    PString name;
    unsigned long type, frame;
    AnimationModifier* modifier;
};
JET_LAYOUT32(sizeof(AnimationEvent) == 0x10);

class AnimationObserver {
public:
    AnimationObserver();
    AnimationObserver(const AnimationObserver& other);
    AnimationObserver& operator=(const AnimationObserver& other);
    virtual ~AnimationObserver();
    virtual void __cdecl OnAnimationEvent(const AnimationEvent& event) = 0;
    virtual void __cdecl AnimatorDestroyed();
    Animator* __cdecl GetAnimator();
    JET_HEAP_OBJECT
    JET_HEAP_ARRAYS

protected:
    friend class Animator;
    void __cdecl SetAnimator(Animator* value);
    Animator* animator;
};
JET_LAYOUT32(sizeof(AnimationObserver) == 8);

// The entry remains in its chunk until the outermost notification returns. An observer
// may remove itself or another observer from either list while handling the event.
class AnimationObservers {
public:
    AnimationObservers() = default;
    AnimationObservers(const AnimationObservers& other);
    AnimationObservers& operator=(const AnimationObservers& other);
    void Add(AnimationObserver* observer);
    bool Remove(AnimationObserver* observer);
    void Notify(const AnimationEvent& event);
    void Attach(AnimationModifier& animation);
    void Destroyed();

private:
    struct Entry {
        bool live;
        AnimationObserver* observer;
    };
    struct Walk {
        explicit Walk(AnimationObservers& list) : list(list) { ++list.depth; }
        ~Walk();
        AnimationObservers& list;
    };
    unsigned int depth = 0;
    FastDynamicArray<Entry> entries;
};
JET_LAYOUT32(sizeof(AnimationObservers) == 8);

class AnimationModifier : public BoneModifier {
public:
    enum Results {};
    static const ResultTable* const results;
    using Result = ResultClass<&results, Results>;
    enum Flag : unsigned long {
        Loop = 1, Reverse = 2, DistanceSpeed = 0x20, FadeAfterEnd = 0x40,
        SuppressEvents = 0x80, Paused = 0x100, KeepOnCompletion = 0x200
    };
    struct Frame {
        Vector3 position;
        Quaternion orientation;
    };
    class BoneData {
    public:
        BoneData();
        BoneData(const BoneData& other);
        BoneData& operator=(const BoneData& other);
        ~BoneData();
        unsigned int __cdecl GetNumBones() const;
        JET_HEAP_OBJECT

        PString name;
        Frame* frames;
        Vector3* scales;
        float length;
        BoneData* parent;
        FastDynamicArray<BoneData*> children;
    };
    using BoneArray = FastDynamicArray<BoneData*>;

    AnimationModifier(const PString& name, float priority);
    AnimationModifier(const AnimationModifier& other);
    AnimationModifier& operator=(const AnimationModifier& other);
    ~AnimationModifier() override;
    JET_HEAP_ARRAYS

    static AnimationModifier* __cdecl CreateInstance(const ResourceDatabase* db, const PString& name, unsigned long flags);
    AnimationModifier* __cdecl CreateInstance(unsigned long flags) const;
    const AnimationResource* __cdecl GetResource() const;
    Display* __cdecl GetDisplay() const;
    void __cdecl SetDisplay(Display* value);
    const PString& __cdecl GetXRefFileName() const;
    void __cdecl SetXRefFileName(const PString& value);
    unsigned long __cdecl GetUnitType() const;
    float __cdecl GetUnitScale() const;
    float __cdecl GetDefaultSpeed() const;
    float __cdecl GetSpeed() const;
    void __cdecl SetSpeed(float value);
    unsigned long __cdecl GetFlags() const;
    bool __cdecl GetFlag(unsigned long mask) const;
    void __cdecl SetFlags(unsigned long value);
    void __cdecl SetFlag(unsigned long mask, bool value);
    float __cdecl GetTotalTime() const;
    unsigned long __cdecl GetTotalFrames() const;
    float __cdecl GetTotalDistance() const;
    float __cdecl GetCycleTime() const;
    float __cdecl GetProgress() const;
    float __cdecl GetProgressEnd() const;
    void __cdecl SetProgress(float value);
    void __cdecl SetProgressWithEvents(float value);
    void __cdecl SetProgressEnd(float value);
    float __cdecl GetCurrentFrame() const;
    void __cdecl SetCurrentFrame(unsigned long value);
    void __cdecl SetLastFrame(unsigned long value);
    unsigned long __cdecl GetPreviousFrame(unsigned long frame) const;
    unsigned long __cdecl GetNextFrame(unsigned long frame) const;
    unsigned long __cdecl GetFirstFrame() const;
    unsigned long __cdecl GetFinalFrame() const;
    unsigned long __cdecl GetMaxFrame() const;
    bool GetRelativeLocalFrame() const;
    void SetRelativeLocalFrame(bool value);
    bool __cdecl MakeRelativeLocalFrame(const Particle* root);
    BoneArray* __cdecl GetBoneDataArray() const;
    void __cdecl SetBoneDataArray(BoneArray* value);
    const AnimationEvent* __cdecl GetEventArray() const;
    unsigned long __cdecl GetEventNum() const;
    void __cdecl SetEventArray(AnimationEvent* value, unsigned long count);
    void __cdecl CopyEventArray(const AnimationEvent* value, unsigned long count);
    void __cdecl AddEvent(const AnimationEvent& event);
    void __cdecl DeleteEvent(int index);
    void __cdecl ModifyEvent(int index, const AnimationEvent& event);
    void __cdecl AddObserver(AnimationObserver* observer);
    Result __cdecl RemoveObserver(AnimationObserver* observer);

    Modifier::Result __cdecl Update(float dt) override;
    void __cdecl EnumerateBones(DynamicArray<PString>& names) const override;
    float __cdecl GetInfluence(const PString&) const override;
    float __cdecl GetInfluenceLimit(const PString&) const override;
    float __cdecl GetInfluenceInTime(const PString&) const override;
    float __cdecl GetInfluenceOutTime(const PString&) const override;
    void __cdecl SetInfluence(const PString&, float value) override;
    void __cdecl SetInfluenceLimit(const PString&, float value) override;
    void __cdecl SetInfluenceInTime(const PString&, float value) override;
    void __cdecl SetInfluenceOutTime(const PString&, float value) override;
    void __cdecl UpdateBone(const PString& name, Particle* bone, float dt, bool visible, float weight) override;
    virtual unsigned int __cdecl GetMemorySize() const;

protected:
    friend class AnimationModifierLoader;
    friend class Animator;
    static const ResultTable resultsTable[];
    void __cdecl SetUnitType(unsigned long value);
    void __cdecl SetDefaultSpeed(float value);
    void __cdecl SetTotalFrames(unsigned long value);
    void __cdecl SetTotalDistance(float value);
    void __cdecl SetTotalTime(float value);
    void __cdecl UpdateFromFrame();
    void __cdecl UpdateInfluence();
    void __cdecl AddBoneToList(DynamicArray<PString>& names, const BoneData* bone) const;
    void __cdecl DumpBone(const BoneData* bone, unsigned long depth) const;
    void __cdecl DumpBones() const;
    void __cdecl Interpolate(const Quaternion& a, const Quaternion& b, Quaternion& out, float t);
    void __cdecl MakeFramesRelative();
    void __cdecl NotifyObservers(AnimationEvent& event);
    void __cdecl ProcessEvents(unsigned long from, unsigned long to);
    void __cdecl ProcessEvents(unsigned long from, unsigned long to, int loops);
    void __cdecl SendCompletionEvent();
    void __cdecl SendLoopCompletionEvent();

private:
    void CopyState(const AnimationModifier& other);
    void Seek(float value);
    unsigned long EndFrame() const;
    BoneData* FindBone(const PString& name) const;
    friend double __cdecl AnimationSpeed(const AnimationModifier* self);
    friend double __cdecl AnimationCycleTime(const AnimationModifier* self);

    Display* display;                     // +20
    BoneArray* bones;
    AnimationObservers observers;
    AnimationEvent* events;              // +30
    unsigned long eventCount, flags;
    float influence, influenceLimit, influenceInTime, influenceOutTime;
    float progress, progressEnd;         // +4c
    bool playing;
    float elapsed, speed;
    unsigned long previousFrame, fromFrame, toFrame;
    float fraction;
    unsigned long totalFrames;           // +70
    float totalTime, totalDistance, defaultSpeed;
    unsigned long unitType;              // not initialized by the name/priority constructor
    unsigned char sharedBones : 1;
    unsigned char reachedLimit : 1;
    unsigned char relativeLocalFrame : 1;
    AutoReference<const AnimationResource> resource;
    PString xRefFileName;
};
JET_LAYOUT32(sizeof(AnimationModifier::Frame) == 0x1c);
JET_LAYOUT32(sizeof(AnimationModifier::BoneData) == 0x18);
JET_LAYOUT32(sizeof(AnimationModifier) == 0x90);

}  // namespace Jet
