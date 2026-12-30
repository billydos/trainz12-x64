#pragma once

#include "AnimationCore.h"
#include <jet/Resource.h>

namespace Jet {

class ConfigData;
class GeometryConfigData;

class AnimationModifierLoader {
    using Bone = AnimationModifier::BoneData;
    using Bones = FastDynamicArray<Bone*>;

public:
    enum Results { Success, Unknown, OpenFailed, BadChunk, BadVersion, BadTiming, BadSkeleton };
    static const ResultTable* const results;
    using Result = ResultClass<&results, Results>;

    AnimationModifierLoader();
    AnimationModifierLoader& operator=(const AnimationModifierLoader&);
    AnimationModifier* __cdecl Load(const PString& name, const PString& base, float* version);
    Result __cdecl Load(const PString& name, MemoryFile&, AnimationModifier*&, float* version);
    Result __cdecl Save(const AnimationModifier*, const PString& name) const;
    Result __cdecl Save(const AnimationModifier*, const PString& name, const AnimationEvent*, unsigned long) const;
    AnimationModifier* __cdecl LoadConfigData(const char*, const PString&, float*, bool);
    AnimationModifier* __cdecl LoadConfigData(const ConfigData&, const char*, float*, bool);
    AnimationModifier* __cdecl LoadConfigData(GeometryConfigData&, float*);

protected:
    static const ResultTable resultsTable[];
    Result ReadIndexedFrame(MemoryFile&, Bones*, unsigned long format, unsigned long frameCount);
    void __cdecl LoadBones(GeometryConfigData&, Bones*, Bone*, int, unsigned long);
    Result __cdecl ReadInfoChunk(MemoryFile&, AnimationModifier*, unsigned long&);
    Result __cdecl ReadEventChunk(MemoryFile&, AnimationModifier*);
    Result __cdecl ReadSkeletonChunk(MemoryFile&, AnimationModifier*);
    Result __cdecl ReadBoneChunk(MemoryFile&, Bones*, Bone*, unsigned long);
    Result __cdecl ReadFrameChunk(MemoryFile&, Bones*, unsigned long);
    Result __cdecl ReadFrame(MemoryFile&, Bone*, unsigned long, unsigned long);
    Result __cdecl WriteInfoChunk(File&, const AnimationModifier*, unsigned long&) const;
    Result __cdecl WriteEventChunk(File&, const AnimationModifier*, const AnimationEvent*, unsigned long) const;
    Result __cdecl WriteSkeletonChunk(File&, const AnimationModifier*, unsigned long) const;
    Result __cdecl WriteBoneChunk(File&, const Bone*, unsigned long) const;
    Result __cdecl WriteFrameChunk(File&, const Bones*, unsigned long) const;
    Result __cdecl WriteFrame(File&, const Bone*, unsigned long) const;

private:
    enum Flags { Relative = 1, Scaled = 2, External = 4, Local = 8 };
    float scale = 0;
    Vector3 previous{0, 0, 0};
    float distance = 0;
    unsigned long flags = 0;
};
JET_LAYOUT32(sizeof(AnimationModifierLoader) == 0x18);

class AnimationResource : public Resource {
public:
    AnimationResource(const PString&, const ResourceDatabase*);
    AnimationResource(const AnimationResource&);
    AnimationResource& operator=(const AnimationResource&);
    ~AnimationResource() override;
    JET_HEAP_ARRAYS

    AnimationModifier* __cdecl GetAnim() const;
    float __cdecl GetVersion() const;

protected:
    Result __cdecl Load(const char*) override;
    unsigned int __cdecl CalculateSize() const override;
    unsigned int __cdecl CalculateDataSize() const override;
    AnimationModifier* anim = nullptr;
    float version = 0;
};
JET_LAYOUT32(sizeof(AnimationResource) == 0x64);

class AnimationTxtResource : public AnimationResource {
public:
    AnimationTxtResource(const PString&, const ResourceDatabase*);
    AnimationTxtResource(const AnimationTxtResource&);
    AnimationTxtResource& operator=(const AnimationTxtResource&);
    ~AnimationTxtResource() override;

protected:
    Result __cdecl Load(const char*) override;
};
JET_LAYOUT32(sizeof(AnimationTxtResource) == 0x64);

}  // namespace Jet
