// Render3DCore_7c wave 6: the remaining Camera paths.
//
// 0x10013ee0 GetRay: it first rebuilds cachedOrientation from the orientation quaternion (the same sequence as
// ResetView), then makes a ray whose direction is -forward in orthographic mode and
// sx*right + sy*up + near*(1,1,1) - near*forward in perspective/transition mode; the origin is the camera position
// (offset by sx*right + sy*up in orthographic mode). The direction is normalised with 0x10008b50.
//
// 0x10017320 (Camera const&, Matrix4 const&): copy the Camera-specific fields, transform the position and the six
// frustum planes by the matrix, refresh the cached view transform and premultiply it by the inverse matrix.
// The portal copies clip a screen rectangle or fit a frustum to four corners in source space.
#include "SimpleRemain.h"

#include <cstring>

namespace Jet {

namespace {

using namespace SolidsDetail;

// 0x10008e10: out = a + b, componentwise, a is ecx, b is edx.
void AddVector3(Vector3& out, const Vector3& a, const Vector3& b)
{
    out.x = AddSS(a.x, b.x);
    out.y = AddSS(a.y, b.y);
    out.z = AddSS(a.z, b.z);
}

// 0x10012bd0: transform a plane by a matrix. The normal is M^T * n; d' is the original's quadratic form
// ((d*nx + m12)*nx + (d*ny + m13)*ny) + (d*nz + m14)*nz (for a rotation this is d + t.n).
void TransformPlane(Plane& out, const Matrix4& m, const Plane& p)
{
    const float* M = m.m;
    const float nx = p.normal.x, ny = p.normal.y, nz = p.normal.z;
    out.normal.x = AddSS(AddSS(MulSS(ny, M[4]), MulSS(nz, M[8])), MulSS(nx, M[0]));
    out.normal.y = AddSS(AddSS(MulSS(nx, M[1]), MulSS(ny, M[5])), MulSS(nz, M[9]));
    out.normal.z = AddSS(AddSS(MulSS(nx, M[2]), MulSS(ny, M[6])), MulSS(nz, M[10]));
    const float sx = MulSS(AddSS(MulSS(p.d, out.normal.x), M[12]), out.normal.x);
    const float sy = MulSS(AddSS(MulSS(p.d, out.normal.y), M[13]), out.normal.y);
    const float sz = MulSS(AddSS(MulSS(p.d, out.normal.z), M[14]), out.normal.z);
    out.d = AddSS(AddSS(sy, sz), sx);
}

Vector3 Difference(const Vector3& a, const Vector3& b)
{
    return {SubSS(a.x, b.x), SubSS(a.y, b.y), SubSS(a.z, b.z)};
}

float DotXZY(const Vector3& a, const Vector3& b)
{
    return AddSS(AddSS(MulSS(a.x, b.x), MulSS(a.z, b.z)), MulSS(a.y, b.y));
}

float Det(float a, float b, float c, float d)
{
    return SubSS(MulSS(a, b), MulSS(c, d));
}

// Each inlined cross product has its own MULSS operand order (observable for two different NaNs).
Vector3 EdgeCross(const Vector3& a, const Vector3& b, int edge, bool transformPlanes)
{
    if (transformPlanes) {
        if (edge == 0)
            return {Det(b.z, a.y, b.y, a.z), Det(b.x, a.z, a.x, b.z), Det(a.x, b.y, b.x, a.y)};
        if (edge == 3)
            return {Det(a.y, b.z, a.z, b.y), Det(a.z, b.x, a.x, b.z), Det(a.x, b.y, a.y, b.x)};
    } else {
        if (edge == 1)
            return {Det(a.y, b.z, b.y, a.z), Det(b.x, a.z, a.x, b.z), Det(b.y, a.x, b.x, a.y)};
        if (edge == 2)
            return {Det(a.y, b.z, b.y, a.z), Det(b.x, a.z, a.x, b.z), Det(a.x, b.y, a.y, b.x)};
    }
    if (edge == (transformPlanes ? 1 : 0))
        return {Det(b.z, a.y, b.y, a.z), Det(b.x, a.z, b.z, a.x), Det(b.y, a.x, b.x, a.y)};
    return {Det(b.z, a.y, b.y, a.z), Det(a.z, b.x, b.z, a.x), Det(b.y, a.x, a.y, b.x)};
}

// 0x182a0 keeps the four lengths and their sum in x87; 0x19070 rounds the inverse roots before scaling.
float PortalDistance(const Vector3* r, bool transformPlanes)
{
    if (transformPlanes) {
        auto length = [](const Vector3& v) {
            const float s = AddSS(AddSS(MulSS(v.z, v.z), MulSS(v.y, v.y)), MulSS(v.x, v.x));
            return MulSS(StdMath::InvSqrt(s), s);
        };
        const float s = AddSS(AddSS(MulSS(r[0].x, r[0].x), MulSS(r[0].y, r[0].y)), MulSS(r[0].z, r[0].z));
        const float sum = AddSS(AddSS(length(r[3]), length(r[2])), length(r[1]));
        return MulSS(AddSS(sum, MulSS(s, StdMath::InvSqrt(s))), 0.25f);
    }

    const double d0 = Length({r[0].y, r[0].z, r[0].x});
    const double d1 = Length({r[1].z, r[1].y, r[1].x});
    const double d2 = Length({r[2].y, r[2].x, r[2].z});
    const double d3 = Length({r[3].x, r[3].z, r[3].y});
#if defined(_M_IX86)
    static const float quarter = 0.25f;
    float result;
    __asm {
        fld qword ptr [d3]
        fadd qword ptr [d2]
        fadd qword ptr [d1]
        fadd qword ptr [d0]
        fmul dword ptr [quarter]
        fstp dword ptr [result]
    }
    return result;
#else
    return static_cast<float>((d3 + d2 + d1 + d0) * 0.25);
#endif
}

// 0x19070 inlines the plane transform with different sum orders for the edges and caps.
void TransformPortalPlane(Plane& out, const Matrix4& transform, int index, const Vector3& n, float d)
{
    const float* m = transform.m;
    auto component = [&](int i) {
        const float x = i == 0 && index != 5 ? MulSS(m[i], n.x) : MulSS(n.x, m[i]);
        const float y = MulSS(n.y, m[4 + i]);
        const float z = MulSS(n.z, m[8 + i]);
        if (index == 5) return AddSS(AddSS(x, z), y);
        if (index == 0 || index == 4) return AddSS(AddSS(x, y), z);
        return AddSS(AddSS(y, z), x);
    };
    const Vector3 v{component(0), component(1), component(2)};
    auto scale = [&](float t) { return index == 5 ? MulSS(d, t) : MulSS(t, d); };
    const float x = MulSS(AddSS(scale(v.x), m[12]), v.x);
    const float y = MulSS(v.y, AddSS(m[13], scale(v.y)));
    const float z = MulSS(v.z, AddSS(m[14], scale(v.z)));
    out.normal = v;
    out.d = index == 1 || index >= 4 ? AddSS(AddSS(x, z), y) : AddSS(AddSS(z, y), x);
}

}  // namespace

namespace CameraDetail {

using namespace SolidsDetail;

// 0x10010930: perspective divide of matrix * (x, y, z, 1). Row-vector layout: the translation is the fourth
// column (m[12..14]), w is m[3]*x + m[7]*y + m[11]*z + m[15].
Vector3 TransformPoint(const Matrix4& m, const Vector3& v)
{
    const float* M = m.m;
    float x = AddSS(MulSS(M[8], v.z), MulSS(M[4], v.y));
    x = AddSS(x, MulSS(M[0], v.x));
    x = AddSS(x, M[12]);
    float y = AddSS(MulSS(M[9], v.z), MulSS(M[1], v.x));
    y = AddSS(y, MulSS(M[5], v.y));
    y = AddSS(y, M[13]);
    float z = AddSS(MulSS(M[10], v.z), MulSS(M[2], v.x));
    z = AddSS(z, MulSS(M[6], v.y));
    z = AddSS(z, M[14]);
    float w = AddSS(MulSS(M[11], v.z), MulSS(M[3], v.x));
    w = AddSS(w, MulSS(M[7], v.y));
    w = AddSS(w, M[15]);
    const float inv = DivSS(1.0f, w);
    Vector3 out;
    out.x = MulSS(x, inv);
    out.y = MulSS(y, inv);
    out.z = MulSS(z, inv);
    return out;
}

// 0x1001ab30: out = a * b, row-major 4x4. The original's term order and left-associative grouping per element
// are kept (they differ from a plain nested loop, which matters in the last bits).
Matrix4 MultiplyMatrix(const Matrix4& a, const Matrix4& b)
{
    const float* A = a.m;
    const float* B = b.m;
    auto sum4 = [](float a0, float a1, float a2, float a3) { return AddSS(AddSS(AddSS(a0, a1), a2), a3); };
    Matrix4 out;
    for (int col = 0; col < 4; ++col) {
        out.m[col] = sum4(MulSS(A[1], B[4 + col]), MulSS(A[3], B[12 + col]),
                          MulSS(A[2], B[8 + col]), MulSS(A[0], B[col]));
        // Only rows 1..3 use B as the first operand in the final product (NaN payload selection).
        for (int row = 4; row < 16; row += 4)
            out.m[row + col] = sum4(MulSS(A[row + 3], B[12 + col]), MulSS(A[row + 2], B[8 + col]),
                                    MulSS(A[row], B[col]), MulSS(B[4 + col], A[row + 1]));
    }
    return out;
}

// The orientation block of ResetView/GetRay, in the original's exact SSE order.
void BuildCachedOrientation(Matrix3& orientation, const Quaternion& q)
{
    const float x = q.x, y = q.y, z = q.z, w = q.w;
    const float z2 = MulSS(z, 2.0f), y2 = MulSS(y, 2.0f);
    const float xx = MulSS(x, MulSS(x, 2.0f));
    const float yy = MulSS(y, y2), zz = MulSS(z, z2);
    const float xy = MulSS(x, y2), xz = MulSS(x, z2);
    const float yz = MulSS(y, z2);
    const float wx = MulSS(w, MulSS(x, 2.0f)), wy = MulSS(w, y2), wz = MulSS(w, z2);
    orientation.m[0] = SubSS(1.0f, AddSS(zz, yy));
    orientation.m[1] = AddSS(wz, xy);
    orientation.m[2] = SubSS(xz, wy);
    orientation.m[3] = SubSS(xy, wz);
    orientation.m[4] = SubSS(1.0f, AddSS(zz, xx));
    orientation.m[5] = AddSS(wx, yz);
    orientation.m[6] = AddSS(wy, xz);
    orientation.m[7] = SubSS(yz, wx);
    orientation.m[8] = SubSS(1.0f, AddSS(yy, xx));
}

}  // namespace CameraDetail

Ray __cdecl Camera::GetRay(float x, float y) const
{
    Camera& self = *const_cast<Camera*>(this);
    CameraDetail::BuildCachedOrientation(self.cachedOrientation, OriRef());
    const float* m = self.cachedOrientation.m;
    const Vector3& position = PosRef();

    Ray ray;
    if (projectionMode == ORTHOGRAPHIC) {
        ray.direction.x = SubSS(-0.0f, m[6]);
        ray.direction.y = SubSS(-0.0f, m[7]);
        ray.direction.z = SubSS(-0.0f, m[8]);
        const float sx = MulSS(SubSS(x, 0.5f), self.width2);
        const float sy = MulSS(SubSS(0.5f, y), self.height2);
        Vector3 offset;
        offset.x = AddSS(AddSS(MulSS(m[3], sy), MulSS(m[0], sx)), MulSS(m[6], 0.0f));
        offset.y = AddSS(AddSS(MulSS(m[4], sy), MulSS(m[1], sx)), MulSS(m[7], 0.0f));
        offset.z = AddSS(AddSS(MulSS(m[5], sy), MulSS(m[2], sx)), MulSS(m[8], 0.0f));
        AddVector3(ray.point, offset, position);
    } else if (projectionMode == PERSPECTIVE || projectionMode == TRANSITION) {
        const float sx = MulSS(SubSS(x, 0.5f), self.width);
        const float sy = MulSS(SubSS(0.5f, y), self.height);
        const float rx = AddSS(MulSS(m[0], sx), MulSS(m[3], sy));
        const float ry = AddSS(MulSS(m[1], sx), MulSS(m[4], sy));
        const float rz = AddSS(MulSS(m[2], sx), MulSS(m[5], sy));
        const float nx = MulSS(SubSS(-0.0f, m[6]), self.close);
        const float ny = MulSS(SubSS(-0.0f, m[7]), self.close);
        const float nz = MulSS(SubSS(-0.0f, m[8]), self.close);
        ray.direction.x = AddSS(nx, rx);
        ray.direction.y = AddSS(ny, ry);
        ray.direction.z = AddSS(nz, rz);
        X87Copy(ray.point.x, position.x);
        X87Copy(ray.point.y, position.y);
        X87Copy(ray.point.z, position.z);
    }
    Normalize(ray.direction);
    return ray;
}

void Camera::CopyPortalState(const Camera& o, bool copyMatrices)
{
    X87Copy(transition, o.transition);
    X87Copy(width, o.width);
    X87Copy(height, o.height);
    X87Copy(width2, o.width2);
    X87Copy(height2, o.height2);
    X87Copy(distant, o.distant);
    X87Copy(sx, o.sx);
    X87Copy(sy, o.sy);
    projectionMode = o.projectionMode;
    if (copyMatrices) {
        std::memcpy(&cachedViewTransform, &o.cachedViewTransform, sizeof cachedViewTransform);
        std::memcpy(&globalViewTransform, &o.globalViewTransform, sizeof globalViewTransform);
    }
    std::memcpy(&cachedOrientation, &o.cachedOrientation, sizeof cachedOrientation);
    dirtyViewTransform = o.dirtyViewTransform;
    dirtyGlobalTransform = o.dirtyGlobalTransform;
    dirtyViewCone = o.dirtyViewCone;
    scene = o.scene;
}

void Camera::SetWarpedView(const Camera& o, const Matrix4& transform)
{
    const Matrix4& view = o.GetCellSpaceViewTransform();
    Matrix4 inverse = transform;
    inverse.Invert();
    const Matrix4 result = CameraDetail::MultiplyMatrix(inverse, view);
    for (int i = 0; i < 16; ++i) X87Copy(cachedViewTransform.m[i], result.m[i]);
    dirtyViewTransform = 0;
    dirtyViewCone = 0;
}

// 0x10017320: copy + cell-space transform.
Camera::Camera(const Camera& o, const Matrix4& transform) : Particle()
{
    CopyPortalState(o, true);
    X87Copy(close, o.close);
    reflectionCull = o.reflectionCull;
    PosRef() = CameraDetail::TransformPoint(transform, o.PosRef());
    for (int i = 0; i < 6; ++i) TransformPlane(frustum[i], transform, o.frustum[i]);
    SetWarpedView(o, transform);
}

// 0x10017650: the bounds are in [-1,1]. Outside edges retain their source normals, not their distances.
Camera::Camera(const Camera& o, const Vector2& min, const Vector2& max, const Vector3& position, float nearDistance)
{
    CopyPortalState(o, true);
    close = nearDistance;
    AddVector3(PosRef(), position, o.PosRef());
    const float* m = cachedOrientation.m;
    const Vector3 right{m[0], m[1], m[2]}, up{m[3], m[4], m[5]};
    const Vector3 forward{SubSS(-0.0f, m[6]), SubSS(-0.0f, m[7]), SubSS(-0.0f, m[8])};
    auto alongView = [&](float distance) {
        return Vector3{MulSS(forward.x, distance), MulSS(forward.y, distance), MulSS(forward.z, distance)};
    };
    const Vector3 center = alongView(o.close);
    auto side = [&](int index, float bound, bool outside, const Vector3& axis, const Vector3& edge) {
        Plane& plane = frustum[index];
        if (outside) {
            plane.normal = o.frustum[index].normal;
        } else {
            const float extent = index > 2 ? o.GetRelevantHeight() : o.GetRelevantWidth();
            const float offset = MulSS(MulSS(bound, extent), 0.5f);
            const Vector3 ray{AddSS(MulSS(offset, axis.x), center.x), AddSS(center.y, MulSS(axis.y, offset)),
                              AddSS(center.z, MulSS(axis.z, offset))};
            const bool reverse = index == 2 || index == 4;
            auto cross = [reverse](float a, float b, float c, float d) {
                return reverse ? Det(c, d, a, b) : Det(a, b, c, d);
            };
            plane.normal = {cross(ray.y, edge.z, ray.z, edge.y), cross(ray.z, edge.x, edge.z, ray.x),
                            cross(edge.y, ray.x, ray.y, edge.x)};
            Normalize(plane.normal);
        }
        plane.d = DotXZY(plane.normal, PosRef());
    };
    side(3, max.y, max.y > 1.0f, up, right);
    side(4, min.y, min.y < -1.0f, up, right);
    side(2, max.x, max.x > 1.0f, right, up);
    side(1, min.x, min.x < -1.0f, right, up);

    auto cap = [&](int index, float distance) {
        Vector3 p;
        AddVector3(p, alongView(distance), PosRef());
        const Vector3& n = o.frustum[index].normal;
        frustum[index].normal = n;
        frustum[index].d = AddSS(AddSS(MulSS(n.z, p.z), MulSS(n.y, p.y)), MulSS(n.x, p.x));
    };
    cap(0, close);
    cap(5, distant);
    dirtyViewCone = 0;
}

void Camera::FitPortal(const Camera& o, const Vector3* points, const Matrix4* planeTransform)
{
    const bool warp = planeTransform != nullptr;
    const Vector3& eye = warp ? o.PosRef() : PosRef();
    Vector3 r[4];
    for (int i = 0; i < 4; ++i) r[i] = Difference(points[i], o.PosRef());

    constexpr int sides[] = {1, 3, 2, 4};
    for (int i = 0; i < 4; ++i) {
        const int index = sides[i];
        const Plane& source = o.frustum[index];
        // The closing edge uses two separate point tests: a coplanar endpoint does not count as behind.
        const bool behind = i == 3 ? source.WhichSide(points[0]) == BACK && source.WhichSide(points[3]) == BACK
                                   : source.WhichSide(2, points + i) == BACK;
        Vector3 n;
        if (behind) {
            n = source.normal;
        } else {
            n = EdgeCross(r[i], r[(i + 1) & 3], i, warp);
            if (!warp && i == 3) {
                Vector3 xzy{n.x, n.z, n.y};
                Normalize(xzy);
                n = {xzy.x, xzy.z, xzy.y};
            } else {
                Normalize(n);
            }
        }
        if (warp) {
            const float d = AddSS(AddSS(MulSS(n.y, eye.y), MulSS(n.z, eye.z)), MulSS(eye.x, n.x));
            TransformPortalPlane(frustum[index], *planeTransform, index, n, d);
        } else {
            frustum[index].normal = n;
            frustum[index].d = DotXZY(n, eye);
        }
    }

    close = PortalDistance(r, warp);
    const Vector3 a = Difference(r[1], r[0]), b = Difference(r[3], r[0]);
    const float nx = Det(a.y, b.z, a.z, b.y);
    if (warp) {
        Vector3 n{nx, Det(b.x, a.z, a.x, b.z), Det(a.x, b.y, b.x, a.y)};
        Normalize(n);
        const float d = AddSS(AddSS(MulSS(AddSS(r[0].x, eye.x), n.x), MulSS(n.z, AddSS(eye.z, r[0].z))),
                              MulSS(n.y, AddSS(eye.y, r[0].y)));
        TransformPortalPlane(frustum[0], *planeTransform, 0, n, d);
        TransformPortalPlane(frustum[5], *planeTransform, 5, o.frustum[5].normal, o.frustum[5].d);
    } else {
        Vector3 zyx{Det(b.y, a.x, a.y, b.x), Det(a.z, b.x, b.z, a.x), nx};
        Normalize(zyx);
        frustum[0].normal = {zyx.z, zyx.y, zyx.x};
        Vector3 p;
        AddVector3(p, r[0], eye);
        frustum[0].d = DotXZY(p, frustum[0].normal);
        const float* m = o.cachedOrientation.m;
        const Vector3 farOffset{MulSS(distant, SubSS(-0.0f, m[6])), MulSS(SubSS(-0.0f, m[7]), distant),
                                MulSS(SubSS(-0.0f, m[8]), distant)};
        AddVector3(p, farOffset, eye);
        frustum[5].normal = o.frustum[5].normal;
        frustum[5].d = DotXZY(p, frustum[5].normal);
    }
}

// 0x100182a0: only the eye moves; the global matrix is left untouched.
Camera::Camera(const Camera& o, const Vector3* points, const Matrix4& transform)
{
    CopyPortalState(o, false);
    reflectionCull = o.reflectionCull;
    PosRef() = CameraDetail::TransformPoint(transform, o.PosRef());
    FitPortal(o, points, nullptr);
    SetWarpedView(o, transform);
}

// 0x10019070: transform all six planes. The extra position parameter is not read.
Camera::Camera(const Camera& o, const Vector3* points, const Matrix4& transform, const Vector3&,
               bool reflection)
{
    CopyPortalState(o, true);
    reflectionCull = reflection;
    static Profile::Info info = {"Camera::Camera", "C:/src/trainz/candidate/ts12_sp1/Jet/Src/Jet/Render3DCore/Camera.cpp",
                                 0, 0, -1, 0x80000000, 0, 0};
    Profile profile(&info);
    FitPortal(o, points, &transform);
    SetWarpedView(o, transform);
    PosRef() = CameraDetail::TransformPoint(transform, o.PosRef());
}

}  // namespace Jet
