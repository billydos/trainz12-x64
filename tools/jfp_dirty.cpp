// Changing a local shape must invalidate cached ancestor bounds, not the owner's children.
#include <jet/Render3DCoreParticle.h>
#include <cstdio>
#include <cstdlib>

using namespace Jet;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "dirty:%d: %s\n", __LINE__, #x); std::exit(2); } } while (0)

template<class Volume>
static void exercise(const char* name)
{
    Particle root, parent, owner, child;
    CHECK(owner.SetBoundingVolume(new Volume(&owner)));
    root.Add(&parent);
    parent.Add(&owner);
    owner.Add(&child);
    auto& volume = *owner.GetBoundingVolume();
    Particle* chain[] = {&root, &parent, &owner, &child};
    auto change = [&](const char* shape, const auto& value) {
        for (Particle* node : chain) {
            auto& bounds = *node->GetBoundingVolume();
            bounds.GetAxisAlignedBoundingBox(true);
            bounds.GetGlobalBoundingSphereCenter(true);
            bounds.GetOrientedBoundingBox(true);
            CHECK(!bounds.IsFlagDirty(0xf));
        }
        volume.SetLocalVolume(value);
        std::printf("%s <- %s root/parent/owner/child", name, shape);
        for (Particle* node : chain) std::printf(" %lx", node->GetBoundingVolume()->GetDirtyFlags() & 0xf);
        const float cached = root.GetAxisAlignedBoundingBox(false).max.x;
        const auto& world = root.GetAxisAlignedBoundingBox(true);
        std::printf(" cached=%g world=%g..%g\n", cached, world.min.x, world.max.x);
    };
    change("obb", OrientedBox(AxisAlignedBox({3, -2, -2}, {5, 2, 2})));
    change("aabb", AxisAlignedBox({9, -2, -2}, {11, 2, 2}));
    change("sphere", Sphere({16, 0, 0}, 3));
    CHECK(owner.Remove(&child) && parent.Remove(&owner) && root.Remove(&parent));
}

static void rotate()
{
    Particle parent, child, leaf;
    parent.Add(&child);
    child.Add(&leaf);
    child.SetPosition({2, 0, 0});
    leaf.SetPosition({3, 0, 0});
    CHECK(child.GetGlobalPosition().x == 2 && leaf.GetGlobalPosition().x == 5);
    parent.SetOrientation({0, 0, 1, 0});
    const float x = child.GetGlobalPosition().x;
    std::printf("rotated child=%g leaf=%g\n", x, leaf.GetGlobalPosition().x);
    CHECK(child.Remove(&leaf) && parent.Remove(&child));
}

int main()
{
    exercise<ParticleAxisAlignedBoundingBox>("aabb");
    exercise<ParticleOrientedBoundingBox>("obb");
    exercise<ParticleVisibleBoundingBox>("visible");
    exercise<ParticleBoundingSphere>("sphere");
    rotate();
    std::puts("complete");
}
