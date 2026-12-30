#pragma once

#include "AnimationCore.h"

namespace Jet {

class Animator {
public:
    enum Results { NoSkeleton = 2, NotFound = 3, ObserverNotFound = 4 };
    static const ResultTable* const results;
    using Result = ResultClass<&results, Results>;

    Animator(Display* display, const ResourceDatabase* db, SkeletonModifier* skeleton);
    Animator(const Animator& other);
    Animator& operator=(const Animator& other);
    virtual ~Animator();
    JET_HEAP_OBJECT
    JET_HEAP_ARRAYS

    const ResourceDatabase* __cdecl GetResourceDatabase();
    void __cdecl SetResourceDatabase(const ResourceDatabase* value);
    SkeletonModifier* __cdecl GetSkeletonModifier();
    Result __cdecl GetSpeed(const PString& name, float& value) const;
    Result __cdecl SetSpeed(const PString& name, float value);
    Result __cdecl SetSpeedAll(unsigned long allowed, float value);
    Result __cdecl GetFlag(const PString& name, unsigned long mask, bool& value) const;
    Result __cdecl GetFlags(const PString& name, unsigned long& value) const;
    Result __cdecl SetFlag(const PString& name, unsigned long mask, bool value);
    Result __cdecl SetFlags(const PString& name, unsigned long value);
    Result __cdecl GetProgress(float& value, const PString& name) const;
    Result __cdecl GetAnimation(AnimationModifier** out, const PString& name);
    Result __cdecl GetPrimaryAnimation(AnimationModifier** out);
    void GetAnimations(DynamicArray<PString>& names);
    Result __cdecl Add(AnimationModifier** out, const PString& name, unsigned long flags, float speed,
                       float start, float end, float inTime, float outTime, float limit);
    Result __cdecl Add(AnimationModifier** out, const PString& name, unsigned long flags, float speed,
                       int first, int last, float inTime, float outTime, float limit);
    Result __cdecl Add(AnimationModifier** out, const PString& name, const PString& root, unsigned long flags,
                       float speed, float start, float end, float inTime, float outTime, float limit);
    Result __cdecl Add(AnimationModifier** out, const PString& name, const PString& root, unsigned long flags,
                       float speed, int first, int last, float inTime, float outTime, float limit);
    Result __cdecl Remove(const PString& name);
    Result __cdecl Remove(const AnimationModifier* animation);
    void __cdecl RemoveAll();

protected:
    virtual Result Add(AnimationModifier** out, const PString& name, const PString& root, unsigned long flags,
                       float speed, float start, float end, int first, int last, bool byFrame,
                       float inTime, float outTime, float limit);
public:
    virtual void __cdecl AddObserver(AnimationObserver* observer);
    virtual Result __cdecl RemoveObserver(AnimationObserver* observer);

protected:
    static const ResultTable resultsTable[];
    AnimationModifier* __cdecl CreateAnimation(const PString& name, unsigned long flags);
    Result Attach(AnimationModifier* animation, AnimationModifier** out, const PString& root, float speed,
                  float start, float end, int first, int last, bool byFrame, float inTime, float outTime, float limit);
    Display* display;
    const ResourceDatabase* db;
    SkeletonModifier* skeleton;
    AnimationObserver* maintenance;
    AnimationObservers observers;
    FastDynamicArray<AnimationModifier*> animations;

private:
    AnimationModifier* Find(const PString& name) const;
};
JET_LAYOUT32(sizeof(Animator) == 0x20);

class AnimatorChannels : public Animator {
public:
    AnimatorChannels(Display* display, const ResourceDatabase* db, SkeletonModifier* skeleton);
    AnimatorChannels(const AnimatorChannels& other);
    AnimatorChannels& operator=(const AnimatorChannels& other);
    ~AnimatorChannels() override;
    void SetActiveChannel(float channel, float influence);
    float GetActiveChannel();
    float GetActiveChannelInfluence();
    void DestroyChannelAnimations(float channel);
    using Animator::Add;

protected:
    Result Add(AnimationModifier** out, const PString& name, const PString& root, unsigned long flags,
               float speed, float start, float end, int first, int last, bool byFrame,
               float inTime, float outTime, float limit) override;

private:
    float channel, channelInfluence;
};
JET_LAYOUT32(sizeof(AnimatorChannels) == 0x28);

}  // namespace Jet
