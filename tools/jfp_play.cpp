// Ordinary-name KIN factory -> Animator -> SkeletonModifier -> two real ParticleBones.
#include "../src/jet/graphics/Render3DFoundation_7c/AnimationFiles.h"
#include "../src/jet/graphics/Render3DFoundation_7c/Animator.h"
#include "../src/jet/graphics/Render3DFoundation_7c/ParticleBone.h"
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>

using namespace Jet;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "play:%d: %s\n", __LINE__, #x); std::exit(2); } } while (0)

static unsigned tag(const char* text)
{
    unsigned word;
    std::memcpy(&word, text, sizeof word);
    return word;
}

static void files()
{
    // KIN 1.02, relative + scaled. The last sample closes the loop.
    struct Frame {
        unsigned chunk, size, version, index;
        float root[10], leaf[10];
    };
    struct Clip {
        unsigned header[35];
        Frame frames[5];
    } clip{{tag("JIRF"), sizeof(Clip) - 8, tag("ANIM"),
            tag("INFO"), 28, 102, 4, tag("demo"), 5, 4, 0x3f800000, 3,
            tag("EVNT"), 24, 100, 1, 2, 3, 4, tag("bell"),
            tag("SKEL"), 52, 100,
            tag("BONE"), 40, 100, 4, tag("b.rt"), 1,
            tag("BONE"), 16, 100, 4, tag("b.lf"), 0}, {}};
    const float x[] = {0, 2, 6, 8, 0};
    for (unsigned i = 0; i < 5; ++i) {
        const float k = float(i % 4), z = float(i % 2);
        clip.frames[i] = {tag("FRAM"), sizeof(Frame) - 8, 101, i,
                          {x[i], 0, 0, 0, 0, 0, 1, 1, 1, 1},
                          {0, 4*k, 0, 0, 0, z, 1-z, 1+k, 1, 1}};
    }
    CHECK(CreateDirectoryA("clips", nullptr));
    auto write = [&](const char* path) {
        FILE* file = nullptr;
        CHECK(!fopen_s(&file, path, "wb"));
        CHECK(std::fwrite(&clip, sizeof clip, 1, file) == 1 && !std::fclose(file));
    };
    write("clips/run.kin");
    clip.header[9] = 0;  // Zero frame rate, otherwise the same complete stream.
    write("clips/bad.kin");
    AnimationModifierLoader loader;
    MemoryFile stream(&clip, sizeof clip, false, 0);
    stream.SetName("bad.kin");
    AnimationModifier* bad = nullptr;
    float version = -1;
    const int code = loader.Load(PString("bad.kin"), stream, bad, &version).code;
    CHECK(code == AnimationModifierLoader::BadTiming && !bad && version == -1);
    std::printf("zero-rate loader=%d offset=%lu\n", code, stream.Tell());
}

struct PlaybackEvents : AnimationObserver {
    AnimationModifier* track = nullptr;
    unsigned count = 0;
    void __cdecl OnAnimationEvent(const AnimationEvent& e) override
    {
        const unsigned types[] = {3, 10, 3, 9, 11};
        CHECK(track && e.GetAnimationModifier() == track);
        CHECK(count < 5 && e.GetType() == types[count++]);
        if (e.GetType() == 3) CHECK(e.GetFrame() == 2 && e.GetName() == PString("bell"));
        else CHECK(e.GetFrame() == (e.GetType() == 10 ? 3u : 0u));
        std::printf("event=%lu frame=%lu\n", e.GetType(), e.GetFrame());
    }
};

