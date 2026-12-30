#include "DisplayDX9.h"

#include <jet/RenderSystem.h>

#include <bit>
#include <cstring>

namespace Jet::DX9 {
namespace {
constexpr Matrix4 identity{{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}};

void SetTransform(Display* display, unsigned state, const Matrix4& matrix)
{
    CachedDevice(display)->SetTransform(static_cast<D3DTRANSFORMSTATETYPE>(state),
                                        reinterpret_cast<const D3DMATRIX*>(&matrix));
}

// The retail SSE multiply accumulates the first row in a different order from the other three.
Matrix4 Product(const Matrix4& left, const Matrix4& right)
{
    Matrix4 result;
    for (unsigned row = 0; row < 16; row += 4) {
        for (unsigned col = 0; col < 4; ++col) {
            float x = left.m[row] * right.m[col];
            float y = left.m[row + 1] * right.m[4 + col];
            float z = left.m[row + 2] * right.m[8 + col];
            float w = left.m[row + 3] * right.m[12 + col];
            result.m[row + col] = row ? w + z + x + y : y + w + z + x;
        }
    }
    return result;
}

void __cdecl WorldIndexed(Display* display, unsigned index, const Matrix4& matrix)
{
    SetTransform(display, D3DTS_WORLD + index, matrix);
    Field<Matrix4>(display, 0x1158 + index * 64) = matrix;
}

void __cdecl World(Display* display, const Matrix4& matrix) { WorldIndexed(display, 0, matrix); }
void __cdecl ResetWorld(Display* display) { WorldIndexed(display, 0, identity); }
void __cdecl ResetWorldIndexed(Display* display, unsigned index) { WorldIndexed(display, index, identity); }

void __cdecl PostMultiply(Display* display, Matrix4& matrix)
{
    matrix = Product(matrix, Field<Matrix4>(display, 0x1098));
}

void __cdecl PreMultiply(Display* display, Matrix4& matrix)
{
    matrix = Product(Field<Matrix4>(display, 0x1098), matrix);
}

void __cdecl GetWorld(Display* display, unsigned index, Matrix4& matrix)
{
    matrix = Field<Matrix4>(display, 0x1158 + index * 64);
}

void __cdecl LoadProjection(Display* display, const Matrix4& matrix)
{
    SetTransform(display, D3DTS_PROJECTION, matrix);
    Field<Matrix4>(display, 0x10d8) = matrix;
}

void __cdecl GetProjection(Display* display, Matrix4& matrix)
{
    matrix = Field<Matrix4>(display, 0x10d8);
}

void __cdecl LoadTexture(Display* display, int stage, const Matrix4& matrix)
{
    if (stage < 0) stage = 0;
    auto& cached = Field<Matrix4>(display, 0x19dc + stage * 64);
    cached = matrix;
    SetTransform(display, D3DTS_TEXTURE0 + stage, cached);
}

void __cdecl ResetTexture(Display* display, int stage)
{
    // Reset the device only; the display still reports the last loaded matrix.
    SetTransform(display, D3DTS_TEXTURE0 + (stage < 0 ? 0 : stage), identity);
}

void __cdecl GetTexture(Display* display, unsigned stage, Matrix4& matrix)
{
    matrix = Field<Matrix4>(display, 0x19dc + stage * 64);
}

float __cdecl PixelOffset(Display*) { return -0.5f; }

void __cdecl ClipPlane(Display* display, unsigned index, const Matrix4& matrix, const Vector4& plane)
{
    Matrix4 inverse = matrix;
    inverse.Invert();
    float transformed[4];
    for (unsigned i = 0; i < 4; ++i) {
        const float* row = inverse.m + i * 4;
        float xz = plane.x * row[0] + plane.z * row[2];
        float y = plane.y * row[1], w = plane.w * row[3];
        transformed[i] = i == 1 ? xz + y + w : xz + w + y;
    }
    Device(display)->SetClipPlane(index, transformed);
}

void __cdecl EnableClipPlane(Display* display, unsigned index, bool enabled)
{
    DWORD bit = 1u << (index & 31);
    auto& mask = Field<DWORD>(display, 0x1c10);
    mask = enabled ? mask | bit : mask & ~bit;
    RenderState(display, D3DRS_CLIPPLANEENABLE, mask);
}

void __cdecl ProjectTexture(Display* display, Matrix4& out, const Matrix4& texture, const Matrix4& projection,
                            const Matrix4& view, const Matrix4& modelView)
{
    Matrix4 inverseView = view;
    inverseView.Invert();
    Matrix4 model = Product(modelView, inverseView);
    Matrix4 inverseModel = model;
    inverseModel.Invert();
    Matrix4 flip = identity;
    flip.m[10] = -1;
    out = Product(flip, Product(inverseView, Product(inverseModel, Product(projection, texture))));
    if (!(Field<unsigned char>(display, 0x1070) & 0x10)) {
        const float* p = model.m + 12;
        float length2 = p[2] * p[2] + p[1] * p[1] + p[0] * p[0];
        float seed = std::bit_cast<float>(0x5f3759dfu - (std::bit_cast<unsigned>(length2) >> 1));
        float distance = (1.5f - length2 * 0.5f * seed * seed) * seed * length2;
        float divisor = out.m[10] * distance + out.m[14];
        out.m[0] = out.m[0] / divisor * out.m[0];
        out.m[5] = out.m[5] / divisor * out.m[5];
    }
}

bool FullViewport(Display* display)
{
    return !std::memcmp(&Field<Rect>(display, 0x1c), &Field<Rect>(display, 0x2c), sizeof(Rect));
}

void ApplyProjection(Display* display, const Matrix4& matrix)
{
    auto& cached = Field<Matrix4>(display, 0x10d8);
    cached = matrix;
    SetTransform(display, D3DTS_PROJECTION, cached);
}

// The x87 argument copies feed scalar SSE arithmetic, including the rounded blend and depth factors.
void __cdecl Ortho(Display* display, float left, float right, float bottom, float top, float zn, float zf)
{
    if (!Field<bool>(display, 0x49)) return;
    Matrix4 matrix{};
    float width = right - left, height = top - bottom;
    float x = -((left + right) / width), y = -((bottom + top) / height);
    if (FullViewport(display)) {
        matrix.m[0] = 2 / width;
        matrix.m[5] = 2 / height;
        matrix.m[12] = x;
        matrix.m[13] = y;
    } else {
        const auto& scale = Field<Vector4>(display, 0xc);
        matrix.m[0] = scale.x * 2 / width;
        matrix.m[5] = scale.y * 2 / height;
        matrix.m[12] = x * scale.x + (scale.z < 0 ? -(scale.x - 1) : scale.x - 1);
        matrix.m[13] = y * scale.y + (scale.w < 0 ? scale.y - 1 : -(scale.y - 1));
    }
    matrix.m[10] = 1 / (zf - zn);
    matrix.m[14] = -(matrix.m[10] * zn);
    matrix.m[15] = 1;
    ApplyProjection(display, matrix);
}

void __cdecl BlendProjection(Display* display, float blend, float zn, float zf, float orthoWidth, float orthoHeight,
                             float width, float height)
{
    float t = blend - 1;
    float ortho = 1 - t * t, perspective = 1 - ortho;
    Matrix4 matrix{};
    matrix.m[0] = (perspective * zn / width + ortho / orthoWidth) * 2;
    matrix.m[5] = (perspective * zn / height + ortho / orthoHeight) * 2;
    if (!FullViewport(display)) {
        const auto& scale = Field<Vector4>(display, 0xc);
        matrix.m[0] *= scale.x;
        matrix.m[5] *= scale.y;
        matrix.m[8] = ((scale.z < 0 ? -scale.x : scale.x) - 1) * perspective;
        matrix.m[9] = ((scale.w < 0 ? scale.y : -scale.y) - 1) * perspective;
    }
    matrix.m[10] = (perspective * zf + ortho) / (zf - zn);
    matrix.m[11] = perspective;
    matrix.m[14] = -(matrix.m[10] * zn);
    matrix.m[15] = ortho;
    ApplyProjection(display, matrix);
}

void __cdecl Perspective(Display* display, float width, float height, float zn, float zf)
{
    if (!Field<bool>(display, 0x49)) return;
    Matrix4 matrix{};
    matrix.m[0] = zn * 2 / width;
    matrix.m[5] = zn * 2 / height;
    if (!FullViewport(display)) {
        const auto& scale = Field<Vector4>(display, 0xc);
        matrix.m[0] *= scale.x;
        matrix.m[5] *= scale.y;
        matrix.m[8] = scale.z < 0 ? -(scale.x - 1) : scale.x - 1;
        matrix.m[9] = scale.w < 0 ? scale.y - 1 : -(scale.y - 1);
    }
    matrix.m[10] = zf / (zf - zn);
    matrix.m[11] = 1;
    matrix.m[14] = -(matrix.m[10] * zn);
    ApplyProjection(display, matrix);
}

// Unlike render states, block-valued state changes are suppressed during replay.
template<class T>
bool UpdateBlock(Display* display, unsigned offset, const T& value)
{
    auto& cached = Field<T>(display, offset);
    if (Field<bool>(display, 0x4688) || !std::memcmp(&cached, &value, sizeof(T))) return false;
    cached = value;
    return true;
}

int Top(Display* display, const Rect& rect)
{
    return Field<unsigned char>(display, 0x1070) & 8 ? rect.y : Field<int>(display, 0x290) - rect.h - rect.y;
}

void __cdecl Viewport(Display* display, const Rect& rect)
{
    auto& viewport = Field<D3DVIEWPORT9>(display, 0x1048);
    viewport = {DWORD(rect.x), DWORD(Top(display, rect)), DWORD(rect.w), DWORD(rect.h), 0, 1};
    if (UpdateBlock(display, 0x388c, viewport)) CachedDevice(display)->SetViewport(&viewport);
}

void __cdecl Scissor(Display* display, const Rect& rect)
{
    if (!(Field<unsigned char>(display, 0x1070) & 0x20)) return;
    int top = Top(display, rect);
    RECT area{rect.x, top, rect.x + rect.w, top + rect.h};
    Device(display)->SetScissorRect(&area);
}

void __cdecl EnableScissor(Display* display, bool enabled)
{
    if (Field<unsigned char>(display, 0x1070) & 0x20) RenderState(display, D3DRS_SCISSORTESTENABLE, enabled);
}

D3DCOLORVALUE NativeColor(const Color& color) { return {color.r, color.g, color.b, color.a}; }

void __cdecl Material(Display* display, const DisplayMaterial& material)
{
    D3DMATERIAL9 native{NativeColor(material.diffuse), NativeColor(material.ambient), NativeColor(material.specular),
                        NativeColor(material.emissive), material.power};
    bool specular = native.Specular.b + native.Specular.g + native.Specular.r > 0;
    auto& enabled = Field<bool>(display, 0x1c0c);
    if (enabled != specular) {
        if (!Field<bool>(display, 0x1c0d)) RenderState(display, D3DRS_SPECULARENABLE, specular);
        enabled = specular;
    }
    if (UpdateBlock(display, 0x3848, native)) CachedDevice(display)->SetMaterial(&native);
}

void __cdecl ResetLighting(Display* display) { Field<Matrix4>(display, 0x1958) = identity; }
void __cdecl Lighting(Display* display, const Matrix4& matrix) { Field<Matrix4>(display, 0x1958) = matrix; }

void __cdecl EnableLight(Display* display, unsigned index, bool enabled)
{
    if (UpdateBlock(display, 0x4668 + index, enabled)) CachedDevice(display)->LightEnable(index, enabled);
}

void __cdecl Light(Display* display, unsigned index, void* light)
{
    // The derived light's slots return vector references, unlike the untyped base slots.
    using VectorGetter = const Vector3& (__cdecl*)(void*);
    const float* m = Field<Matrix4>(display, 0x1958).m;
    const auto& p = Field<VectorGetter*>(light, 0)[3](light);
    D3DLIGHT9 native;
    native.Position = {m[8] * p.z + m[4] * p.y + m[0] * p.x + m[12],
                       m[9] * p.z + m[1] * p.x + m[5] * p.y + m[13],
                       m[10] * p.z + m[2] * p.x + m[6] * p.y + m[14]};
    const auto& d = Field<VectorGetter*>(light, 0)[5](light);
    native.Direction = {m[4] * d.y + m[8] * d.z + m[0] * d.x,
                        m[5] * d.y + m[9] * d.z + m[1] * d.x,
                        m[6] * d.y + m[10] * d.z + m[2] * d.x};
    static constexpr D3DLIGHTTYPE types[]{D3DLIGHT_POINT, D3DLIGHT_POINT, D3DLIGHT_SPOT, D3DLIGHT_DIRECTIONAL, D3DLIGHT_POINT};
    unsigned type = Field<unsigned>(light, 4);
    native.Type = types[type];
    native.Ambient = NativeColor(Field<Color>(light, 8));
    native.Diffuse = NativeColor(Field<Color>(light, 0x18));
    native.Specular = NativeColor(Field<Color>(light, 0x28));
    native.Range = type == 0 || type == 3 ? 0x1.fffffep+63f : Field<float>(light, 0x4c); // sqrt(FLT_MAX)
    native.Attenuation0 = Field<float>(light, 0x38);
    native.Attenuation1 = Field<float>(light, 0x3c);
    native.Attenuation2 = Field<float>(light, 0x40);
    native.Theta = 0;
    native.Phi = Field<float>(light, 0x48) * 0.034906585f;
    native.Falloff = Field<float>(light, 0x44) * 0.5f;
    if (UpdateBlock(display, 0x3968 + index * sizeof(native), native)) CachedDevice(display)->SetLight(index, &native);
}

void __cdecl Ambient(Display* display, const Color& color)
{
    RenderState(display, D3DRS_AMBIENT, Display::ConvertColor(color));
}

void __cdecl TextureGen(Display* display, unsigned stage, unsigned mode, unsigned coordinates)
{
    static constexpr DWORD sources[]{0, 0, 0, D3DTSS_TCI_SPHEREMAP, D3DTSS_TCI_CAMERASPACENORMAL,
                                      D3DTSS_TCI_CAMERASPACEREFLECTIONVECTOR};
    DWORD source = sources[mode];
    if (mode == 3 && !(Field<unsigned char>(display, 0x1070) & 0x40)) {
        constexpr Matrix4 sphere{{0.5f, 0, 0, 0, 0, -0.5f, 0, 0, 0, 0, 1, 0, 0.5f, 0.5f, 0, 1}};
        SetTransform(display, D3DTS_TEXTURE0 + stage, sphere);
        source = D3DTSS_TCI_CAMERASPACENORMAL;
    }
    StageState(display, stage, D3DTSS_TEXCOORDINDEX, stage | source);
    static constexpr DWORD flags[]{0, 1, 2, 3, 4, 0xffffffffu};
    StageState(display, stage, D3DTSS_TEXTURETRANSFORMFLAGS, mode ? flags[coordinates] : 0);
}
} // namespace

void InstallTransforms(void** slots)
{
    slots[20] = reinterpret_cast<void*>(ResetWorld);
    slots[21] = reinterpret_cast<void*>(World);
    slots[22] = reinterpret_cast<void*>(ResetWorldIndexed);
    slots[23] = reinterpret_cast<void*>(WorldIndexed);
    slots[24] = reinterpret_cast<void*>(PostMultiply);
    slots[25] = reinterpret_cast<void*>(PreMultiply);
    slots[26] = reinterpret_cast<void*>(GetWorld);
    slots[28] = reinterpret_cast<void*>(GetProjection);
    slots[29] = reinterpret_cast<void*>(LoadTexture);
    slots[30] = reinterpret_cast<void*>(ResetTexture);
    slots[31] = reinterpret_cast<void*>(GetTexture);
    slots[32] = reinterpret_cast<void*>(PixelOffset);
    slots[33] = reinterpret_cast<void*>(ClipPlane);
    slots[34] = reinterpret_cast<void*>(EnableClipPlane);
    slots[37] = reinterpret_cast<void*>(ResetLighting);
    slots[50] = reinterpret_cast<void*>(ProjectTexture);
    slots[96] = reinterpret_cast<void*>(Ortho);
    slots[97] = reinterpret_cast<void*>(BlendProjection);
    slots[98] = reinterpret_cast<void*>(Perspective);
    slots[100] = reinterpret_cast<void*>(Viewport);
    slots[101] = reinterpret_cast<void*>(Scissor);
    slots[102] = reinterpret_cast<void*>(EnableScissor);
    slots[103] = reinterpret_cast<void*>(LoadProjection);
    slots[135] = reinterpret_cast<void*>(Material);
    slots[137] = reinterpret_cast<void*>(EnableLight);
    slots[138] = reinterpret_cast<void*>(Lighting);
    slots[139] = reinterpret_cast<void*>(Light);
    slots[140] = reinterpret_cast<void*>(Ambient);
    slots[144] = reinterpret_cast<void*>(TextureGen);
}
} // namespace Jet::DX9
