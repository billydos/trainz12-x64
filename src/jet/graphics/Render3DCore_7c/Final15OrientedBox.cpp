// Render3DCore_7c Final15: OrientedBox axis-angle search (TS12 61388).
#include "Final15.h"

#include <jet/Render3DCoreOrientedBox.h>

#include <cfloat>

namespace Jet::Final15 {
namespace {

using Items = VertexItemPtr<const Vector3, VIPConstHelper>;
constexpr float pi = 3.14159265358979323846f;
constexpr float upper[] = {pi, pi * 0.5f, pi};

// 0x4bf70 and 0x1f5c0. Only the stores round the x87 results to single precision.
void SinCos(float angle, float& sine, float& cosine)
{
    float* s = &sine;
    float* c = &cosine;
    __asm {
        fld angle
        fsincos
        mov eax, c
        fstp dword ptr [eax]
        mov eax, s
        fstp dword ptr [eax]
    }
}

float Root(float value)
{
    __asm {
        fld value
        fsqrt
        fstp value
    }
    return value;
}

struct Bounds {
    Vector3 low, high;

    static void Extend(float value, float& lo, float& hi)
    {
        if (value < lo) lo = value;
        else if (value > hi) hi = value;
    }
};

// 0x4b220 and 0x4b600 associate both the quaternion norm and the projections differently.
// Even the first point and the subsequent points use different addition orders.
template <bool finalBox, class Count>
Bounds Project(const float* angles, Count count, Items items, Vector3 (&axis)[3])
{
    float s0, c0, s1, c1, s, w;
    SinCos(angles[0], s0, c0);
    SinCos(angles[1], s1, c1);
    SinCos(angles[2] * 0.5f, s, w);
    float x = s * (s1 * c0);
    float y = (s1 * s0) * s;
    float z = s * c1;
    const float norm = finalBox ? x*x + w*w + z*z + y*y : z*z + y*y + x*x + w*w;
    const float scale = 1.0f / Root(norm);
    x *= scale;
    y *= scale;
    z *= scale;
    w *= scale;
    const float xx = x * 2.0f, yy = y * 2.0f, zz = z * 2.0f;
    const Vector3& a = axis[0] = {1.0f - (yy*y + zz*z), yy*x + zz*w, zz*x - yy*w};
    const Vector3& b = axis[1] = {yy*x - zz*w, 1.0f - (xx*x + zz*z), zz*y + xx*w};
    const Vector3& c = axis[2] = {yy*w + zz*x, zz*y - xx*w, 1.0f - (xx*x + yy*y)};

    const Vector3* p = items.data;
    const Vector3 first{a.z*p->z + a.y*p->y + a.x*p->x,
                        b.z*p->z + b.y*p->y + b.x*p->x,
                        finalBox ? c.z*p->z + c.y*p->y + c.x*p->x : c.y*p->y + c.x*p->x + c.z*p->z};
    Bounds result{first, first};
    for (Count i = 1; i < count; ++i) {
        p = reinterpret_cast<const Vector3*>(reinterpret_cast<const unsigned char*>(p) + items.stride);
        const float u = finalBox ? a.z*p->z + a.x*p->x + a.y*p->y : a.z*p->z + a.y*p->y + a.x*p->x;
        Bounds::Extend(u, result.low.x, result.high.x);
        Bounds::Extend(b.x*p->x + b.z*p->z + b.y*p->y, result.low.y, result.high.y);
        Bounds::Extend(c.x*p->x + c.z*p->z + c.y*p->y, result.low.z, result.high.z);
    }
    return result;
}

}  // namespace

// 0x4b220: the exported float is returned unrounded in ST(0).
// Keep both call boundaries: inlining the asm call lets MSVC retain live SSE operands across it.
__declspec(noinline) float __cdecl BoxVolume(const float* angles, unsigned int count, Items items)
{
    Vector3 axis[3];
    const Bounds b = Project<false>(angles, count, items, axis);
    const Vector3* lo = &b.low;
    const Vector3* hi = &b.high;
    __asm {
        mov eax, hi
        mov ecx, lo
        fld dword ptr [eax + 8]
        fsub dword ptr [ecx + 8]
        fld dword ptr [eax + 4]
        fsub dword ptr [ecx + 4]
        fmulp st(1), st
        fld dword ptr [eax]
        fsub dword ptr [ecx]
        fmulp st(1), st
    }
}

// 0x4b600: transpose the rotation to take the midpoint back to world coordinates.
void __cdecl MinimalBoxForAngles(void* self, int count, Items items, float* angles)
{
    Vector3 axis[3];
    const auto [lo, hi] = Project<true>(angles, count, items, axis);
    const float x = (hi.x + lo.x) * 0.5f, y = (hi.y + lo.y) * 0.5f, z = (hi.z + lo.z) * 0.5f;
    auto& box = *static_cast<OrientedBox*>(self);
    box.center = {axis[2].x*z + axis[1].x*y + axis[0].x*x,
                  axis[2].y*z + axis[1].y*y + axis[0].y*x,
                  axis[2].z*z + axis[1].z*y + axis[0].z*x};
    for (int i = 0; i < 3; ++i) box.axis[i] = axis[i];
    box.extents = {(hi.x - lo.x) * 0.5f, (hi.y - lo.y) * 0.5f, (hi.z - lo.z) * 0.5f};
}

namespace {

// The grid and midpoint tests compare the register value, but cache the rounded volume.
struct Measurement {
    float rounded;
    unsigned char exact[10];

