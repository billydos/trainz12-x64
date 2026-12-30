#include "AnimationFiles.h"
#include "GeometryConfigData.h"
#include "MeshData.h"

#include <jet/Config.h>
#include <bit>
#include <cmath>
#include <cstring>
#include <new>

namespace Jet {
namespace {

using MeshIO = MeshFileSupport;

bool ReadTag(MemoryFile& file, const char* expected)
{
    char tag[4];
    return file.Read(tag, 4, 1) && std::memcmp(tag, expected, 4) == 0;
}

bool ReadHeader(MemoryFile& file, const char* tag, unsigned long& version)
{
    if (!ReadTag(file, tag)) return false;
    unsigned long size;
    file.Read(size);
    file.Read(version);
    return true;
}

unsigned long BeginChunk(File& file, const char* tag, unsigned long version)
{
    file.Write(tag, 4, 1);
    const auto mark = MeshIO::MarkSizePos(file);
    file.Write(version);
    return mark;
}

template <class T>
T* FrameStorage(unsigned long count)
{
    return static_cast<T*>(Alloc::New(count > UINT_MAX / sizeof(T) ? UINT_MAX : count * sizeof(T)));
}

void ReadVector(MemoryFile& file, Vector3& v)
{
    file.Read(v.x);
    file.Read(v.y);
    file.Read(v.z);
}

void WriteVector(File& file, const Vector3& v)
{
    file.Write(v.x);
    file.Write(v.y);
    file.Write(v.z);
}

}  // namespace

struct ResultTable {
    const char* name;
    const char* desc;
};

const ResultTable AnimationModifierLoader::resultsTable[] = {
    {"RES_UNKNOWN", "Unknown mesh load error"},
    {"RES_FILE_OPEN_ERROR", "Unable to open file"},
    {"RES_FILE_FORMAT_ERROR", "Unexpected file format"},
    {"RES_FILE_VERSION_ERROR", "Incompatible file version"},
    {"RES_NO_FRAMES", "no frames in binary KIN file"},
    {"RES_BONE_LIST_READ_ERROR", "bad bone list"},
    {nullptr, nullptr},
};
const ResultTable* const AnimationModifierLoader::results = resultsTable;

AnimationModifierLoader::AnimationModifierLoader() = default;
AnimationModifierLoader& AnimationModifierLoader::operator=(const AnimationModifierLoader&) = default;

AnimationModifier* __cdecl AnimationModifierLoader::Load(const PString& name, const PString& base, float* version)
{
    MemoryFile file;
    auto result = base.Text() ? file.Open(base, name.Text(), 0x10, false, 0)
                              : file.Open(name.Text(), 0x10, false, 0);
    if (result.code) return nullptr;
    AnimationModifier* anim;
    Load(name, file, anim, version);
    file.Close();
    return anim;
}

using LoadResult = AnimationModifierLoader::Result;

LoadResult __cdecl AnimationModifierLoader::Load(const PString& name, MemoryFile& file,
                                                AnimationModifier*& anim, float* version)
{
    anim = nullptr;
    if (!ReadTag(file, "JIRF")) return BadChunk;
    unsigned long size;
    file.Read(size);
    if (!ReadTag(file, "ANIM")) return BadChunk;
    anim = new AnimationModifier(name, 0.5f);
    unsigned long format = 0;
    Result result = ReadInfoChunk(file, anim, format);
    if (!result.code) {
        if (version) *version = static_cast<float>(format) * 0.01f;
        result = ReadEventChunk(file, anim);
    }
    if (!result.code) result = ReadSkeletonChunk(file, anim);
    for (unsigned long i = 0; !result.code && i < anim->totalFrames; ++i)
        result = ReadIndexedFrame(file, anim->bones, format, anim->totalFrames);
    if (result.code) {
        delete anim;
        anim = nullptr;
        return result;
    }
    anim->totalDistance = distance;
    if (!(flags & (Relative | Local))) {
        anim->MakeFramesRelative();
        flags |= Relative;
    }
    return Success;
}

LoadResult __cdecl AnimationModifierLoader::ReadInfoChunk(MemoryFile& file, AnimationModifier* anim,
                                                         unsigned long& version)
{
    if (!ReadHeader(file, "INFO", version)) return BadChunk;
    if (version != 102 && version != 101 && version != 100 && version != 1 && version != 20 && version != 50)
        return BadVersion;

    // The animation name comes from the current file, not the embedded name.
    char* embedded = nullptr;
    MeshIO::ReadPaddedString(file, &embedded);
    Alloc::Delete(embedded);
    anim->SetName(PString(File::Path(file.Name()).GetFileName()));
    unsigned long rate = 0;
    file.Read(anim->totalFrames);
    file.Read(rate);
    anim->defaultSpeed = static_cast<float>(rate);
    if (!anim->totalFrames || !rate) return BadTiming;
    anim->unitType = 3;
    anim->totalTime = static_cast<float>(static_cast<double>(anim->totalFrames - 1) / rate);
    float units = 0;
    file.Read(units);
    scale = anim->GetUnitScale() * units;
    if (version >= 102) file.Read(flags);
    else flags = 0;
    if (flags & External) {
        PString xref;
        MeshIO::ReadPaddedString(file, xref);
        anim->SetXRefFileName(xref);
    }
    if (version == 101 || version == 20 || version == 50) flags |= Relative;
    anim->relativeLocalFrame = (flags & Local) != 0;
    return Success;
}

LoadResult __cdecl AnimationModifierLoader::ReadEventChunk(MemoryFile& file, AnimationModifier* anim)
{
    unsigned long version = 0;
    if (!ReadHeader(file, "EVNT", version)) return BadChunk;
    if (version != 100) return BadVersion;
    unsigned long count = 0;
    file.Read(count);
    if (count) {
        auto* events = new AnimationEvent[count];
        for (unsigned long i = 0; i < count; ++i) {
            auto& event = events[i];
            file.Read(event.frame);
            long type = 0;
            file.Read(type);
            event.type = type;
            MeshIO::ReadPaddedString(file, event.name);
            event.modifier = anim;
        }
        anim->SetEventArray(events, count);
    }
    return Success;
}

LoadResult __cdecl AnimationModifierLoader::ReadSkeletonChunk(MemoryFile& file, AnimationModifier* anim)
{
    unsigned long version = 0;
    if (!ReadHeader(file, "SKEL", version)) return BadChunk;
    if (version != 100) return BadVersion;
    auto* bones = ::new (Alloc::New(sizeof(Bones))) Bones;
    if (ReadBoneChunk(file, bones, nullptr, anim->totalFrames).code) {
        while (!bones->IsEmpty()) {
            auto* bone = *bones->First();
            bones->Remove(bones->First());
            delete bone;
        }
        bones->~Bones();
        Alloc::Delete(bones);
        return BadSkeleton;
    }
    anim->SetBoneDataArray(bones);
    return Success;
}

LoadResult __cdecl AnimationModifierLoader::ReadBoneChunk(MemoryFile& file, Bones* bones, Bone* parent,
                                                         unsigned long frameCount)
{
    unsigned long version = 0;
    if (!ReadHeader(file, "BONE", version)) return BadChunk;
    if (version != 100) return BadVersion;
    auto* bone = new Bone;
    MeshIO::ReadPaddedString(file, bone->name);
    bone->parent = parent;
    bone->frames = FrameStorage<AnimationModifier::Frame>(frameCount);
    if (flags & Local) file.Read(bone->length);
    if (flags & Scaled) bone->scales = FrameStorage<Vector3>(frameCount);
    if (parent) parent->children.Add(bone);
    bones->Add(bone);
    unsigned long count = 0;
    file.Read(count);
    for (unsigned long i = 0; i < count; ++i) {
        const Result result = ReadBoneChunk(file, bones, bone, frameCount);
        if (result.code) return result;
    }
    return Success;
}

LoadResult __cdecl AnimationModifierLoader::ReadFrameChunk(MemoryFile& file, Bones* bones, unsigned long format)
{
    return ReadIndexedFrame(file, bones, format, ULONG_MAX);
}

LoadResult AnimationModifierLoader::ReadIndexedFrame(MemoryFile& file, Bones* bones, unsigned long format,
                                                     unsigned long frameCount)
{
    unsigned long version = 0;
    if (!ReadHeader(file, "FRAM", version)) return BadChunk;
    if (version != 101 && (version != 100 || (flags & Scaled))) return BadVersion;
    unsigned long index = 0;
    file.Read(index);
    // The full-file loader knows the allocation bound; reject corrupt indices before writing.
    if (index >= frameCount) return BadChunk;
    auto* root = *bones->First();
    const Result result = ReadFrame(file, root, index, format);
    if (result.code) return result;
    const Vector3& p = root->frames[index].position;
    if (!index) distance = 0;
    else if (p.x != previous.x || p.y != previous.y || p.z != previous.z) {
        const float x = previous.x - p.x, y = previous.y - p.y, z = previous.z - p.z;
        const float square = x*x + y*y + z*z;
        const float seed = std::bit_cast<float>(0x5f3759dfU - (std::bit_cast<unsigned>(square) >> 1));
        distance += (1.5f - square * 0.5f * seed * seed) * seed * square;
    }
    previous = p;
    return Success;
}

LoadResult __cdecl AnimationModifierLoader::ReadFrame(MemoryFile& file, Bone* bone, unsigned long index,
                                                     unsigned long format)
{
    auto& frame = bone->frames[index];
    auto& p = frame.position;
    auto& q = frame.orientation;
    ReadVector(file, p);
    file.Read(q.x);
    file.Read(q.y);
    file.Read(q.z);
    file.Read(q.w);
    if (flags & Scaled) ReadVector(file, bone->scales[index]);
    if (format != 102 && format != 101 && format != 50) {
        p = {p.x * scale, p.y * scale, p.z * scale};
        const float inv = 1.0f / std::sqrt(q.x*q.x + q.y*q.y + q.z*q.z + q.w*q.w);
        q = {-q.x * inv, -q.y * inv, -q.z * inv, q.w * inv};
    }
    for (auto i = bone->children.First(); i != bone->children.End(); ++i) {
        const Result result = ReadFrame(file, *i, index, format);
        if (result.code) return result;
    }
    return Success;
}

LoadResult __cdecl AnimationModifierLoader::Save(const AnimationModifier* anim, const PString& name) const
{
    return Save(anim, name, anim->events, anim->eventCount);
}

LoadResult __cdecl AnimationModifierLoader::Save(const AnimationModifier* anim, const PString& name,
                                                const AnimationEvent* events, unsigned long count) const
{
    File file;
    if (file.Open(name.Text(), 0x101, 0).code) return OpenFailed;
    file.Write("JIRF", 4, 1);
    const auto mark = MeshIO::MarkSizePos(file);
    file.Write("ANIM", 4, 1);
    unsigned long options;
    Result result = WriteInfoChunk(file, anim, options);
    if (!result.code) result = WriteEventChunk(file, anim, events, count);
    if (!result.code) result = WriteSkeletonChunk(file, anim, options);
    for (unsigned long i = 0; !result.code && i < anim->totalFrames; ++i)
        result = WriteFrameChunk(file, anim->bones, i);
    if (!result.code) MeshIO::WriteSizeAtMark(file, mark);
    return result;
}

LoadResult __cdecl AnimationModifierLoader::WriteInfoChunk(File& file, const AnimationModifier* anim,
                                                          unsigned long& options) const
{
    const auto mark = BeginChunk(file, "INFO", 102);
    MeshIO::WritePaddedString(file, File::Path(file.Name()).GetFileName());
    file.Write(anim->totalFrames);
    file.Write(static_cast<unsigned long>(anim->defaultSpeed));
    file.Write(1.0f);
    options = Relative;
    if (anim->bones && !anim->bones->IsEmpty() && (*anim->bones->First())->scales) options |= Scaled;
    if (anim->relativeLocalFrame) options = (options & ~Relative) | Local;
    if (anim->xRefFileName.Length()) options |= External;
    file.Write(options);
    if (options & External) MeshIO::WritePaddedString(file, anim->xRefFileName.Text());
    MeshIO::WriteSizeAtMark(file, mark);
    return Success;
}

LoadResult __cdecl AnimationModifierLoader::WriteEventChunk(File& file, const AnimationModifier*,
                                                           const AnimationEvent* events, unsigned long count) const
{
    const auto mark = BeginChunk(file, "EVNT", 100);
    file.Write(count);
    for (unsigned long i = 0; i < count; ++i) {
        file.Write(events[i].frame);
        file.Write(static_cast<long>(events[i].type));
        MeshIO::WritePaddedString(file, events[i].name.Text());
    }
    MeshIO::WriteSizeAtMark(file, mark);
    return Success;
}

LoadResult __cdecl AnimationModifierLoader::WriteSkeletonChunk(File& file, const AnimationModifier* anim,
                                                              unsigned long options) const
{
    const auto mark = BeginChunk(file, "SKEL", 100);
    Result result = WriteBoneChunk(file, *anim->bones->First(), options);
    if (!result.code) MeshIO::WriteSizeAtMark(file, mark);
    return result;
}

LoadResult __cdecl AnimationModifierLoader::WriteBoneChunk(File& file, const Bone* bone, unsigned long options) const
{
    const auto mark = BeginChunk(file, "BONE", 100);
    MeshIO::WritePaddedString(file, bone->name.Text());
    if (options & Local) file.Write(bone->length);
    file.Write(bone->children.Count());
    for (auto i = bone->children.First(); i != bone->children.End(); ++i) WriteBoneChunk(file, *i, options);
    MeshIO::WriteSizeAtMark(file, mark);
    return Success;
}

LoadResult __cdecl AnimationModifierLoader::WriteFrameChunk(File& file, const Bones* bones, unsigned long index) const
{
    const auto mark = BeginChunk(file, "FRAM", 101);
    file.Write(index);
    Result result = WriteFrame(file, *bones->First(), index);
    if (!result.code) MeshIO::WriteSizeAtMark(file, mark);
    return result;
}

LoadResult __cdecl AnimationModifierLoader::WriteFrame(File& file, const Bone* bone, unsigned long index) const
{
    const auto& frame = bone->frames[index];
    WriteVector(file, frame.position);
    const auto& q = frame.orientation;
    file.Write(q.x);
    file.Write(q.y);
    file.Write(q.z);
    file.Write(q.w);
    if (bone->scales) WriteVector(file, bone->scales[index]);
    for (auto i = bone->children.First(); i != bone->children.End(); ++i) {
        Result result = WriteFrame(file, *i, index);
        if (result.code) return result;
    }
    return Success;
}

AnimationModifier* __cdecl AnimationModifierLoader::LoadConfigData(const char* name, const PString& base,
                                                                 float* version, bool restPose)
{
    ConfigParser parser;
    File::Path path(nullptr);
    if (base.Length()) {
        path = base.Text();
        path.Add(":");
    }
    path.Add(name);
    if (parser.Parse(path).code || !parser.RootPtr()) return nullptr;
    auto* anim = LoadConfigData(parser.Root(), path, version, restPose);
    if (anim) {
        File::Path leaf(static_cast<const char*>(path));
        leaf.DelPath();
        anim->SetName(PString(leaf));
    }
    return anim;
}

AnimationModifier* __cdecl AnimationModifierLoader::LoadConfigData(const ConfigData& data, const char* name,
                                                                 float* version, bool restPose)
{
    GeometryConfigData config;
    if (!config.LoadConfigData(data, true, true, restPose, name ? name : "")) return nullptr;
    return LoadConfigData(config, version);
}

AnimationModifier* __cdecl AnimationModifierLoader::LoadConfigData(GeometryConfigData& config, float* version)
{
    auto* anim = new AnimationModifier(PString(config.GetFileName()), 0.5f);
    const auto count = config.GetNumFrames();
    const auto rate = config.GetFrameRate();
    if (!count || !rate) {
        delete anim;
        return nullptr;
    }
    anim->totalFrames = count;
    anim->defaultSpeed = static_cast<float>(rate);
    anim->totalTime = static_cast<float>(static_cast<double>(count - 1) / rate);
    anim->unitType = 3;
    const auto& xref = config.GetXRefFileName();
    anim->SetXRefFileName(xref);
    flags = Relative;
    if (xref.Length()) flags |= Local;
    const auto eventCount = config.GetNumEvents();
    if (eventCount) {
        auto* events = new AnimationEvent[eventCount];
        for (unsigned i = 0; i < eventCount; ++i) {
            events[i].frame = config.GetEventFrameNum(i);
            events[i].type = config.GetEventType(i);
            events[i].name = config.GetEventName(i);
            events[i].modifier = anim;
        }
        anim->SetEventArray(events, eventCount);
    }
    const int root = config.GetRootBoneId();
    if (root < 0) {
        delete anim;
        return nullptr;
    }
    auto* bones = ::new (Alloc::New(sizeof(Bones))) Bones;
    LoadBones(config, bones, nullptr, root, count);
    anim->SetBoneDataArray(bones);
    if (flags & Local) anim->relativeLocalFrame = true;
    // Unlike FRAM chunks the text importer takes one square root for the whole path.
    const auto* frames = (*bones->First())->frames;
    float sum = 0;
    for (unsigned i = 1; i < count; ++i) {
        const auto& a = frames[i-1].position;
        const auto& b = frames[i].position;
        if (a.x == b.x && a.y == b.y && a.z == b.z) continue;
        const float x = b.x - a.x, y = b.y - a.y, z = b.z - a.z;
        sum += z*z + y*y + x*x;
    }
    anim->totalDistance = std::sqrt(sum);
    if (version) *version = 102.0f;
    return anim;
}

void __cdecl AnimationModifierLoader::LoadBones(GeometryConfigData& config, Bones* bones, Bone* parent,
                                               int id, unsigned long count)
{
    auto* bone = new Bone;
    bone->name = config.GetBoneName(id);
    bone->parent = parent;
    bone->frames = FrameStorage<AnimationModifier::Frame>(count);
    bone->length = config.GetBoneInvRefDist(id);
    if (parent) parent->children.Add(bone);
    bones->Add(bone);
    static_assert(sizeof(Placement) == sizeof(AnimationModifier::Frame));
    config.GetBonePlacements(id, reinterpret_cast<Placement*>(bone->frames));
    if (config.IsAnimationBoneScaled()) {
        flags |= Scaled;
        bone->scales = FrameStorage<Vector3>(count);
        config.GetBoneScaling(id, bone->scales);
    }
    const auto children = config.GetBoneNumChildren(id);
    for (unsigned i = 0; i < children; ++i) LoadBones(config, bones, bone, config.GetBoneChildId(id, i), count);
}

AnimationResource::AnimationResource(const PString& name, const ResourceDatabase* owner) : Resource(name, owner) {}
AnimationResource::AnimationResource(const AnimationResource&) = default;
AnimationResource& AnimationResource::operator=(const AnimationResource&) = default;
AnimationResource::~AnimationResource() { delete anim; }
AnimationModifier* __cdecl AnimationResource::GetAnim() const { return anim; }
float __cdecl AnimationResource::GetVersion() const { return version; }
unsigned int __cdecl AnimationResource::CalculateSize() const { return sizeof(*this); }
unsigned int __cdecl AnimationResource::CalculateDataSize() const { return anim->GetMemorySize(); }

Resource::Result __cdecl AnimationResource::Load(const char* name)
{
    AnimationModifierLoader loader;
    anim = loader.Load(Owner()->GetFileName(PString(name)), PString(), &version);
    return anim ? 0 : 1;
}

AnimationTxtResource::AnimationTxtResource(const PString& name, const ResourceDatabase* owner)
    : AnimationResource(name, owner) {}
AnimationTxtResource::AnimationTxtResource(const AnimationTxtResource&) = default;
AnimationTxtResource& AnimationTxtResource::operator=(const AnimationTxtResource&) = default;
AnimationTxtResource::~AnimationTxtResource() = default;

Resource::Result __cdecl AnimationTxtResource::Load(const char* name)
{
    const bool restPose = !Owner()->GetOptions()->Get("RestPoseDisabled");
    AnimationModifierLoader loader;
    anim = loader.LoadConfigData(Owner()->GetFileName(PString(name)).Text(), PString(), &version, restPose);
    return anim ? 0 : 1;
}

}  // namespace Jet
