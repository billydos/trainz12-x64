// Win32 61388: AnimationModifier -> SkeletonModifier -> ParticleBone -> software mesh.
#include "../src/jet/graphics/Render3DFoundation_7c/AnimationCore.h"
#include "../src/jet/graphics/Render3DFoundation_7c/InfluenceMesh.h"
#include "../src/jet/graphics/Render3DFoundation_7c/ParticleBone.h"
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <new>

using namespace Jet;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "skin:%d: %s\n", __LINE__, #x); std::exit(2); } } while (0)

// Take pointers to the protected exports without replacing the DLL objects' virtual tables.
struct ClipAccess : AnimationModifier {
    using AnimationModifier::SetTotalFrames;
    using AnimationModifier::SetTotalTime;
};
struct MeshAccess : InfluenceMesh { using InfluenceMesh::UpdateInfluences; };

static void animate(AnimationModifier& clip, const PString& root, const PString& child)
{
    using Track = AnimationModifier::BoneData;
    using Tracks = AnimationModifier::BoneArray;
    using Frame = AnimationModifier::Frame;
    auto* tracks = ::new (Alloc::New(sizeof(Tracks))) Tracks;
    auto* a = new Track;
    auto* b = new Track;
    a->name = root;
    b->name = child;
    a->children.Add(b);
    b->parent = a;
    for (auto* track : {a, b}) {
        tracks->Add(track);
        track->frames = static_cast<Frame*>(Alloc::New(2 * sizeof(Frame)));
        track->scales = static_cast<Vector3*>(Alloc::New(2 * sizeof(Vector3)));
    }
    a->frames[0] = {{4, 0, 0}, {0, 0, 1, 0}};
    a->frames[1] = {{12, 4, 0}, {0, 0, 1, 0}};
    a->scales[0] = {2, 1, 1};
    a->scales[1] = {4, 1, 1};
    b->frames[0] = {{0, 2, 0}, {0, 0, 0, 1}};
    b->frames[1] = {{0, 6, 0}, {0, 0, 0, 1}};
    b->scales[0] = {1, 1, 1};
    b->scales[1] = {1, 1, 3};
    clip.SetBoneDataArray(tracks);
    (clip.*&ClipAccess::SetTotalFrames)(2);
    (clip.*&ClipAccess::SetTotalTime)(1);
    clip.SetInfluenceInTime(root, 0);
    clip.SetInfluenceOutTime(root, 0);
    clip.SetSpeed(1);
}

static void bind(InfluenceMesh& mesh, Particle& scene, const PString& root, const PString& child)
{
    // Child first: the array order is neither the particle traversal nor the evaluation order.
    InfluenceDefinition defs[2];
    defs[0].name = child.Text();
    defs[0].parentName = root.Text();
    defs[1].name = root.Text();
    for (auto& def : defs) {
        def.position = {90, 91, 92};
        def.rotation = {{1, 0, 0, 0, 1, 0, 0, 0, 1}};
        // The DLL destroys this array (0x17b38); the individual Chunk destructor isn't exported.
        using Chunk = InfluenceDefinition::Chunk;
        auto* cookie = static_cast<unsigned*>(Alloc::New(sizeof(unsigned) + sizeof(Chunk)));
        *cookie = def.chunkCount = 1;
        using Vertex = InfluenceChunk::Vertex;
        def.chunks = ::new (cookie + 1) Chunk{0, 2, static_cast<Vertex*>(Alloc::New(2 * sizeof(Vertex)))};
    }
    defs[0].chunks->vertices[0] = {1, 0.75f, {0, 2, 2}};
    defs[0].chunks->vertices[1] = {2, 1, {2, 0, 3}};
    defs[1].chunks->vertices[0] = {0, 1, {1, 0, 1}};
    defs[1].chunks->vertices[1] = {1, 0.25f, {0, 1, 0}};
    mesh.InitializeBoneStructure(2, defs, false);
    CHECK(mesh.root == mesh.bones + 1 && mesh.root->GetName() == root);
    mesh.AttachTo(&scene);
    CHECK(mesh.GetSkeleton() == &scene);
}

struct Vertex { unsigned tag; Vector3 position; };

static Vertex* seed(GeometryChunk& geometry)
{
    auto* v = static_cast<Vertex*>(geometry.GetVertexArray(0, 0));
    const auto view = geometry.GetVector3Array(VIT_POSITION, 0);
    CHECK(v && geometry.GetNumVertices() == 4 && view.data == &v->position && view.stride == sizeof(Vertex));
    for (unsigned i = 0; i < 4; ++i) v[i] = {100 + i, {99, 98, 97}};
    return v;
}

static void skin(InfluenceMesh& mesh, AutoReference<GeometryChunk>& geometry, unsigned frame,
                 Vector3 root, Vector3 blend, Vector3 child)
{
    (mesh.*&MeshAccess::UpdateInfluences)(1, &geometry, frame, 0);
    CHECK(mesh.lastUpdate[0] == frame);
    auto* v = static_cast<Vertex*>(geometry.Get()->GetVertexArray(0, 0));
    const Vector3 expected[] = {root, blend, child, {0, 0, 0}};
    for (unsigned i = 0; i < 4; ++i) {
        const auto& p = v[i].position;
        CHECK(v[i].tag == 100 + i);
        CHECK(p.x == expected[i].x && p.y == expected[i].y && p.z == expected[i].z);
    }
    std::printf("frame=%u shared=(%g,%g,%g)\n", frame, v[1].position.x, v[1].position.y, v[1].position.z);
}

