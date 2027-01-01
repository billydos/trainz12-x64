// JFP4.3: actual ViewPort -> Camera -> Particle hierarchy. Supply only the leaf geometry contract.
#include <jet/Render3DCoreCamera.h>
#include <jet/VCall.h>
#include <jet/Render3DCoreBounds.h>
#include <jet/Render3DCoreLines.h>
#include <jet/Task.h>
#include <windows.h>
#include <cstdio>
#include <cstdlib>

using namespace Jet;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "pick:%d: %s\n", __LINE__, #x); std::_Exit(2); } } while (0)

// A plain Particle's slot 35 always misses. Intersect the actual local sphere using Jet's quadratic.
struct Ball final : Particle {
    explicit Ball(float z) {
        SetPosition(Vector3(0, 0, z));
        GetBoundingVolume()->SetLocalVolume(Sphere(Vector3(0, 0, 0), 1));
    }
    mutable unsigned visits = 0;
    bool __cdecl TestCollisionGeometry(const Ray& ray, float& limit, ConstFaceDescriptor& face) const override {
        ++visits;
        float farRoot, nearRoot;
        if (!ray.TestCollision(Vector3(0, 0, 0), 1, farRoot, nearRoot) || nearRoot >= limit) return false;
        limit = nearRoot;
        face = {{visits, 0xabcd, 0x1234}};
        return true;
    }
};

static void exercise()
{
    const Vector2 centre(0.5f, 0.5f), corner(0, 0);
    Camera camera;
    ViewPort view;
    CHECK(!view.GetElementAt(centre));
    view.SetCamera(&camera);
    camera.SetPosition(Vector3(0, 0, 0));
    camera.SetNearDistance(1);
    camera.SetFarDistance(100);
    camera.SetPerspective(1.0f, 1.0f);
    CHECK(!view.GetElementAt(centre));
    const Ray ray = camera.GetRay(centre.x, centre.y);
    CHECK(ray.point.z == 0 && ray.direction.x == 0 && ray.direction.y == 0 && ray.direction.z == -1);
    float a = -1, b = -2;
    CHECK(ray.TestCollision(Vector3(0, 0, -6), 1, a, b) && a == 7 && b == 5);
    CHECK(ray.TestCollision(Vector3(1, 0, -6), 1, a, b) && a == 6 && b == 6);
    CHECK(!ray.TestCollision(Vector3(2, 0, -6), 1, a, b) && a == 6 && b == 6);
    CHECK(!ray.TestCollision(Vector3(0, 0, 6), 1, a, b));
    CHECK(ray.TestCollision(Vector3(0, 0, 0), 1, a, b) && a == 1 && b == 1);
    std::puts("roots=7,5 tangent=6,6 miss=unchanged behind=miss inside=1,1");

    Ball distant(-12), closest(6);
    camera.SetScene(&distant);
    CHECK(view.GetElementAt(centre) == &distant && distant.visits == 1);
    distant.Add(&closest);
    CHECK(view.GetElementAt(centre) == &closest && closest.visits == 1);
    CHECK(!view.GetElementAt(corner));
    CollisionResult result{nullptr, {}, 100};
    CHECK(distant.TestCollision(ray, result, nullptr));
    CHECK(result.element == &closest && result.distance == 5 && result.face.words[1] == 0xabcd && result.face.words[2] == 0x1234);
    result.distance = 100;
    CHECK(distant.TestCollision(ray, result, &closest) && result.element == &distant && result.distance == 11);
    result.distance = 4;
    CHECK(!distant.TestCollision(ray, result, nullptr) && result.element == &distant && result.distance == 4);
    CHECK(!distant.TestCollision(ray, result, &distant));
    std::puts("hit=root then child, corner=miss, distances=5,11 limit=4 subtree ignored");
    ElementPtrList list;
    list.Add(&camera);
    view.GetAllWithin(corner, Vector2(1, 1), list);
    CHECK(list.Count() == 3 && list[0] == &camera && list[1] == &distant && list[2] == &closest);
    view.GetAllWithin(corner, Vector2(0.1f, 0.1f), list);
    // The parent's aggregate sphere spans both bodies and still overlaps the corner.
    CHECK(list.Count() == 4 && list[3] == &distant);
    CHECK(distant.Remove(&closest) && !closest.GetParent());
    view.GetAllWithin(corner, Vector2(0.1f, 0.1f), list);
    CHECK(list.Count() == 4);
    std::puts("rectangle appends root then child, corner adds aggregate only until detach");
    CHECK(view.GetElementAt(centre) == &distant);
    const unsigned before = distant.visits;
    camera.SetNearDistance(0.0f);
    CHECK(!view.GetElementAt(centre));
    camera.SetNearDistance(-0.0f);
    CHECK(!view.GetElementAt(centre) && distant.visits == before);
    camera.SetScene(nullptr);
    view.SetCamera(nullptr);
    std::puts("detached child, near=+0,-0 no geometry call");
}

int main()
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    OS os("jfppick", "", nullptr, nullptr);
    os.GetOptions()->ProcessRaw("-NullRender");
    alignas(void*) unsigned char storage[0xe8]{};
    const auto rs = GetModuleHandleA("RenderSystem_7c.dll");
    const auto ctor = reinterpret_cast<RenderKernel*(__thiscall*)(void*, SceneGraph*, float)>(
        GetProcAddress(rs, "??0RenderKernel@Jet@@QAE@PAVSceneGraph@1@M@Z"));
    const auto drop = reinterpret_cast<void(__thiscall*)(RenderKernel*)>(
        GetProcAddress(rs, "??1RenderKernel@Jet@@UAE@XZ"));
    CHECK(ctor && drop);
    auto* kernel = ctor(storage, nullptr, 0);
    CHECK(VCall<bool>(kernel, 0x14, &os, nullptr));
    exercise();
    drop(kernel);
    std::puts("complete");
}