static void play(ResourceDatabase& db)
{
    const PString name("run.kin"), bad("bad.kin");
    Particle parent;
    ParticleBone root, leaf;
    parent.SetPosition({10, 0, -3});
    root.SetName(PString("b.rt"));
    leaf.SetName(PString("b.lf"));
    parent.Add(&root);
    root.Add(&leaf);
    PlaybackEvents events;
    {
        SkeletonModifier skeleton(&parent, 0.5f);
        CHECK(skeleton.GetNumBones() == 2 && skeleton.GetRootBone() == root.GetName());
        Animator animator(nullptr, &db, &skeleton);
        animator.AddObserver(&events);
        auto& track = events.track;
        auto add = [&](const PString& key) {
            return animator.Add(&track, key, AnimationModifier::Loop, 1, 0, 4, 0, 0, 1).code;
        };
        const auto* invalid = static_cast<const AnimationResource*>(db.Get(bad, 2));
        CHECK(invalid && invalid->GetStatus() == Resource::STATUS_READY);
        const int refusal = add(bad);
        CHECK(refusal == Animator::NotFound && !track && !skeleton.Find(bad));
        CHECK(invalid->GetStatus() == Resource::STATUS_INVALID && !invalid->GetAnim() && !invalid->IsLocked());
        CHECK(invalid->GetReferenceCount() == 1 && invalid->ReleaseReference());
        const auto* asset = static_cast<const AnimationResource*>(db.Get(name, 2));
        CHECK(asset && !asset->IsLocked() && asset->GetReferenceCount() == 1);
        CHECK(!add(name) && track && track->GetResource() == asset);
        CHECK(asset->IsLocked() && asset->GetReferenceCount() == 2 && asset->GetVersion() == 1.02f);
        auto* source = asset->GetAnim();
        CHECK(source && source != track && source->GetEventNum() == 1 && track->GetEventNum() == 1);
        const auto* bones = track->GetBoneDataArray();
        CHECK(bones && bones == source->GetBoneDataArray() && bones->Count() == 2);
        CHECK((*bones->Last())->parent == *bones->First() && (*bones->First())->children.Count() == 1);
        CHECK(track->GetEventArray() != source->GetEventArray());
        CHECK(source->GetEventArray()->GetAnimationModifier() == source);
        CHECK(track->GetEventArray()->GetAnimationModifier() == track);
        CHECK(track->GetTotalFrames() == 5 && track->GetDefaultSpeed() == 4 && track->GetTotalTime() == 1);
        AnimationModifier* primary = nullptr;
        CHECK(!animator.GetPrimaryAnimation(&primary).code && primary == track && skeleton.Find(name) == track);
        std::printf("reject=%d version=%.2f frames=%lu rate=%g refs=%d\n", refusal, asset->GetVersion(),
                    track->GetTotalFrames(), track->GetDefaultSpeed(), asset->GetReferenceCount());

        auto tick = [&](float dt, float frame, float x, float y, unsigned fired) {
            CHECK(!skeleton.Update(dt).code);
            CHECK(track->GetCurrentFrame() == frame && track->GetProgress() == frame / 4 && events.count == fired);
            const auto& p = leaf.GetGlobalPosition();
            const auto& q = leaf.GetOrientation();
            const auto& scale = leaf.GetGeometryScale();
            std::printf("frame=%g root=%g leaf=%g world=%g,%g,%g scale=%g zw=%.9g,%.9g\n", frame,
                        root.GetPosition().x, leaf.GetPosition().y, p.x, p.y, p.z, scale.x, q.z, q.w);
            CHECK(root.GetPosition().x == x && leaf.GetPosition().y == y);
            CHECK(p.x == x + 10 && p.y == y && p.z == -3 && scale.x == 1 + y / 4);
            if (frame == 0 || frame == 1 || frame == 2) CHECK(q.z == 0 && q.w == 1);
            else CHECK(q.z > 0.70710f && q.z < 0.70711f && q.w == q.z);
        };
        tick(0, 0, 0, 0, 0);
        tick(0.125f, 0.5f, 1, 2, 0);
        tick(0.125f, 1, 6, 8, 0);  // FISTP(1 - 0.5) picks zero; weight one selects sample two.
        tick(0.25f, 2, 6, 8, 1);
        track->SetFlag(AnimationModifier::Paused, true);
        tick(0.25f, 2, 6, 8, 1);
        track->SetFlag(AnimationModifier::Paused, false);
        tick(0.375f, 3.5f, 4, 6, 1);
        tick(0.25f, 0.5f, 1, 2, 2);
        track->SetCurrentFrame(2);
        tick(0, 2, 6, 8, 2);
        track->SetProgress(0);
        tick(0, 0, 0, 0, 2);
        track->SetProgressWithEvents(0.625f);
        tick(0, 2.5f, 7, 10, 3);
        CHECK(!animator.SetFlag(name, AnimationModifier::Reverse, true).code);
        CHECK(!animator.SetSpeed(name, 2).code);
        tick(0.125f, 1.5f, 4, 6, 3);

        // Animator removal only marks complete. The skeleton owns the next update and deletion.
        CHECK(!animator.Remove(track).code && animator.GetPrimaryAnimation(&primary).code == Animator::NotFound);
        CHECK(skeleton.Find(name) == track && asset->IsLocked());
        CHECK(!skeleton.Update(0).code && events.count == 5 && !skeleton.Find(name));
        track = nullptr;
        CHECK(!asset->IsLocked() && asset->GetReferenceCount() == 1 && source->GetEventNum() == 1);
        CHECK(asset->ReleaseReference());
    }
    CHECK(!events.GetAnimator() && root.Remove(&leaf) && parent.Remove(&root));
    std::printf("released events=%u\n", events.count);
}

int main()
{
    files();
    {
        PluginCollection keep(UId(0));
        Options options;
        options.ProcessRaw("-ResourceCaching=0");
        ResourceSystem system;
        system.Init(&options);
        ResourceDatabase db(PString("clips"), PString("."));
        play(db);
    }
    std::puts("complete");
}
