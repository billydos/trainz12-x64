#include "VolumeMesh.h"

#include <jet/Render3DCoreCamera.h>
#include <jet/Render3DCoreGeometry.h>

#include <cmath>

namespace Jet {

#if defined(_M_IX86)
extern "C" void* VolumeHorizontalFov;
extern "C" void* VolumeVerticalFov;
#pragma comment(linker, "/alternatename:_VolumeHorizontalFov=__imp_?GetHorizontalFOV@Camera@Jet@@QBAMXZ")
#pragma comment(linker, "/alternatename:_VolumeVerticalFov=__imp_?GetVerticalFOV@Camera@Jet@@QBAMXZ")
#endif

namespace {

Vector3 Cross(const Vector3& a, const Vector3& b)
{
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

Vector3 Scale(const Vector3& v, float scale)
{
    return {v.x * scale, v.y * scale, v.z * scale};
}

Vector3 Add(const Vector3& a, const Vector3& b)
{
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}

Vector3 Subtract(const Vector3& a, const Vector3& b)
{
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}

Vector3 ViewTransform(const Matrix4& matrix, const Vector3& v)
{
    const auto element = [&](int i) {
        const float* m = matrix.m + i;
        return ((v.y * m[4] + v.z * m[8]) + v.x * m[0]) + m[12];
    };
    return Scale({element(0), element(1), element(2)}, 1.0f / element(3));
}

Vector2 Project(const Matrix4& projection, const Vector3& v, bool clipped)
{
    // The full and partially visible boxes use different SSE dot-product orders.
    const float* m = projection.m;
    if (clipped) {
        const float inverse = 1.0f / (((v.y * m[7] + v.z * m[11]) + m[3] * v.x) + m[15]);
        return {(((v.x * m[0] + v.y * m[4]) + v.z * m[8]) + m[12]) * inverse,
                (((v.y * m[5] + v.z * m[9]) + m[1] * v.x) + m[13]) * inverse};
    }
    const float inverse = 1.0f / (((m[3] * v.x + m[11] * v.z) + m[7] * v.y) + m[15]);
    return {(((m[8] * v.z + m[4] * v.y) + m[0] * v.x) + m[12]) * inverse,
            (((m[1] * v.x + m[9] * v.z) + m[5] * v.y) + m[13]) * inverse};
}

int Pixel(float coordinate, int size)
{
    const float value = (coordinate * 0.5f + 0.5f) * static_cast<float>(size) - 0.5f;
#if defined(_M_IX86)
    int result;
    __asm {
        fld dword ptr [value]
        fistp dword ptr [result]
    }
    return result;
#else
    return static_cast<int>(std::nearbyint(value));
#endif
}

Rect IntersectRects(const Rect& a, const Rect& b)
{
    const int left = a.x > b.x ? a.x : b.x;
    const int bottom = a.y > b.y ? a.y : b.y;
    const int right = a.x + a.w < b.x + b.w ? a.x + a.w : b.x + b.w;
    const int top = a.y + a.h < b.y + b.h ? a.y + a.h : b.y + b.h;
    Rect result{left, bottom, right - left, top - bottom};
    // The retail intersection helper clears the opposite coordinate on a negative extent.
    if (result.h < 0) result.x = result.h = 0;
    if (result.w < 0) result.y = result.w = 0;
    return result;
}

float QuadExtent(const Camera* camera, bool horizontal, float depth)
{
#if defined(_M_IX86)
    // DrawScreenQuad uses the camera's x87 return directly, with no intermediate float store.
    void* getter = horizontal ? VolumeHorizontalFov : VolumeVerticalFov;
    float result;
    __asm {
        push camera
        call dword ptr [getter]
        add esp, 4
        fptan
        fstp st(0)
        fmul dword ptr [depth]
        fstp dword ptr [result]
    }
    return result;
#else
    const float angle = horizontal ? camera->GetHorizontalFOV() : camera->GetVerticalFOV();
    return static_cast<float>(std::tan(static_cast<double>(angle)) * depth);
#endif
}

}

Rect __cdecl VolumeMesh::CalculateSphereSize(ViewPort& port, bool extrude) const
{
    Camera* camera = port.GetCamera();
    Rect extents;
    port.GetExtents(extents);
    const float radius = sphere.radius;
    const Vector3 up = std::fabs(apex.z) < 0.99f ? Vector3{0, 0, 1} : Vector3{0, 1, 0};
    Vector3 right = Cross(apex, up);
    const volatile float inverse = StdMath::InvSqrt((right.x * right.x + right.y * right.y) + right.z * right.z);
    right = Scale(right, inverse);
    const Vector3 vertical = Cross(right, apex);
    const Vector3 extension = Scale(apex, extrude ? distance : 2 * radius);
    Vector3 corners[8];
    corners[0] = Subtract(Subtract(Subtract(sphere.center, Scale(apex, radius)), Scale(vertical, radius)),
                          Scale(right, radius));
    corners[1] = Add(corners[0], Scale(right, 2 * radius));
    corners[2] = Add(corners[1], Scale(vertical, 2 * radius));
    corners[3] = Add(corners[0], Scale(vertical, 2 * radius));
    constexpr float epsilon = 0.01f;
    for (int i = 0; i < 4; ++i) {
        const float delta = height - (extension.z + corners[i].z);
        if (delta > epsilon) {
            const float length = std::fabs(extension.z);
            if (delta > length - epsilon) {
                GeometryChunkDetail::CopyNormalX87(&corners[i + 4], reinterpret_cast<const unsigned char*>(&corners[i]));
            } else {
                corners[i + 4] = Add(corners[i], Scale(extension, (length - delta) / length));
            }
        } else {
            corners[i + 4] = Add(corners[i], extension);
        }
    }

    const float nearZ = -camera->GetNearClipDistance();
    const Matrix4& view = camera->GetViewTransform();
    bool inside = false, outside = false;
    for (auto& corner : corners) {
        corner = ViewTransform(view, corner);
        inside |= corner.z < nearZ - epsilon;
        outside |= corner.z > nearZ + epsilon;
    }
    const Matrix4 projection = camera->GetPerspectiveTransform();
    if (outside && !inside) return {};

    int minX = 0, minY = 0, maxX = 0, maxY = 0;
    bool first = true;
    const auto include = [&](const Vector2& point) {
        const int x = Pixel(point.x, extents.w);
        const int y = Pixel(point.y, extents.h);
        if (first) {
            minX = maxX = x;
            minY = maxY = y;
            first = false;
        } else {
            if (x < minX) minX = x;
            if (x >= maxX) maxX = x + 1;
            if (y < minY) minY = y;
            if (y >= maxY) maxY = y + 1;
        }
    };
    for (int i = 0; i < 8; ++i) {
        const auto& p = corners[i];
        if (!outside && inside) {
            include(Project(projection, p, false));
        } else if (p.z > nearZ + epsilon) {
            // Edges on each ring, then the edge joining the two rings. Near-plane points
            // are used directly, without applying the perspective transform again.
            const int neighbors[] = {(i & 4) + ((i + 3) & 3), (i & 4) + ((i + 1) & 3), i ^ 4};
            for (int neighbor : neighbors) {
                const auto& q = corners[neighbor];
                if (q.z < nearZ - epsilon) {
                    const float t = (nearZ - p.z) / (q.z - p.z);
                    include({(q.x - p.x) * t + p.x, p.y + (q.y - p.y) * t});
                }
            }
        } else if (p.z < nearZ - epsilon) {
            include(Project(projection, p, true));
        } else {
            include({p.x, p.y});
        }
    }
    Rect window = extents;
    port.WindowSpaceConvert(window);
    Rect result = IntersectRects(extents, {window.x + minX, window.y + minY, maxX - minX, maxY - minY});
    port.WindowSpaceConvert(result);
    return result;
}

void __cdecl VolumeMesh::DrawScreenQuad(ViewPort& port, Display* display) const
{
    VCall<void>(display, 0x50);
    const unsigned long red = Display::ConvertColor({1, 0, 0, 0.3f});
    Camera* camera = port.GetCamera();
    const float depth = (camera->GetFarClipDistance() + camera->GetNearClipDistance()) * 0.5f;
    const float x = QuadExtent(camera, true, depth);
    const float y = QuadExtent(camera, false, depth);
    struct Vertex { Vector3 position; unsigned long color; };
    static Vertex quad[4];
    quad[0] = {{-x, -y, -depth}, red};
    quad[1] = {{-x,  y, -depth}, red};
    quad[2] = {{ x,  y, -depth}, red};
    quad[3] = {{ x, -y, -depth}, red};
    static unsigned short indices[] = {0, 1, 2, 2, 3, 0};

    const DCull cull = display->GetCullMode();
    const bool alphaTest = display->GetAlphaTestMode();
    const bool blend = display->GetAlphaBlendMode();
    const bool lighting = display->GetLightingMode();
    const bool write = display->GetDepthWriteMode();
    const DFogMode fog = display->GetFogMode();
    display->SetFogMode(DFOG_NONE);
    VCall<void>(display, 0xac, false);
    display->SetLightingMode(false);
    display->SetAlphaTestMode(false);
    display->SetAlphaBlendMode(true);
    display->SetAlphaBlendFunction(Src::SRC_SRC_ALPHA, Dst::DST_ONE_MINUS_SRC_ALPHA);
    display->SetCullMode(DCULL_NONE);
    display->SetDepthWriteMode(false);
    display->SetDepthTestMode(false);
    static const VertexType* type;
    if (!type) type = VCall<const VertexType*>(display, 0x10c, 3);
    VCall<void>(display, 0x50);
    VCall<void>(display, 0xf0, type, 3, 2, quad, 4, indices, 6);
    display->SetStencilTestMode(false, false);
    display->SetCullMode(cull);
    display->SetDepthTestMode(true);
    display->SetDepthWriteMode(write);
    VCall<void>(display, 0xac, true);
    display->SetAlphaTestMode(alphaTest);
    display->SetAlphaBlendMode(blend);
    display->SetLightingMode(lighting);
    display->SetFogMode(fog);
}

}