    __declspec(noinline) Measurement(const float* angles, unsigned int count, Items items)
    {
        const Vector3* data = items.data;
        unsigned int stride = items.stride;
        unsigned char* raw = exact;
        float value;
        __asm {
            push data
            push stride
            push count
            push angles
            call BoxVolume
            add esp, 16
            mov eax, raw
            fst value
            fstp tbyte ptr [eax]
        }
        rounded = value;
    }

    bool Below(float limit) const
    {
        const unsigned char* raw = exact;
        bool result;
        __asm {
            mov eax, raw
            fld tbyte ptr [eax]
            fld limit
            fcomip st, st(1)
            fstp st(0)
            seta result
        }
        return result;
    }

    bool Convex(float left, float right) const
    {
        const unsigned char* raw = exact;
        bool result;
        __asm {
            fldz
            mov eax, raw
            fld tbyte ptr [eax]
            fadd st, st(0)
            fsubr left
            fadd right
            fcomip st, st(1)
            fstp st(0)
            seta result
        }
        return result;
    }
};

bool Converged(float left, float middle, float right)
{
    const float relative = 0.0002f, absolute = 1.0e-8f;
    bool result;
    __asm {
        fld right
        fsub left
        fabs
        fld middle
        fabs
        fmul relative
        fadd absolute
        fcomip st, st(1)
        fstp st(0)
        setae result
    }
    return result;
}

struct Sample {
    float t, value;
};

// 0x4c710: preserve the Jet allocation order, including the separately indexed direction rows.
struct Search {
    unsigned int count;
    Items items;
    float* current = static_cast<float*>(Alloc::New(3 * sizeof(float)));
    float* previous = static_cast<float*>(Alloc::New(3 * sizeof(float)));
    float* rows = static_cast<float*>(Alloc::New(12 * sizeof(float)));
    float** directions = static_cast<float**>(Alloc::New(4 * sizeof(float*)));
    float* trial = static_cast<float*>(Alloc::New(3 * sizeof(float)));
    const float* direction;
    Sample best;

    ~Search()
    {
        Alloc::Delete(current);
        Alloc::Delete(previous);
        Alloc::Delete(rows);
        Alloc::Delete(directions);
        Alloc::Delete(trial);
    }

    void Consider(Sample point)
    {
        if (point.value < best.value) best = point;
    }

    // 0x4d0f0
    float* At(float t)
    {
        for (int i = 0; i < 3; ++i) trial[i] = direction[i] * t + current[i];
        return trial;
    }

    Sample Evaluate(float t) { return {t, BoxVolume(At(t), count, items)}; }

    // 0x4c510: the last proposal is only considered if another iteration remains.
    void Parabola(Sample left, Sample middle, Sample right, int depth)
    {
        for (int step = 0; step < 8; ++step) {
            Consider(middle);
            if (Converged(left.t, middle.t, right.t)) return;
            const float dx0 = left.t - middle.t, dx1 = right.t - middle.t;
            const float a = (left.value - middle.value) * dx1;
            const float b = (right.value - middle.value) * dx0;
            const float denominator = a - b;
            if (denominator > -1.0e-8f && denominator < 1.0e-8f) return;
            const Sample next = Evaluate((a * dx1 - b * dx0) / denominator * 0.5f + middle.t);
            if (next.t < middle.t) {
                if (next.value < middle.value) {
                    right = middle;
                    middle = next;
                } else left = next;
            } else if (next.t > middle.t) {
                if (next.value < middle.value) {
                    left = middle;
                    middle = next;
                } else right = next;
            } else {
                Bracket(left, middle, depth);
                Bracket(middle, right, depth);
            }
        }
    }