static void exercise(const PString& root, const PString& child)
{
    Particle scene;
    auto* a = new ParticleBone;
    auto* b = new ParticleBone;
    a->SetName(root);
    b->SetName(child);
    scene.Add(a);
    a->Add(b);
    std::unique_ptr<Particle> clone;
    SkeletonModifier skeleton(&scene, 0);
    CHECK(skeleton.GetNumBones() == 2 && skeleton.GetRootBone() == root);
    AnimationModifier clip(PString("jfp.pose"), 0.5f);
    animate(clip, root, child);
    CHECK(skeleton.Add(&clip).code == 0 && clip.GetSkeleton() == &skeleton);
    AutoReference<VertexType> type;
    type = new VertexType(static_cast<VertexTypeID>(3));
    type.Get()->CreateStreams(1);
    type.Get()->CreateItems(0, 1);
    type.Get()->AddItem(0, VIT_POSITION, 3, static_cast<DVertexItemDataType>(7), static_cast<VertexItemSemanticType>(2),
                        VertexType::GetDefaultVertexItemName(VIT_POSITION), 4, VertexType::BoolEnum{});
    AutoReference<GeometryChunk> output;
    InfluenceMesh instance;
    {
        AutoReference<GeometryChunk> geometry;
        geometry = new GenericGeometryChunkSingleStream(type.Get(), 4, 1, 0, 0, 4);
        auto* vertices = seed(*geometry.Get());
        InfluenceMesh source;
        bind(source, scene, root, child);
        CHECK(skeleton.Update(0).code == 0 && a->GetGeometryScale().x == 2 && b->GetPosition().y == 2);
        skin(source, geometry, 21, {2, 0, 1}, {4, -3.25f, 1.5f}, {2, -2, 3});
        CHECK(skeleton.Update(0.5f).code == 0 && clip.GetProgress() == 0.5f);
        CHECK(a->GetPosition().x == 8 && b->GetPosition().y == 4 && b->GetGeometryScale().z == 2);
        skin(source, geometry, 21, {2, 0, 1}, {4, -3.25f, 1.5f}, {2, -2, 3});
        skin(source, geometry, 22, {5, 2, 1}, {8, -2.75f, 3}, {6, -2, 6});

        clone.reset(scene.CreateInstance());
        CHECK(clone);
        auto* copyRoot = clone->FindByName(root);
        auto* copyChild = clone->FindByName(child);
        CHECK(copyRoot && copyRoot != a && copyChild && copyChild != b && copyChild->GetParent() == copyRoot);
        output = geometry.Get()->CreateInstance(4, 1, 0, 0);
        CHECK(seed(*output.Get()) != vertices && type.Get()->GetReferenceCount() == 3);
        source.InitInstance(instance);
        CHECK(instance.bones != source.bones && instance.root == instance.bones + 1 && !instance.lastUpdate[0]);
        for (unsigned i = 0; i < 2; ++i) {
            auto* src = source.bones[i].GetChunkDataArray();
            auto* dst = instance.bones[i].GetChunkDataArray();
            CHECK(src != dst && src->chunks != dst->chunks);
            CHECK(src->chunks->vertices.block == dst->chunks->vertices.block && src->chunks->vertices.block->refs == 2);
        }
        instance.AttachTo(clone.get());
        skeleton.SwitchParticles(clone.get(), nullptr, nullptr);
        CHECK(skeleton.GetNumBones() == 2 && instance.GetSkeleton() == clone.get());
    }
    scene.DeleteAll();
    CHECK(type.Get()->GetReferenceCount() == 2);
    for (unsigned i = 0; i < 2; ++i) CHECK(instance.bones[i].GetChunkDataArray()->chunks->vertices.block->refs == 1);
    skin(instance, output, 22, {5, 2, 1}, {8, -2.75f, 3}, {6, -2, 6});
    CHECK(skeleton.Update(0.25f).code == 0 && clip.GetProgress() == 0.75f);
    skin(instance, output, 0, {6.5f, 3, 1}, {10, -2.5f, 3.75f}, {8, -2, 7.5f});
    clip.SetProgress(0);
    CHECK(skeleton.Update(0).code == 0);
    skin(instance, output, 0, {2, 0, 1}, {4, -3.25f, 1.5f}, {2, -2, 3});
    CHECK(skeleton.Remove(&clip).code == 0 && !clip.GetSkeleton());
    clone->FindByName(child)->SetPosition({0, 3, 0});
    CHECK(skeleton.Update(0.25f).code == 0);
    skin(instance, output, 22, {2, 0, 1}, {4, -4, 1.5f}, {2, -3, 3});
}

int main()
{
    const PString root("b.root"), child("b.child");
    const int rootRefs = root.node->refs, childRefs = child.node->refs;
    exercise(root, child);
    CHECK(root.node->refs == rootRefs && child.node->refs == childRefs);
    std::puts("complete");
}
