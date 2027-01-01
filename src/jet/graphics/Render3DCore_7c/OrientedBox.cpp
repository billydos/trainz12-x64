// Unit U1c of Render3DCore_7c: Jet::OrientedBox, transcribed from the TS12 assembly (addresses per member).
//
// Layout: centre Vector3 +0, three axes +0xc..+0x2c (each a Vector3), extents Vector3 +0x30; 0x3c bytes, no vftable.
// Ordinary members are __cdecl (this on the stack), constructors and operator= __thiscall, CalcLocalDir/Pos
// __thiscall (QBEX). Float copies the original makes through the x87 stack (fld/fstp) go through X87Copy so a
// signalling NaN is quieted the same way. Arithmetic that the original runs on the x87 stack at the CRT's 53-bit
// precision is done in double here and rounded once on the store; the remaining arithmetic is SSE single precision
// with the assembly's operand and grouping order.
#include <jet/Render3DCoreOrientedBox.h>
#include <jet/Render3DCoreSolids.h>

#include <cfloat>
#include <cmath>
#include <cstddef>
#include <cstring>

namespace Jet {

namespace {

using SolidsDetail::AddSS;
using SolidsDetail::MulSS;
using SolidsDetail::SubSS;
using SolidsDetail::X87Copy;

void X87CopyVec(Vector3& dst, const Vector3& src)
{
    X87Copy(dst.x, src.x);
    X87Copy(dst.y, src.y);
    X87Copy(dst.z, src.z);
}

// ---- small field views for classes owned by other streams ------------------------------------------------------

struct SphereFields {
    void* vftable;  // +0x00
    Vector3 center; // +0x04
    float radius;   // +0x10
    float radiusXY; // +0x14
};
static_assert(sizeof(SphereFields) == 0x18, "Sphere");

struct LineFields {
    void* vftable;  // +0x00
    Vector3 dir;    // +0x04
    Vector3 point;  // +0x10
};
struct LineSegmentFields {
    void* vftable;  // +0x00
    Vector3 dir;    // +0x04
    Vector3 point;  // +0x10
    Vector3 end;    // +0x1c
};
static_assert(sizeof(LineSegmentFields) == 0x28, "LineSegment");

// Eigen3's layout (include/jet/Math.h): matrix +0, diagonal +0x24, subdiagonal +0x30. The members are private, but
// IncreasingSort is public; a layout view is enough to hand the original's struct to it.
struct Eigen3Layout {
    float m[9];  // +0x00 (row-major; eigenvectors afterwards)
    float diag[3];
    float subd[3];
};
static_assert(sizeof(Eigen3Layout) == 0x3c, "Eigen3");

// Inverse of a row-major 3x3 in place, from the shared helper at 0x1004bf90 (SSE, exact operand order). The outputs
// are computed from the original entries; the helper stores them only at the end.
void Invert3x3(float* m)
{
    const float m0 = m[0], m1 = m[1], m2 = m[2], m3 = m[3], m4 = m[4], m5 = m[5], m6 = m[6], m7 = m[7], m8 = m[8];
    const float c00 = m4 * m8 - m5 * m7;
    const float c01 = -0.0f - (m1 * m8 - m2 * m7);
    const float c02 = m1 * m5 - m2 * m4;
    const float det = m0 * c00 + m6 * c02 + m3 * c01;
    const float inv = 1.0f / det;
    const float c10 = -0.0f - (m3 * m8 - m6 * m5);
    const float c11 = m0 * m8 - m6 * m2;
    const float c12 = -0.0f - (m0 * m5 - m3 * m2);
    const float c20 = m3 * m7 - m6 * m4;
    const float c21 = -0.0f - (m0 * m7 - m6 * m1);
    const float c22 = m0 * m4 - m3 * m1;
    m[0] = c00 * inv;
    m[1] = c01 * inv;
    m[2] = c02 * inv;
    m[3] = c10 * inv;
    m[4] = c11 * inv;
    m[5] = c12 * inv;
    m[6] = c20 * inv;
    m[7] = c21 * inv;
    m[8] = c22 * inv;
}

}  // namespace

// 0x10004fd0: identity? No: the body is a bare `ret`, every field keeps the caller's storage. (The original shares
// this empty constructor with AxisAlignedBox and several other classes.)
OrientedBox::OrientedBox()
{
}

// 0x100491b0: contiguous Vector3 array (stride 0xc).
OrientedBox::OrientedBox(unsigned int count, const Vector3* points)
{
    Init(static_cast<int>(count), VertexItemPtr<const Vector3, VIPConstHelper>{0xc, points});
}

// 0x100491e0: strided view.
OrientedBox::OrientedBox(unsigned int count, VertexItemPtr<const Vector3, VIPConstHelper> items)
{
    Init(static_cast<int>(count), items);
}

// 0x10049210: centre and extents are plain moves; the axes are copied through the x87 stack in this order.
OrientedBox::OrientedBox(const OrientedBox& o)
{
    center = o.center;
    extents = o.extents;
    for (int i = 0; i < 3; ++i) X87CopyVec(axis[i], o.axis[i]);
}

// 0x10049280: identity axes, centre = box.GetCenter(), extents = (max - min) * 0.5 (subtract, then multiply).
OrientedBox::OrientedBox(const AxisAlignedBox& box)
{
    axis[0] = Vector3{1.0f, 0.0f, 0.0f};
    axis[1] = Vector3{0.0f, 1.0f, 0.0f};
    axis[2] = Vector3{0.0f, 0.0f, 1.0f};
    center = box.GetCenter();
    extents = Vector3{(box.max.x - box.min.x) * 0.5f, (box.max.y - box.min.y) * 0.5f,
                      (box.max.z - box.min.z) * 0.5f};
}

// 0x100036c0: every field through fld/fstp, in offset order.
OrientedBox& OrientedBox::operator=(const OrientedBox& o)
{
    X87Copy(center.x, o.center.x);
    X87Copy(center.y, o.center.y);
    X87Copy(center.z, o.center.z);
    X87Copy(axis[0].x, o.axis[0].x);
    X87Copy(axis[0].y, o.axis[0].y);
    X87Copy(axis[0].z, o.axis[0].z);
    X87Copy(axis[1].x, o.axis[1].x);
    X87Copy(axis[1].y, o.axis[1].y);
    X87Copy(axis[1].z, o.axis[1].z);
    X87Copy(axis[2].x, o.axis[2].x);
    X87Copy(axis[2].y, o.axis[2].y);
    X87Copy(axis[2].z, o.axis[2].z);
    X87Copy(extents.x, o.extents.x);
    X87Copy(extents.y, o.extents.y);
    X87Copy(extents.z, o.extents.z);
    return *this;
}

// 0x10003480 (shared with AxisAlignedBox::SetMin and Plane::SetNormal)
void __cdecl OrientedBox::SetCenter(const Vector3& c)
{
    X87CopyVec(center, c);
}

// 0x1000b210 (shared body)
const Vector3& __cdecl OrientedBox::GetCenter() const
{
    return center;
}

// 0x10003740
void __cdecl OrientedBox::SetExtents(const Vector3& e)
{
    X87CopyVec(extents, e);
}

// 0x10003730
const Vector3& __cdecl OrientedBox::GetExtents() const
{
    return extents;
}

// 0x10003760 (shared with AxisAlignedBox::GetMax)
const Vector3* __cdecl OrientedBox::GetAxis() const
{
    return axis;
}

// 0x10003770
void __cdecl OrientedBox::SetAxis(const Vector3* axes)
{
    for (int i = 0; i < 9; ++i) X87Copy(reinterpret_cast<float*>(axis)[i], reinterpret_cast<const float*>(axes)[i]);
}

// 0x100037b0
void __cdecl OrientedBox::SetAxis(const Vector3& x, const Vector3& y, const Vector3& z)
{
    X87CopyVec(axis[0], x);
    X87CopyVec(axis[1], y);
    X87CopyVec(axis[2], z);
}

// 0x10003800: identity axes and zero centre/extents (plain stores, no x87)
void __cdecl OrientedBox::Zero()
{
    center = Vector3{0.0f, 0.0f, 0.0f};
    extents = Vector3{0.0f, 0.0f, 0.0f};
    axis[0] = Vector3{1.0f, 0.0f, 0.0f};
    axis[1] = Vector3{0.0f, 1.0f, 0.0f};
    axis[2] = Vector3{0.0f, 0.0f, 1.0f};
}

// 0x10003860: all three extents exactly zero (UCOMISS/JP; NaN is not empty)
bool __cdecl OrientedBox::IsEmpty() const
{
    return extents.x == 0.0f && extents.y == 0.0f && extents.z == 0.0f;
}

// 0x100038a0: axes and centre transformed by the transposed matrix (component order (y,z,x)), translation added
// last. Pure SSE in the original; the grouping is kept.
void __cdecl OrientedBox::Transform(const Matrix3& m, const Vector3& t)
{
    // Keep the destination of each MULSS/ADDSS: two NaNs select the first payload.
    auto rotate = [&](const Vector3& v, bool last) {
        return Vector3{
            AddSS(AddSS(MulSS(m.m[3], v.y), MulSS(v.z, m.m[6])), MulSS(v.x, m.m[0])),
            last ? AddSS(AddSS(MulSS(v.x, m.m[1]), MulSS(v.y, m.m[4])), MulSS(v.z, m.m[7]))
                 : AddSS(AddSS(MulSS(v.y, m.m[4]), MulSS(v.z, m.m[7])), MulSS(m.m[1], v.x)),
            AddSS(AddSS(MulSS(m.m[5], v.y), MulSS(m.m[8], v.z)), MulSS(v.x, m.m[2]))};
    };
    const Vector3 c = rotate(center, false);
    center = Vector3{AddSS(t.x, c.x), AddSS(t.y, c.y), AddSS(t.z, c.z)};
    for (int i = 0; i < 3; ++i) axis[i] = rotate(axis[i], i == 2);
}

// 0x1004a440: full Matrix4 (row-major; the upper 3x3 with translation at m[12..14]). Grouping per row as in the
// assembly.
void __cdecl OrientedBox::Transform(const Matrix4& m)
{
    const float cx = center.x, cy = center.y, cz = center.z;
    center.x = ((m.m[8] * cz + m.m[4] * cy) + m.m[0] * cx) + m.m[12];
    center.y = ((m.m[1] * cx + m.m[9] * cz) + m.m[5] * cy) + m.m[13];
    center.z = ((m.m[6] * cy + m.m[2] * cx) + m.m[10] * cz) + m.m[14];
    for (int i = 0; i < 3; ++i) {
        const float x = axis[i].x, y = axis[i].y, z = axis[i].z;
        if (i == 0) {
            axis[i].x = (m.m[4] * y + m.m[0] * x) + m.m[8] * z;
            axis[i].y = (m.m[1] * x + m.m[5] * y) + m.m[9] * z;
            axis[i].z = (m.m[10] * z + m.m[2] * x) + m.m[6] * y;
        } else if (i == 1) {
            axis[i].x = (m.m[4] * y + m.m[8] * z) + m.m[0] * x;
            axis[i].y = (m.m[5] * y + m.m[9] * z) + m.m[1] * x;
            axis[i].z = (m.m[2] * x + m.m[6] * y) + m.m[10] * z;
        } else {
            axis[i].x = (m.m[4] * y + m.m[8] * z) + m.m[0] * x;
            axis[i].y = (m.m[9] * z + m.m[5] * y) + m.m[1] * x;
            axis[i].z = (m.m[2] * x + m.m[10] * z) + m.m[6] * y;
        }
    }
}

// 0x10003af0: inverse transform (centre - t, then the transposed matrix; no translation for the axes).
void __cdecl OrientedBox::InverseTransform(const Matrix3& m, const Vector3& t)
{
    const float dx = SubSS(center.x, t.x), dy = SubSS(center.y, t.y), dz = SubSS(center.z, t.z);
    center.x = AddSS(AddSS(MulSS(m.m[0], dx), MulSS(dz, m.m[2])), MulSS(dy, m.m[1]));
    center.y = AddSS(AddSS(MulSS(m.m[3], dx), MulSS(m.m[5], dz)), MulSS(m.m[4], dy));
    center.z = AddSS(AddSS(MulSS(m.m[8], dz), MulSS(m.m[7], dy)), MulSS(dx, m.m[6]));
    for (Vector3& v : axis) {
        const float x = v.x, y = v.y, z = v.z;
        v.x = AddSS(AddSS(MulSS(y, m.m[1]), MulSS(z, m.m[2])), MulSS(x, m.m[0]));
        v.y = AddSS(AddSS(MulSS(y, m.m[4]), MulSS(z, m.m[5])), MulSS(m.m[3], x));
        v.z = AddSS(AddSS(MulSS(m.m[7], y), MulSS(m.m[8], z)), MulSS(x, m.m[6]));
    }
}

// 0x10003d20: in place, row by row; later rows use the already-updated earlier components and the original z.
void __thiscall OrientedBox::CalcLocalDir(const Vector3& dir, Vector3& out) const
{
    const float x0 = out.x, y0 = out.y, z0 = out.z;
    (void)dir;  // the original transforms the second argument in place and never reads the first
    const float nx = (axis[0].y * y0 + axis[0].z * z0) + axis[0].x * x0;
    const float ny = (axis[1].y * y0 + axis[1].z * z0) + axis[1].x * nx;
    const float nz = (axis[2].y * ny + axis[2].z * z0) + axis[2].x * nx;
    out = Vector3{nx, ny, nz};
}

// 0x10003db0
void __thiscall OrientedBox::CalcLocalPos(const Vector3& pos, Vector3& out) const
{
    const float dx = pos.x - center.x, dy = pos.y - center.y, dz = pos.z - center.z;
    out = Vector3{(axis[0].z * dz + axis[0].y * dy) + axis[0].x * dx,
                  (axis[1].z * dz + axis[1].y * dy) + axis[1].x * dx,
                  (axis[2].z * dz + axis[2].y * dy) + axis[2].x * dx};
}

// 0x10049780: eight corners in the AxisAlignedBox order, each centre + sx*axis0 + sy*axis1 + sz*axis2 with the
// assembly's per-coordinate ((c -/+ a) -/+ b) -/+ c grouping.
void __cdecl OrientedBox::CalcCorners(Vector3* corners) const
{
    const auto scaled = [](const Vector3& v, float s) {
        return Vector3{MulSS(v.x, s), MulSS(v.y, s), MulSS(v.z, s)};
    };
    const Vector3 a = scaled(axis[0], extents.x);
    const Vector3 b = scaled(axis[1], extents.y);
    const Vector3 c = scaled(axis[2], extents.z);
    const Vector3 minus{SubSS(center.x, a.x), SubSS(center.y, a.y), SubSS(center.z, a.z)};
    const Vector3 plus{AddSS(center.x, a.x), AddSS(center.y, a.y), AddSS(center.z, a.z)};
    const Vector3 xy[] = {
        {SubSS(minus.x, b.x), SubSS(minus.y, b.y), SubSS(minus.z, b.z)},
        {SubSS(plus.x, b.x), SubSS(plus.y, b.y), SubSS(plus.z, b.z)},
        {AddSS(plus.x, b.x), AddSS(plus.y, b.y), AddSS(plus.z, b.z)},
        {AddSS(minus.x, b.x), AddSS(minus.y, b.y), AddSS(minus.z, b.z)}};
    for (int i = 0; i < 4; ++i) {
        const auto& p = xy[i];
        corners[i] = Vector3{SubSS(p.x, c.x), SubSS(p.y, c.y), SubSS(p.z, c.z)};
        corners[i + 4] = Vector3{AddSS(p.x, c.x), AddSS(p.y, c.y), AddSS(p.z, c.z)};
    }
}

// 0x10049730: fit this box around both boxes' corners.
void __cdecl OrientedBox::Maximize(const OrientedBox& box)
{
    Vector3 corners[16];
    CalcCorners(corners);
    box.CalcCorners(corners + 8);
    Init(16, VertexItemPtr<const Vector3, VIPConstHelper>{0xc, corners});
}

// 0x100495f0: this box's corners plus the axis-aligned box's corners.
void __cdecl OrientedBox::Maximize(const AxisAlignedBox& box)
{
    Vector3 corners[16];
    CalcCorners(corners);
    box.CalcCorners(corners + 8);
    Init(16, VertexItemPtr<const Vector3, VIPConstHelper>{0xc, corners});
}

// 0x10049f40: mean, covariance eigenvectors, cross(normalised), project. Empty input gives the identity box.
void __cdecl OrientedBox::Init(int count, VertexItemPtr<const Vector3, VIPConstHelper> items)
{
    if (count == 0) {
        Zero();
        return;
    }
    const Vector3* base = items.data;
    const int stride = static_cast<int>(items.stride);

    // mean: the first point seeds the sum (through the x87 stack), the rest are added in order
    Vector3 sum;
    X87CopyVec(sum, *base);
    for (int i = 1; i < count; ++i) {
        const Vector3& p = *reinterpret_cast<const Vector3*>(reinterpret_cast<const char*>(base) + i * stride);
        sum.x = AddSS(p.x, sum.x);
        sum.y = AddSS(p.y, sum.y);
        // The unrolled retail loop adds Z point-first only on lanes 1 and 3.
        sum.z = (i & 1) && i <= (count - 1) / 4 * 4 ? AddSS(p.z, sum.z) : AddSS(sum.z, p.z);
    }
    const float invCount = 1.0f / static_cast<float>(count);
    center.x = sum.x * invCount;
    center.y = sum.y * invCount;
    center.z = sum.z * invCount;

    // covariance (symmetric, rows in this order); accumulated per point in float
    float cxx = 0.0f, cxy = 0.0f, cxz = 0.0f, cyy = 0.0f, czy = 0.0f, czz = 0.0f;
    for (int i = 0; i < count; ++i) {
        const Vector3& p = *reinterpret_cast<const Vector3*>(reinterpret_cast<const char*>(base) + i * stride);
        const float dx = SubSS(p.x, center.x), dy = SubSS(p.y, center.y), dz = SubSS(p.z, center.z);
        cxx = AddSS(MulSS(dx, dx), cxx);
        cxy = AddSS(MulSS(dx, dy), cxy);
        cxz = AddSS(MulSS(dx, dz), cxz);
        cyy = AddSS(MulSS(dy, dy), cyy);
        czy = AddSS(MulSS(dz, dy), czy);
        czz = AddSS(MulSS(dz, dz), czz);
    }
    Eigen3Layout e;
    e.m[0] = cxx * invCount;
    e.m[1] = cxy * invCount;
    e.m[2] = cxz * invCount;
    e.m[3] = cxy * invCount;
    e.m[4] = cyy * invCount;
    e.m[5] = czy * invCount;
    e.m[6] = cxz * invCount;
    e.m[7] = czy * invCount;
    e.m[8] = czz * invCount;
    reinterpret_cast<Eigen3*>(&e)->IncreasingSort();
    // the original stores the eigenvector matrix transposed (columns become the axes)
    axis[0] = Vector3{e.m[0], e.m[3], e.m[6]};
    axis[1] = Vector3{e.m[1], e.m[4], e.m[7]};
    axis[2] = Vector3{e.m[2], e.m[5], e.m[8]};

    // third axis = cross(axis0, axis1), normalised by the module's own seed/LUT routine
    axis[2] = Vector3{SubSS(MulSS(axis[0].y, axis[1].z), MulSS(axis[0].z, axis[1].y)),
                      SubSS(MulSS(axis[1].x, axis[0].z), MulSS(axis[0].x, axis[1].z)),
                      SubSS(MulSS(axis[0].x, axis[1].y), MulSS(axis[1].x, axis[0].y))};
    SolidsDetail::Normalize(axis[2]);

    // project every point on the three axes, keep the min/max, recentre and set the extents
    auto project = [&](const Vector3& p, int k) {
        const float dx = SubSS(p.x, center.x), dy = SubSS(p.y, center.y), dz = SubSS(p.z, center.z);
        return AddSS(AddSS(MulSS(axis[k].z, dz), MulSS(axis[k].y, dy)), MulSS(axis[k].x, dx));
    };
    float lo[3], hi[3];
    for (int k = 0; k < 3; ++k) {
        const float v = project(*base, k);
        lo[k] = v;
        hi[k] = v;
    }
    for (int i = 1; i < count; ++i) {
        const Vector3& p = *reinterpret_cast<const Vector3*>(reinterpret_cast<const char*>(base) + i * stride);
        for (int k = 0; k < 3; ++k) {
            const float v = project(p, k);
            if (v < lo[k])
                lo[k] = v;
            else if (v > hi[k])
                hi[k] = v;
        }
    }
    const float m0 = AddSS(hi[0], lo[0]) * 0.5f;
    const float m1 = AddSS(hi[1], lo[1]) * 0.5f;
    const float m2 = AddSS(hi[2], lo[2]) * 0.5f;
    auto shift = [&](float a, float b, float c) {
        return AddSS(AddSS(MulSS(a, m0), MulSS(b, m1)), MulSS(c, m2));
    };
    center.x = AddSS(center.x, shift(axis[0].x, axis[1].x, axis[2].x));
    center.y = AddSS(center.y, shift(axis[0].y, axis[1].y, axis[2].y));
    center.z = AddSS(center.z, shift(axis[0].z, axis[1].z, axis[2].z));
    extents.x = SubSS(hi[0], lo[0]) * 0.5f;
    extents.y = SubSS(hi[1], lo[1]) * 0.5f;
    extents.z = SubSS(hi[2], lo[2]) * 0.5f;
}

// 0x1004b030: transform point and direction into the box's frame, then the axis-aligned slab test against
// [-extents, +extents].
bool __cdecl OrientedBox::GetMinMaxCollision(const Vector3& point, const Vector3& dir, float& tMin,
                                             float& tMax) const
{
    const float dx = point.x - center.x, dy = point.y - center.y, dz = point.z - center.z;
    const Vector3 lp{(axis[0].z * dz + axis[0].y * dy) + axis[0].x * dx,
                     (axis[1].z * dz + axis[1].y * dy) + axis[1].x * dx,
                     (axis[2].z * dz + axis[2].y * dy) + axis[2].x * dx};
    const Vector3 ld{(axis[0].y * dir.y + axis[0].z * dir.z) + axis[0].x * dir.x,
                     (axis[1].x * dir.x + axis[1].y * dir.y) + axis[1].z * dir.z,
                     (axis[2].x * dir.x + axis[2].y * dir.y) + axis[2].z * dir.z};
    const AxisAlignedBox local(Vector3{-0.0f - extents.x, -0.0f - extents.y, -0.0f - extents.z}, extents);
    return local.GetMinMaxCollision(lp, ld, tMin, tMax);
}

// 0x1004af00
bool __cdecl OrientedBox::TestCollision(const Line& line) const
{
    const LineFields* l = reinterpret_cast<const LineFields*>(&line);
    float tMin, tMax;
    return GetMinMaxCollision(l->point, l->dir, tMin, tMax);
}

// 0x1004af30
bool __cdecl OrientedBox::TestCollision(const Ray& ray) const
{
    const LineFields* l = reinterpret_cast<const LineFields*>(&ray);
    float tMin, tMax;
    if (!GetMinMaxCollision(l->point, l->dir, tMin, tMax)) return false;
    return !(0.0f > tMax);
}

// 0x1004af70
bool __cdecl OrientedBox::TestCollision(const LineSegment& segment) const
{
    const LineSegmentFields* s = reinterpret_cast<const LineSegmentFields*>(&segment);
    float tMin, tMax;
    if (!GetMinMaxCollision(s->point, s->dir, tMin, tMax)) return false;
    if (tMin < 0.0f) tMin = 0.0f;
    const float length = s->dir.z * (s->end.z - s->point.z) + s->dir.y * (s->end.y - s->point.y) +
                         s->dir.x * (s->end.x - s->point.x);
    if (length < tMax) tMax = length;
    return !(tMin > tMax);
}

// 0x1004f940 (shared): no implementation in TS12, answers false.
bool __cdecl OrientedBox::TestCollision(const Cylinder&) const
{
    return false;
}

// 0x1004f940
bool __cdecl OrientedBox::TestCollision(const Ellipsoid&) const
{
    return false;
}

// 0x1004a9a0: build the oriented box of the axis-aligned box and run the box-box test.
bool __cdecl OrientedBox::TestCollision(const AxisAlignedBox& box) const
{
    const OrientedBox other(box);
    return TestCollision(other);
}

// 0x1004a6d0: the sphere centre is taken into the box's frame with the inverse of the transposed axes matrix, then
// clamped against the extents (the (d +/- extent) comparisons keep the assembly's order).
bool __cdecl OrientedBox::TestCollision(const Sphere& sphere) const
{
    const SphereFields* s = reinterpret_cast<const SphereFields*>(&sphere);
    const Vector3* a = axis;
    float tm[9] = {a[0].x, a[1].x, a[2].x, a[0].y, a[1].y, a[2].y, a[0].z, a[1].z, a[2].z};
    Invert3x3(tm);

    auto apply = [&](const Vector3& v) {
        return Vector3{(tm[1] * v.y + tm[2] * v.z) + tm[0] * v.x, (tm[5] * v.z + tm[4] * v.y) + tm[3] * v.x,
                       (tm[8] * v.z + tm[7] * v.y) + tm[6] * v.x};
    };
    const Vector3 u = apply(s->center);  // sphere centre in the box frame
    const Vector3 v = apply(center);     // box centre in the box frame (not zero for a skewed box)

    float dist2 = 0.0f;
    const float ex = extents.x, ey = extents.y, ez = extents.z;
    const float lo[3] = {v.x - ex, v.y - ey, v.z - ez};
    const float hi[3] = {ex + v.x, ey + v.y, ez + v.z};
    const float c[3] = {u.x, u.y, u.z};
    for (int i = 0; i < 3; ++i) {
        float t = 0.0f;
        if (!(lo[i] > c[i])) {
            if (c[i] > hi[i]) t = c[i] - hi[i];
        } else {
            t = c[i] - lo[i];
        }
        dist2 += t * t;
    }
    const float r2 = s->radius * s->radius;
    return r2 >= dist2;
}

// 0x1004a9d0: separating-axis test between two oriented boxes (15 axes). R[k][j] = axis_k . other.axis_j in the
// assembly's component orders; TB[k] = axis_k . (other.centre - centre).
bool __cdecl OrientedBox::TestCollision(const OrientedBox& o) const
{
    const float eA[3] = {extents.x, extents.y, extents.z};
    const float eB[3] = {o.extents.x, o.extents.y, o.extents.z};
    const float T[3] = {o.center.x - center.x, o.center.y - center.y, o.center.z - center.z};

    float TB[3];
    for (int k = 0; k < 3; ++k)
        TB[k] = (axis[k].z * T[2] + axis[k].y * T[1]) + axis[k].x * T[0];

    float R[3][3];
    for (int k = 0; k < 3; ++k) {
        const float ax = axis[k].x, ay = axis[k].y, az = axis[k].z;
        R[k][0] = (ax * o.axis[0].x + az * o.axis[0].z) + ay * o.axis[0].y;
        R[k][1] = (az * o.axis[1].z + ay * o.axis[1].y) + ax * o.axis[1].x;
        R[k][2] = (az * o.axis[2].z + ay * o.axis[2].y) + ax * o.axis[2].x;
    }

    // The 15 axis tests run on the x87 stack in the original: doubles reproduce the 53-bit precision there, and the
    // comparisons use the same "JA only on a real greater" rule (unordered continues).
    for (int k = 0; k < 3; ++k) {
        const double lhs = fabs(R[k][2]) * eB[2] + fabs(R[k][1]) * eB[1] + fabs(R[k][0]) * eB[0] + eA[k];
        if (lhs < fabs(TB[k])) return false;
    }
    for (int k = 0; k < 3; ++k) {
        const double lhs = fabs(R[2][k]) * eA[2] + fabs(R[0][k]) * eA[0] + fabs(R[1][k]) * eA[1] + eB[k];
        const double rhs = fabs((TB[1] * R[1][k] + TB[2] * R[2][k]) + TB[0] * R[0][k]);
        if (lhs < rhs) return false;
    }

    const double a00 = fabs(R[0][0]), a01 = fabs(R[0][1]), a02 = fabs(R[0][2]);
    const double a10 = fabs(R[1][0]), a11 = fabs(R[1][1]), a12 = fabs(R[1][2]);
    const double a20 = fabs(R[2][0]), a21 = fabs(R[2][1]), a22 = fabs(R[2][2]);

    if (!(fabs(TB[2] * R[1][0] - TB[1] * R[2][0]) >
          eB[1] * a02 + eB[2] * a01 + eA[2] * a10 + eA[1] * a20)) {
        if (!(fabs(TB[2] * R[1][1] - TB[1] * R[2][1]) >
              eB[0] * a02 + eB[2] * a00 + eA[2] * a11 + eA[1] * a21)) {
            if ((!(fabs(TB[2] * R[1][2] - TB[1] * R[2][2]) >
                   eB[0] * a01 + eB[1] * a00 + eA[2] * a12 + eA[1] * a22)) &&
                (!(fabs(TB[0] * R[2][0] - TB[2] * R[0][0]) >
                   eB[2] * a11 + eB[1] * a12 + eA[0] * a20 + eA[2] * a00)) &&
                (!(fabs(TB[0] * R[2][1] - TB[2] * R[0][1]) >
                   eA[2] * a01 + eA[0] * a21 + eB[2] * a10 + eB[0] * a12))) {
                if ((eB[0] * a11 + eB[1] * a10 + eA[2] * a02 + a22 * eA[0] <
                     fabs(R[2][2] * TB[0] - TB[2] * R[0][2])) ||
                    (eB[2] * a21 + eB[1] * a22 + eA[1] * a00 + eA[0] * a10 <
                     fabs(TB[1] * R[0][0] - TB[0] * R[1][0])) ||
                    (eB[0] * a22 + eB[2] * a20 + eA[1] * a01 + eA[0] * a11 <
                     fabs(TB[1] * R[0][1] - TB[0] * R[1][1]))) {
                    return false;
                }
                if (!(fabs(TB[1] * R[0][2] - TB[0] * R[1][2]) >
                      eB[0] * a21 + eB[1] * a20 + eA[1] * a02 + eA[0] * a12))
                    return true;
            }
        }
    }
    return false;
}

}  // namespace Jet