    // 0x4c190 / 0x4c340: equal endpoints search both halves, left first.
    void Refine(Sample left, Sample middle, Sample right, int depth, bool convex)
    {
        if (left.value < right.value) {
            if (convex && middle.value < left.value) Parabola(left, middle, right, depth);
            else Bracket(left, middle, depth);
        } else if (right.value < left.value) {
            if (convex && middle.value < right.value) Parabola(left, middle, right, depth);
            else Bracket(middle, right, depth);
        } else {
            Bracket(left, middle, depth);
            Bracket(middle, right, depth);
        }
    }

    void Bracket(Sample left, Sample right, int depth)
    {
        Consider(left);
        Consider(right);
        if (!depth) return;
        const float t = (left.t + right.t) * 0.5f;
        const Measurement mid(At(t), count, items);
        Refine(left, {t, mid.rounded}, right, depth - 1, mid.Convex(left.value, right.value));
    }

    void Minimize(const float* dir)
    {
        // 0x4cd30: clip the line to the angle domain, always retaining t = 0.
        direction = dir;
        float lo = -FLT_MAX, hi = FLT_MAX;
        for (int i = 0; i < 3; ++i) {
            if (dir[i] == 0.0f) continue;
            const float inv = 1.0f / dir[i];
            const float a = inv * (0.0f - current[i]), b = inv * (upper[i] - current[i]);
            const float lower = dir[i] > 0.0f ? a : b;
            const float higher = dir[i] > 0.0f ? b : a;
            if (lower > lo) lo = lower;
            if (higher < hi) hi = higher;
        }
        if (lo > 0.0f) lo = 0.0f;
        if (hi < 0.0f) hi = 0.0f;
        best = {FLT_MAX, FLT_MAX};
        const Sample left = Evaluate(lo), middle = Evaluate(0.0f), right = Evaluate(hi);
        Consider(left);
        Consider(middle);
        Consider(right);
        Refine(left, middle, right, 7, (left.value - middle.value) * hi > (middle.value - right.value) * (-0.0f - lo));
        for (int i = 0; i < 3; ++i) current[i] = dir[i] * best.t + current[i];
    }

    // 0x493b0: the grid uses a rounded reciprocal of three, then the angular limit.
    void Seed()
    {
        float minimum = FLT_MAX;
        for (int i = 0; i <= 3; ++i) {
            trial[0] = i * (1.0f / 3.0f) * upper[0];
            for (int j = 0; j <= 3; ++j) {
                trial[1] = j * (1.0f / 3.0f) * upper[1];
                for (int k = 0; k <= 3; ++k) {
                    trial[2] = k * (1.0f / 3.0f) * upper[2];
                    const Measurement m(trial, count, items);
                    if (m.Below(minimum)) {
                        minimum = m.rounded;
                        for (int n = 0; n < 3; ++n) current[n] = trial[n];
                    }
                }
            }
        }
    }

    // 0x4c870: three line searches followed by a search along their net displacement.
    void Run()
    {
        Seed();
        for (int i = 0; i < 4; ++i) {
            directions[i] = rows + 3*i;
            for (int j = 0; j < 3; ++j) directions[i][j] = i == j ? 1.0f : 0.0f;
        }
        float* pattern = directions[3];
        for (int step = 0; step < 32; ++step) {
            for (int i = 0; i < 3; ++i) previous[i] = current[i];
            for (int i = 0; i < 3; ++i) Minimize(directions[i]);
            float square = 0.0f;
            for (int i = 0; i < 3; ++i) {
                pattern[i] = current[i] - previous[i];
                square = pattern[i] * pattern[i] + square;
            }
            const float epsilon = 1.0e-6f;
            float distance;
            bool stop;
            __asm {
                fld square
                fsqrt
                fst distance
                fld epsilon
                fcomip st, st(1)
                fstp st(0)
                seta stop
            }
            if (stop) break;
            const float inv = 1.0f / distance;
            for (int i = 0; i < 3; ++i) pattern[i] *= inv;
            Minimize(pattern);
            // The fourth pointer stays fixed, even when it aliases one of the shifted rows.
            pattern = directions[0];
            for (int i = 0; i < 3; ++i) directions[i] = directions[i + 1];
        }
    }
};

}  // namespace

void __cdecl MakeBestFitItems(void* self, unsigned int count, Items items)
{
    Search search{count, items};
    search.Run();
    MinimalBoxForAngles(self, static_cast<int>(count), items, search.current);
}

// 0x49380
void __cdecl MakeBestFitArray(void* self, unsigned int count, const Vector3* points)
{
    MakeBestFitItems(self, count, {sizeof(Vector3), points});
}

}  // namespace Jet::Final15
