// WaterSystem draw and matrix helpers.
#pragma once

#include <jet/Math.h>
#include <jet/VertexFormats.h>

namespace Jet {
class Display;
}

// The original keeps the four trailing draw arguments on the stack across the type lookup.
template <typename Vertex>
inline void WsDrawSquare(Jet::Display* display, const Vertex (&vertices)[4])
{
    using Lookup = void*(__cdecl*)(Jet::Display*, Jet::VertexTypeID);
    using Draw = void(__cdecl*)(Jet::Display*, void*, int, int, const void*, int);
    auto* const table = *reinterpret_cast<void* const* const*>(display);
    auto* type = reinterpret_cast<Lookup>(table[0x10c / sizeof(void*)])(display, Vertex::GetVertexTypeID());
    reinterpret_cast<Draw>(table[0xe4 / sizeof(void*)])(display, type, 5, 2, vertices, 4);
}

inline void WsDrawLerpSquare(Jet::Display* display)
{
    static constexpr Jet::PackedVertexPT vertices[]{
        {{}, {-1, -1, 0, 0, 1}}, {{}, {1, -1, 0, 1, 1}}, {{}, {1, 1, 0, 1, 0}}, {{}, {-1, 1, 0, 0, 0}}};
    WsDrawSquare(display, vertices);
}

// 0x10005180: the module's Matrix4 product (a * b, stored in `out`). The original adds each output's
// products in the compiler's order ((a[r+1]*b[4+j] + a[r+3]*b[12+j]) + a[r+2]*b[8+j]) + a[r]*b[j],
// so the single-precision rounding matches the retail build's.
inline void WsMultiplyMatrix(Jet::Matrix4& out, const Jet::Matrix4& a, const Jet::Matrix4& b)
{
    Jet::Matrix4 result{};
    for (int row = 0; row < 4; ++row) {
        const int r = row * 4;
        for (int col = 0; col < 4; ++col) {
            float value = a.m[r + 1] * b.m[4 + col] + a.m[r + 3] * b.m[12 + col];
            value += a.m[r + 2] * b.m[8 + col];
            value += a.m[r] * b.m[col];
            result.m[r + col] = value;
        }
    }
    out = result;
}
