// Jet::Ellipsoid (U1d2): 0x38 bytes, vftable +0x00, Plane base (normal +0x04, d +0x10), centre +0x14,
// major +0x20, minor +0x24, up +0x28, point +0x2c.
#include <jet/Render3DCoreLines.h>
#include <jet/Render3DCorePlane.h>
#include <jet/Render3DCoreSolids.h>

namespace Jet {

namespace {

using SolidsDetail::AddSS;
using SolidsDetail::DivSS;
using SolidsDetail::MulSS;
using SolidsDetail::SubSS;

constexpr float kTolerance = 0.0001f;  // 0x1007d27c

Vector3 Difference(const Vector3& a, const Vector3& b)
{
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}

float DotZYX(const Vector3& a, const Vector3& b)
{
    return (a.z * b.z + a.y * b.y) + a.x * b.x;
}

Vector3 TransformPoint(const Matrix3& matrix, const Vector3& p)
{
    const float* m = matrix.m;
    return {(m[0] * p.x + m[1] * p.y) + m[2] * p.z,
            (m[3] * p.x + m[4] * p.y) + m[5] * p.z,
            (m[6] * p.x + m[7] * p.y) + m[8] * p.z};
}

Vector3 TransformPlaneVector(const Matrix3& matrix, const Vector3& p)
{
    const float* m = matrix.m;
    return {(m[2] * p.z + m[1] * p.y) + m[0] * p.x,
            (m[5] * p.z + m[3] * p.x) + m[4] * p.y,
            (m[8] * p.z + m[6] * p.x) + m[7] * p.y};
}

bool WithinUnit(float distance)
{
    if (distance < 0.0f)
        distance = -0.0f - distance;
    return distance - 1.0f < kTolerance;
}

Vector3 CombinedAxis(Vector3 a, Vector3 b)
{
    SolidsDetail::Normalize(a);
    SolidsDetail::Normalize(b);
    const Vector3 sum{a.x + b.x, a.y + b.y, a.z + b.z};
    const Vector3 diff = Difference(a, b);
    return DotZYX(sum, sum) > DotZYX(diff, diff) ? sum : diff;
}

Vector3 MinorAxis(const Ellipsoid& e)
{
    // Unlike the major axis, this cross product uses the absolute point.
    const Vector3& n = e.normal;
    const Vector3& p = e.point;
    return {p.z * n.y - p.y * n.z, p.x * n.z - n.x * p.z, n.x * p.y - p.x * n.y};
}

float CombinedRadius(const Vector3& axis, float a, float b)
{
    const double axisLength = SolidsDetail::Length(axis);
#if defined(_M_IX86)
    float result;
    __asm {
        fld dword ptr [b]
        fadd dword ptr [a]
        fmul qword ptr [axisLength]
        fstp dword ptr [result]
    }
    return result;
#else
    return static_cast<float>(axisLength * (static_cast<double>(b) + a));
#endif
}

}  // namespace

Ellipsoid::Ellipsoid()
{
    normal = Vector3{0.0f, 1.0f, 0.0f};
    d = 1.0f;
    center = Vector3{0.0f, 0.0f, 0.0f};
    major = 0.0f;
    minor = 0.0f;
    up = 0.0f;
    point = Vector3{0.0f, 0.0f, 0.0f};
}

Ellipsoid::Ellipsoid(const Vector3& center_, float major_, float minor_, float up_, const Plane& plane,
                     const Vector3& point_)
{
    SolidsDetail::X87Copy(normal.x, plane.normal.x);
    SolidsDetail::X87Copy(normal.y, plane.normal.y);
    SolidsDetail::X87Copy(normal.z, plane.normal.z);
    SolidsDetail::X87Copy(d, plane.d);
    center.x = center_.x;
    center.y = center_.y;
    center.z = center_.z;
    point.x = point_.x;
    point.y = point_.y;
    point.z = point_.z;
    major = major_;
    minor = minor_;
    up = up_;
}

Ellipsoid::Ellipsoid(const Ellipsoid& ellipsoid)
{
    SolidsDetail::X87Copy(normal.x, ellipsoid.normal.x);
    SolidsDetail::X87Copy(normal.y, ellipsoid.normal.y);
    SolidsDetail::X87Copy(normal.z, ellipsoid.normal.z);
    SolidsDetail::X87Copy(d, ellipsoid.d);
    center.x = ellipsoid.center.x;
    center.y = ellipsoid.center.y;
    center.z = ellipsoid.center.z;
    SolidsDetail::X87Copy(major, ellipsoid.major);
    SolidsDetail::X87Copy(minor, ellipsoid.minor);
    SolidsDetail::X87Copy(up, ellipsoid.up);
    point.x = ellipsoid.point.x;
    point.y = ellipsoid.point.y;
    point.z = ellipsoid.point.z;
}

Ellipsoid& Ellipsoid::operator=(const Ellipsoid& ellipsoid)
{
    SolidsDetail::X87Copy(normal.x, ellipsoid.normal.x);
    SolidsDetail::X87Copy(normal.y, ellipsoid.normal.y);
    SolidsDetail::X87Copy(normal.z, ellipsoid.normal.z);
    SolidsDetail::X87Copy(d, ellipsoid.d);
    SolidsDetail::X87Copy(center.x, ellipsoid.center.x);
    SolidsDetail::X87Copy(center.y, ellipsoid.center.y);
    SolidsDetail::X87Copy(center.z, ellipsoid.center.z);
    SolidsDetail::X87Copy(major, ellipsoid.major);
    SolidsDetail::X87Copy(minor, ellipsoid.minor);
    SolidsDetail::X87Copy(up, ellipsoid.up);
    SolidsDetail::X87Copy(point.x, ellipsoid.point.x);
    SolidsDetail::X87Copy(point.y, ellipsoid.point.y);
    SolidsDetail::X87Copy(point.z, ellipsoid.point.z);
    return *this;
}

const Vector3& __cdecl Ellipsoid::GetCenter() const
{
    return center;
}

float __cdecl Ellipsoid::GetMajor() const
{
    return major;
}

float __cdecl Ellipsoid::GetMinor() const
{
    return minor;
}

float __cdecl Ellipsoid::GetUp() const
{
    return up;
}

// 0x100244e0: align the normal about X and Z, then the point about Y. TS12 scales the saved
// first rotation, not the transpose of the final one. Keep the zero products for non-finite axes.
Matrix3 __cdecl Ellipsoid::GetMatrix() const
{
    Vector3 n = normal;
    Vector3 p = Difference(point, center);
    Vector3 yz{0.0f, normal.y, normal.z};
    SolidsDetail::Normalize(n);
    SolidsDetail::Normalize(p);
    SolidsDetail::Normalize(yz);

    const float negZ = SubSS(-0.0f, yz.z);
    const float nx = AddSS(MulSS(AddSS(n.z, n.y), 0.0f), n.x);
    const float ny = AddSS(AddSS(MulSS(n.z, yz.z), MulSS(n.y, yz.y)), MulSS(n.x, 0.0f));
    const float px = AddSS(MulSS(AddSS(p.y, p.z), 0.0f), p.x);
    const float py = AddSS(AddSS(MulSS(p.y, yz.y), MulSS(p.z, yz.z)), MulSS(p.x, 0.0f));
    const float pz = AddSS(AddSS(MulSS(p.y, negZ), MulSS(p.z, yz.y)), MulSS(p.x, 0.0f));
    const float negX = SubSS(-0.0f, nx);
    const float ux = AddSS(AddSS(MulSS(ny, px), MulSS(negX, py)), MulSS(pz, 0.0f));
    const float uz = AddSS(MulSS(AddSS(py, px), 0.0f), pz);
    const float negU = SubSS(-0.0f, uz);

    Matrix3 first, rotation;
    for (int i = 0; i < 3; ++i) {
        const float x = i == 0 ? 1.0f : 0.0f;
        const float y = i == 1 ? 1.0f : 0.0f;
        const float z = i == 2 ? 1.0f : 0.0f;
        const float ry = AddSS(AddSS(MulSS(z, yz.z), MulSS(y, yz.y)), 0.0f);
        const float rz = AddSS(AddSS(MulSS(negZ, y), MulSS(z, yz.y)), 0.0f);
        first.m[i] = x;
        first.m[i + 3] = ry;
        first.m[i + 6] = rz;

        const float sx = AddSS(AddSS(MulSS(negX, ry), MulSS(ny, x)), MulSS(rz, 0.0f));
        const float sy = AddSS(AddSS(MulSS(ny, ry), MulSS(x, nx)), MulSS(rz, 0.0f));
        const float sz = AddSS(MulSS(AddSS(ry, x), 0.0f), rz);
        const float a = MulSS(uz, sz);
        const float b = MulSS(sx, ux);
        rotation.m[i] = AddSS(i == 2 ? AddSS(b, a) : AddSS(a, b), MulSS(sy, 0.0f));
        rotation.m[i + 3] = AddSS(MulSS(AddSS(sz, sx), 0.0f), sy);
        rotation.m[i + 6] = AddSS(AddSS(MulSS(negU, sx), MulSS(sz, ux)), MulSS(sy, 0.0f));
    }

    const float scale[] = {DivSS(1.0f, major), DivSS(1.0f, up), DivSS(1.0f, minor)};
    Matrix3 result;
    for (int row = 0; row < 3; ++row) {
        const int base = 3 * row;
        const float x = MulSS(first.m[base], scale[row]);
        const float y = MulSS(first.m[base + 1], scale[row]);
        const float z = MulSS(first.m[base + 2], scale[row]);
        for (int col = 0; col < 3; ++col) {
            const float a = MulSS(x, rotation.m[col]);
            const float b = MulSS(y, rotation.m[col + 3]);
            const float c = MulSS(z, rotation.m[col + 6]);
            result.m[base + col] = row == 0 ? AddSS(AddSS(a, c), b) : AddSS(AddSS(c, b), a);
        }
    }
    return result;
}

void __cdecl Ellipsoid::SetCenter(const Vector3& center_)
{
    SolidsDetail::X87Copy(center.x, center_.x);
    SolidsDetail::X87Copy(center.y, center_.y);
    SolidsDetail::X87Copy(center.z, center_.z);
}

void __cdecl Ellipsoid::SetMajor(float major_)
{
    major = major_;
}

void __cdecl Ellipsoid::SetMinor(float minor_)
{
    minor = minor_;
}

void __cdecl Ellipsoid::SetUp(float up_)
{
    up = up_;
}

bool __cdecl Ellipsoid::TestCollision(const AxisAlignedBox&) const
{
    return false;
}

bool __cdecl Ellipsoid::TestCollision(const Ellipsoid& ellipsoid) const
{
    // 0x10025420 computes both transforms and the combined point test, then clears AL at 0x10025a1c.
    (void)GetMatrix();
    Ellipsoid combined;
    combined.point = CombinedAxis(Difference(point, center), Difference(ellipsoid.point, ellipsoid.center));
    combined.major = CombinedRadius(combined.point, major, ellipsoid.major);
    combined.normal = CombinedAxis(normal, ellipsoid.normal);
    combined.up = CombinedRadius(combined.normal, up, ellipsoid.up);
    const Vector3 minorAxis = CombinedAxis(MinorAxis(*this), MinorAxis(ellipsoid));
    combined.center = center;
    combined.d = DotZYX(center, combined.normal);
    combined.minor = CombinedRadius(minorAxis, minor, ellipsoid.minor);
    (void)combined.TestCollision(ellipsoid.center);
    return false;
}

bool __cdecl Ellipsoid::TestCollision(const Cylinder&) const
{
    return false;
}

bool __cdecl Ellipsoid::TestCollision(const Sphere& sphere) const
{
    // 0x10025270: expand all three radii, then transform the sphere centre in y, z, x order.
    Ellipsoid expanded;
    expanded.normal = normal;
    expanded.d = d;
    expanded.center = center;
    expanded.point = point;
    expanded.major = major + sphere.radius;
    expanded.minor = minor + sphere.radius;
    expanded.up = up + sphere.radius;
    const Matrix3 matrix = expanded.GetMatrix();
    const float* m = matrix.m;
    const Vector3 p = Difference(sphere.center, center);
    const Vector3 v{(m[1] * p.y + m[2] * p.z) + m[0] * p.x,
                    (m[5] * p.z + m[4] * p.y) + m[3] * p.x,
                    (m[8] * p.z + m[7] * p.y) + m[6] * p.x};
    return DotZYX(v, v) - 1.0f < kTolerance;
}

bool __cdecl Ellipsoid::TestCollision(const Plane& plane)
{
    // 0x10025070: transform a point on the plane and its normal without renormalising.
    const Matrix3 matrix = GetMatrix();
    const Vector3 p = TransformPlaneVector(matrix, Difference(plane.GetPoint(), center));
    const Vector3 n = TransformPlaneVector(matrix, plane.normal);
    return WithinUnit(((n.z + n.y) + n.x) * 0.0f - DotZYX(n, p));
}

bool __cdecl Ellipsoid::TestCollision(const Line& line)
{
    const Matrix3 matrix = GetMatrix();
    const float* m = matrix.m;
    const Vector3 p = TransformPoint(matrix, Difference(line.point, center));
    const Vector3& v = line.direction;
    const Vector3 dir{(v.y * m[1] + v.x * m[0]) + v.z * m[2],
                      (v.x * m[3] + v.z * m[5]) + v.y * m[4],
                      (v.x * m[6] + v.z * m[8]) + v.y * m[7]};
    return WithinUnit(Line(dir, p).Distance(Vector3{}));
}

bool __cdecl Ellipsoid::TestCollision(const Vector3& point)
{
    const Vector3 v = TransformPoint(GetMatrix(), Difference(point, center));
    return DotZYX(v, v) - 1.0f < kTolerance;
}

}  // namespace Jet
