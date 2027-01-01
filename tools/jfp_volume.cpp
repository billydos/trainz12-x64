// Win32 ordinary names: real particle bounds -> Core mip cull and Foundation ObjectLOD.
#include <jet/Render3DCoreCamera.h>
#include <jet/Render3DCoreLines.h>
#include "../src/jet/graphics/Render3DFoundation_7c/ObjectLOD.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>

using namespace Jet;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "volume:%d: %s\n", __LINE__, #x); std::exit(2); } } while (0)

static bool xyz(const Vector3& v, float x, float y, float z)
{
    return v.x == x && v.y == y && v.z == z;
}

static void collisions(const ParticleBoundingVolume& volume, float x, bool expected, bool local)
{
    const Vector3 start{x, -3, 0};
    bool hit = !local;
    CHECK(volume.TestCollision(Ray({0, 0, -1}, start), hit) == expected && hit == local);
    hit = !local;
    CHECK(volume.TestCollision(LineSegment(start, {x, -3, -20}), hit) == expected && hit == local);
    hit = true;
    CHECK(!volume.TestCollision(LineSegment(start, {x, -3, -5}), hit) && !hit);
}

static void bounds()
{
    Particle parent, child;
    parent.SetPosition({3, 1, -11});
    auto* volume = new ParticleOrientedBoundingBox(&child);
    CHECK(!parent.SetBoundingVolume(volume) && child.SetBoundingVolume(volume));
    OrientedBox box;
    box.center = {2, -4, -1};
    box.axis[0] = {0, 1, 0};
    box.axis[1] = {-1, 0, 0};
    box.axis[2] = {0, 0, 1};
    box.extents = {1, 2, 2};
    volume->SetLocalVolume(box);
    parent.Add(&child);
    ParticleBoundingVolume& root = *parent.GetBoundingVolume();
    ParticleBoundingVolume& leaf = *child.GetBoundingVolume();
    AxisAlignedBox aligned({91, 92, 93}, {94, 95, 96});
    leaf.GetLocalVolume(aligned);
    CHECK(xyz(aligned.min, 0, -5, -3) && xyz(aligned.max, 4, -3, 1));
    Sphere sphere({91, 92, 93}, 94);
    leaf.GetLocalVolume(sphere);
    CHECK(xyz(sphere.center, 2, -4, -1) && sphere.radius == 3);
    const auto& world = parent.GetAxisAlignedBoundingBox(true);
    CHECK(xyz(world.min, 3, -4, -14) && xyz(world.max, 7, -2, -10));
    std::printf("world box x=%g..%g\n", world.min.x, world.max.x);
    collisions(root, 5, true, false);  // Child-only intersection: return true, clear the local hit flag.
    collisions(leaf, 5, true, true);
    collisions(leaf, 7.5f, false, false);
    CHECK(parent.Remove(&child) && root.IsFlagDirty(8));
    collisions(root, 5, false, false);

    CHECK(child.SetBoundingVolume(new ParticleBoundingSphere(&child)));
    auto& ball = *child.GetBoundingVolume();
    ball.SetLocalVolume(box);
    child.SetPosition({3, 1, -11});
    ball.GetLocalVolume(aligned);
    CHECK(xyz(aligned.min, -1, -7, -4) && xyz(aligned.max, 5, -1, 2));
    box.center = {91, 92, 93};
    box.axis[2] = {94, 95, 96};
    ball.GetLocalVolume(box);
    CHECK(xyz(box.center, 2, -4, -1) && xyz(box.extents, 3, 3, 3));
    CHECK(xyz(box.axis[0], 1, 0, 0) && xyz(box.axis[1], 0, 1, 0) && xyz(box.axis[2], 0, 0, 1));
    collisions(ball, 7.5f, true, true);
    collisions(ball, 9, false, false);
    std::printf("local sphere bounds x=%g..%g\n", aligned.min.x, aligned.max.x);
}

