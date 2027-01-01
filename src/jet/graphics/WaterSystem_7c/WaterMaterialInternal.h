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

// 0x10005180: the first row sums terms 1,3,2,0; rows 1..3 sum 3,2,0,1.
// Keep the single-precision additions in that order, including for the translation.
inline void WsMultiplyMatrix(Jet::Matrix4& out, const Jet::Matrix4& a, const Jet::Matrix4& b)
{
    Jet::Matrix4 result;
    for (int col = 0; col < 4; ++col) {
        float value = a.m[1] * b.m[4 + col] + a.m[3] * b.m[12 + col];
        value += a.m[2] * b.m[8 + col];
        result.m[col] = value + a.m[0] * b.m[col];
    }
    for (int row = 1; row < 4; ++row) {
        const int r = row * 4;
        for (int col = 0; col < 4; ++col) {
            float value = a.m[r + 3] * b.m[12 + col] + a.m[r + 2] * b.m[8 + col];
            value += a.m[r] * b.m[col];
            result.m[r + col] = value + b.m[4 + col] * a.m[r + 1];
        }
    }
    out = result;
}

// Bump and Ocean upload the first three rows of each matrix at 0x14 and 0x2b.
inline void WsWaterMatrices(const Jet::Matrix3& orientation, const Jet::Matrix4& modelView,
                            Jet::Matrix4& reverse, Jet::Matrix4& transposed)
{
    const auto& m = orientation.m;
    const Jet::Matrix4 basis{{m[0], m[1], m[2], 0, m[3], m[4], m[5], 0, m[6], m[7], m[8], 0, 0, 0, 0, 1}};
    static constexpr Jet::Matrix4 flip{{-1, 0, 0, 0, 0, 0, -1, 0, 0, 1, 0, 0, 0, 0, 0, 1}};
    Jet::Matrix4 product;
    WsMultiplyMatrix(product, basis, flip);

    Jet::Matrix4 view = modelView;
    view.m[12] = view.m[13] = view.m[14] = 0;
    view.m[15] = 1;
    WsMultiplyMatrix(reverse, view, product);
    reverse.Invert();
    reverse.m[3] = reverse.m[7] = reverse.m[11] = 0;

    // The second product uses the entire flipped basis, with the original model translation.
    static constexpr Jet::Matrix4 identity{{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}};
    WsMultiplyMatrix(product, identity, product);
    WsMultiplyMatrix(product, modelView, product);
    for (int row = 0; row < 4; ++row)
        for (int col = 0; col < 4; ++col) transposed.m[row * 4 + col] = product.m[col * 4 + row];
}
