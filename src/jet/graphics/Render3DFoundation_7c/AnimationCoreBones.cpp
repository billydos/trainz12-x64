#include "AnimationCore.h"
#include "ParticleBone.h"

#include "../../core/KernelStandard_7c/Crt80.h"
#include "../../core/KernelStandard_7c/X87.h"
#include <jet/RenderSystem.h>
#include <cmath>

namespace Jet {
namespace {

Profile::Info boneInfo = {"AnimationModifier::UpdateBone",
    "C:/src/trainz/candidate/ts12_sp1/Jet/Src/Jet/Render3DFoundation/AnimationModifier.cpp",
    0, 0, -1, 0x80000000, 0, 0};

// Same x87 weights as KernelStandard's Quaternion::Slerp, but the dot product
// and the coincident-quaternion path in AnimationModifier are different.
void SlerpWeights(float dot, float t, float& a, float& b)
{
#if defined(_M_IX86)
    static void* const acos80 = Crt80::Proc("_CIacos");
    const double angle = acos80 ? 0.0 : std::acos(static_cast<double>(dot));
    float left, right;
    __asm {
        mov eax, acos80
        test eax, eax
        jz use_angle
        fld dot
        call eax
        jmp have_angle
    use_angle:
        fld angle
    have_angle:
        fld st(0)
        fsin
        fld1
        fdivrp st(1), st
        fld1
        fsub t
        fmul st, st(2)
        fsin
        fmul st, st(1)
        fstp left
        fxch st(1)
        fmul t
        fsin
        fmulp st(1), st
        fstp right
    }
    a = left;
    b = right;
#else
    const double angle = std::acos(static_cast<double>(dot));
    const double reciprocal = 1.0 / std::sin(angle);
    a = static_cast<float>(std::sin((1.0 - t) * angle) * reciprocal);
    b = static_cast<float>(std::sin(t * angle) * reciprocal);
#endif
}

void MakeRelative(AnimationModifier::Frame& frame, const AnimationModifier::Frame& parent)
{
    const auto& p = parent.orientation;
    const Quaternion q{-p.x, -p.y, -p.z, p.w};
    frame.orientation = MultiplyFrameOrientation(q, frame.orientation);
    const Vector3 v{frame.position.x - parent.position.x, frame.position.y - parent.position.y,
                    frame.position.z - parent.position.z};
    const float x = 2 * q.x, y = 2 * q.y, z = 2 * q.z;
    frame.position = {(1 - (y*q.y + z*q.z))*v.x + (q.w*y + q.x*z)*v.z + (q.x*y - q.w*z)*v.y,
                      (1 - (x*q.x + z*q.z))*v.y + (q.y*z - q.w*x)*v.z + (q.w*z + q.x*y)*v.x,
                      (1 - (x*q.x + y*q.y))*v.z + (q.w*x + q.y*z)*v.y + (q.x*z - q.w*y)*v.x};
}

Vector3 Sample(const Vector3& a, const Vector3& b, float t)
{
    return {b.x * t + a.x * (1 - t), b.y * t + a.y * (1 - t), b.z * t + a.z * (1 - t)};
}

Vector3 Blend(const Vector3& current, const Vector3& target, float weight)
{
    if (!(weight < 1)) return target;
    return {(target.x - current.x) * weight + current.x, (target.y - current.y) * weight + current.y,
            (target.z - current.z) * weight + current.z};
}

}  // namespace

AnimationModifier::BoneData::BoneData() : frames(nullptr), scales(nullptr), length(0), parent(nullptr) {}
AnimationModifier::BoneData::BoneData(const BoneData& other)
    : name(other.name), frames(other.frames), scales(other.scales), parent(other.parent)
{
    X87Copy(length, other.length);
    children.AppendChunks(other.children);
}
AnimationModifier::BoneData& AnimationModifier::BoneData::operator=(const BoneData& other)
{
    if (name.node) PString::Cache()->Destroy(name.node);
    ::new (&name) PString(other.name);
    frames = other.frames;
    scales = other.scales;
    X87Copy(length, other.length);
    parent = other.parent;
    children.RemoveAll();
    children.AppendChunks(other.children);
    return *this;
}
AnimationModifier::BoneData::~BoneData()
{
    if (frames) Alloc::Delete(frames);
    frames = nullptr;
    if (scales) Alloc::Delete(scales);
    scales = nullptr;
}
unsigned int __cdecl AnimationModifier::BoneData::GetNumBones() const
{
    unsigned int count = 1;
    for (auto it = children.First(); it != children.End(); ++it) count += (*it)->GetNumBones();
    return count;
}

AnimationModifier::BoneArray* __cdecl AnimationModifier::GetBoneDataArray() const { return bones; }
void __cdecl AnimationModifier::SetBoneDataArray(BoneArray* value)
{
    if (!sharedBones && bones) {
        while (bones->head) delete bones->Pop();
        bones->~BoneArray();
        Alloc::Delete(bones);
    }
    bones = value;
}

unsigned int __cdecl AnimationModifier::GetMemorySize() const
{
    const auto count = bones->Count();
    const auto stride = sizeof(Frame) + (count && (*bones->First())->scales ? sizeof(Vector3) : 0);
    return static_cast<unsigned int>(sizeof(*this) + eventCount * sizeof(AnimationEvent)
                                     + count * (sizeof(BoneData) + totalFrames * stride));
}

AnimationModifier::BoneData* AnimationModifier::FindBone(const PString& name) const
{
    for (auto it = bones->First(); it != bones->End(); ++it)
        if ((*it)->name == name) return *it;
    return nullptr;
}
void __cdecl AnimationModifier::EnumerateBones(DynamicArray<PString>& names) const
{
    if (bones && bones->head) AddBoneToList(names, rootBone.node ? FindBone(rootBone) : *bones->First());
}
void __cdecl AnimationModifier::AddBoneToList(DynamicArray<PString>& names, const BoneData* bone) const
{
    if (!bone) return;
    names.Add(bone->name);
    for (auto it = bone->children.First(); it != bone->children.End(); ++it) AddBoneToList(names, *it);
}
void __cdecl AnimationModifier::DumpBone(const BoneData* bone, unsigned long depth) const
{
    for (auto it = bone->children.First(); it != bone->children.End(); ++it) DumpBone(*it, depth + 1);
}
void __cdecl AnimationModifier::DumpBones() const {}  // 0x21cf0: RET in the release build

void __cdecl AnimationModifier::MakeFramesRelative()
{
    if (!bones || !bones->head || !totalFrames) return;
    // Children precede their parents so the reference frame is still absolute.
    for (auto* chunk = bones->head->prev;; chunk = chunk->prev) {
        for (auto i = chunk->count; i; --i) {
            BoneData* bone = chunk->data[i - 1];
            if (!bone->parent) continue;
            for (unsigned long j = 0; j < totalFrames; ++j)
                MakeRelative(bone->frames[j], bone->parent->frames[j]);
        }
        if (chunk == bones->head) break;
    }
}

bool AnimationModifier::GetRelativeLocalFrame() const { return relativeLocalFrame != 0; }
void AnimationModifier::SetRelativeLocalFrame(bool value) { relativeLocalFrame = value; }

bool __cdecl AnimationModifier::MakeRelativeLocalFrame(const Particle* root)
{
    if (relativeLocalFrame) return false;
    for (auto* p = root; p;) {
        if (p->GetID() == 23) {
            const PString& name = p->GetName();
            if (name.Length() >= 2 && name.Text()[0] == 'b' && name.Text()[1] == '.') {
                if (auto* bone = FindBone(name)) {
                    const auto* particle = static_cast<const ParticleBone*>(p);
                    const float distance = particle->GetFrameDistance();
                    if (distance > 0.0001f) bone->length = 1 / distance;
                    const Frame parent{particle->GetFramePosition(), particle->GetFrameOrientation()};
                    for (unsigned long i = 0; i < totalFrames; ++i) MakeRelative(bone->frames[i], parent);
                }
            }
        }
        if (p->_head) {
            p = p->_head;
        } else {
            while (!p->_next && p->_parent && p->_parent != root && p->_parent->_next != root) p = p->_parent;
            p = p->_next;
        }
        if (p == root) break;
    }
    relativeLocalFrame = true;
    return true;
}

void __cdecl AnimationModifier::Interpolate(const Quaternion& a, const Quaternion& b, Quaternion& out, float t)
{
    Quaternion q = b;
    float dot = ((b.x * a.x + a.y * b.y) + b.w * a.w) + a.z * b.z;
    if (dot < 0) {
        dot = -dot;
        q = {-b.x, -b.y, -b.z, -b.w};
    }
    float left = 1 - t, right = t;
    if (1 - dot > 0.001f) SlerpWeights(dot, t, left, right);
    out = {a.x * left + right * q.x, a.y * left + right * q.y,
           a.z * left + right * q.z, right * q.w + left * a.w};
}

void __cdecl AnimationModifier::UpdateBone(const PString& name, Particle* bone, float, bool visible, float weight)
{
    Profile profile(&boneInfo);
    if (!visible || !bones) return;
    if (display && bone->GetLastCulledFrame() < display->GetCurrentFrame() - 1) return;
    BoneData* track = FindBone(name);
    if (!track) return;
    const bool root = (*bones->First())->name == name;
    const Frame& a = track->frames[fromFrame];
    const Frame& b = track->frames[toFrame];
    auto* particle = bone->GetID() == 23 ? static_cast<ParticleBone*>(bone) : nullptr;
    if (particle && (track->scales || !particle->IsScaleIdentity())) {
        const Vector3 scale = track->scales ? Sample(track->scales[fromFrame], track->scales[toFrame], fraction)
                                             : Vector3(1, 1, 1);
        particle->SetGeometryScale(Blend(particle->GetGeometryScale(), scale, weight));
    }
    const bool local = particle && relativeLocalFrame;
    if (!(root && (flags & 0x10))) {
        Quaternion rotation;
        Interpolate(a.orientation, b.orientation, rotation, fraction);
        if (local) particle->ConvertToParent(rotation);
        if (weight < 1) Interpolate(bone->GetOrientation(), rotation, rotation, weight);
        bone->SetOrientation(rotation);
    }
    Vector3 position = Sample(a.position, b.position, fraction);
    if (local) {
        if (track->length > 0) {
            const float scale = track->length * particle->GetFrameDistance();
            position = {scale * position.x, scale * position.y, scale * position.z};
        }
        particle->ConvertToParent(position);
    }
    const Vector3& current = bone->GetPosition();
    position = Blend(current, position, weight);
    if (root && (flags & 4)) {
        position.x = current.x;
        position.y = current.y;
    }
    if (root && (flags & 8)) position.z = current.z;
    if (current.x != position.x || current.y != position.y || current.z != position.z) bone->SetPosition(position);
}

}  // namespace Jet