static void levels()
{
    Camera camera(1, 1, 2);
    camera.SetPosition({7, -4, 10});
    ViewPoint view(nullptr, nullptr, nullptr);
    view.camera = &camera;
    view.pixelSize = 28;  // Supply the projection scale without a display or viewport.
    Particle parent, child;
    CHECK(child.SetBoundingVolume(new ParticleBoundingSphere(&child)));
    auto& volume = *child.GetBoundingVolume();
    volume.SetLocalVolume(Sphere({2, -3, 1}, 2));
    parent.Add(&child);
    parent.SetPosition({5, -1, -7});
    Sphere out({91, 92, 93}, 94);
    child.GetGlobalBoundingSphere(out, false);
    CHECK(xyz(out.center, 0, 0, 0) && out.radius == 0 && volume.IsFlagDirty(2));
    // Distance to the surface is 14: truncating just below 9 changes CeilPow2 from 16 to 8.
    auto mip = [&](float f) { return ViewPoint::CalcWantedMipLevelsForCull(view, child, f); };
    CHECK(mip(std::nextafter(9.f, 0.f)) == 4 && mip(9) == 5 && mip(0) == -1);
    CHECK(!volume.IsFlagDirty(3) && volume.IsWithinView(&camera) && volume.IsWithinView(view));
    child.GetGlobalBoundingSphere(out, false);
    CHECK(xyz(out.center, 7, -4, -6) && out.radius == 2 && camera.BigEnough(out.center, out.radius));

    Array<float, 128> thresholds;
    ObjectLOD lod;
    CHECK(!lod.Init(thresholds, ObjectLOD::Center));
    const float values[] = {0.125f, 0.25f, 0.5f, 1};
    thresholds.Add(values, 4);
    CHECK(lod.Init(thresholds, ObjectLOD::Center) && !lod.Init(thresholds, ObjectLOD::Nearest));
    CHECK(lod.GetCurrentIndex() == 3 && lod.FindLODIndex(out, &camera) == 0 && lod.GetLastLOD() == 0.125f);
    lod.SetPopOffset(1.f / 32);
    std::printf("hysteresis=");
    auto step = [&](float value, unsigned index) {
        CHECK(lod.FindLODIndex(value) == index && lod.GetCurrentIndex() == index && lod.GetLastLOD() == 0.125f);
        std::printf("%u", lod.GetCurrentIndex());
    };
    step(5.f / 32, 0);
    step(std::nextafter(5.f / 32, 1.f), 1);
    step(4.f / 32, 1);
    step(3.f / 32, 0);
    step(17.f / 32, 3);
    step(9.f / 32, 2);
    step(-1, 0);
    std::puts("");
    lod.SetPopOffset(0);
    auto project = [&](float depth, float level, unsigned index) {
        const float cachedZ = out.center.z;
        parent.SetPosition({5, -1, 9 - depth});
        CHECK(volume.IsFlagDirty(1));
        out.center.z = 91;
        out.radius = 94;
        child.GetGlobalBoundingSphere(out, false);
        CHECK(out.center.z == cachedZ && out.radius == 2 && volume.IsFlagDirty(1));
        child.GetGlobalBoundingSphere(out, true);
        CHECK(xyz(out.center, 7, -4, 10 - depth) && out.radius == 2 && !volume.IsFlagDirty(3));
        CHECK(lod.FindLODIndex(out, &camera) == index && lod.GetCurrentIndex() == index && lod.GetLastLOD() == level);
        std::printf("depth=%g size=%g index=%u\n", depth, lod.GetLastLOD(), lod.GetCurrentIndex());
    };
    project(8, 0.25f, 2);  // A rising search skips an equal intermediate threshold.
    project(4, 0.5f, 2);
    lod.SetCalcPoint(ObjectLOD::Nearest);
    project(3, 1, 3);
    lod.SetCalcPoint(ObjectLOD::Farthest);
    project(6, 0.25f, 1);
    lod.SetCalcMultiplier(0.5f);
    project(-8, 0.5f, 3);
    CHECK(!volume.IsWithinView(&camera) && !volume.IsWithinView(view));
    project(1, 1.f / 3, 2);
    CHECK(mip(9) == -1);
    project(1022, 1.f / 1024, 0);
    CHECK(!camera.BigEnough(out.center, out.radius));
    CHECK(parent.Remove(&child));
}

int main()
{
    bounds();
    levels();
    std::puts("complete");
}
