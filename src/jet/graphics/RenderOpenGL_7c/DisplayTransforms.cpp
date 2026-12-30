#include "DisplayObject.h"
#include "OpenGLExtensions.h"

#include <jet/Math.h>
#include <cstring>

namespace Jet::GL {

// 0x7300: left * dest, with a different SSE accumulation order for the first row.
void MultiplyMatrix(Matrix4& dest, const Matrix4& left)
{
    const auto& a = left.m;
    auto& m = dest.m;
    for (int col = 0; col < 4; ++col) {
        const float x = m[col], y = m[4 + col], z = m[8 + col], w = m[12 + col];
        m[col] = ((a[1] * y + a[3] * w) + a[2] * z) + a[0] * x;
        for (int r = 4; r < 16; r += 4)
            m[r + col] = ((a[r + 3] * w + a[r + 2] * z) + a[r] * x) + a[r + 1] * y;
    }
}

namespace {
constexpr Matrix4 identity{{1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1}};
constexpr GLenum modelModes[] = {GL_MODELVIEW, 0x850a};

Matrix4& Model(void* display, unsigned index)
{
    return Field<Matrix4>(Field<void*>(display, 0x54), 0x1dc + index * sizeof(Matrix4));
}

Matrix4& Projection(void* display)
{
    return Field<Matrix4>(Field<void*>(display, 0x54), 0x15c);
}

void __cdecl ResetModel(void* display)
{
    glLoadIdentity();
    Model(display, 0) = identity;
}

void __cdecl LoadModel(void* display, const Matrix4* matrix)
{
    glLoadMatrixf(matrix->m);
    CopyMatrix(Model(display, 0), *matrix);
}

void __cdecl ResetIndexedModel(void* display, unsigned index)
{
    glMatrixMode(modelModes[index]);
    glLoadIdentity();
    Model(display, index) = identity;
    glMatrixMode(GL_MODELVIEW);
}

void __cdecl LoadIndexedModel(void* display, unsigned index, const Matrix4* matrix)
{
    glMatrixMode(modelModes[index]);
    glLoadMatrixf(matrix->m);
    CopyMatrix(Model(display, index), *matrix);
    glMatrixMode(GL_MODELVIEW);
}

void __cdecl GetModel(void* display, unsigned index, Matrix4* result) { CopyMatrix(*result, Model(display, index)); }
void __cdecl GetProjection(void* display, Matrix4* result) { CopyMatrix(*result, Projection(display)); }
float __cdecl TexelOffset(void*) { return 0.0f; }

void __cdecl ClipPlane(void*, unsigned index, const Matrix4* matrix, const Vector4* plane)
{
    glPushMatrix();
    glLoadMatrixf(matrix->m);
    const GLdouble equation[] = {plane->x, plane->y, plane->z, plane->w};
    glClipPlane(GL_CLIP_PLANE0 + index, equation);
    glPopMatrix();
}

void __cdecl EnableClipPlane(void*, unsigned index, bool enabled)
{
    if (enabled) glEnable(GL_CLIP_PLANE0 + index);
    else glDisable(GL_CLIP_PLANE0 + index);
}

// 0x9af0: the camera view argument is not used by the OpenGL projector.
void __cdecl ProjectTexture(void*, Matrix4* result, const Matrix4* bias, const Matrix4* projection,
                            const Matrix4*, const Matrix4* transform)
{
    Matrix4 inverse = *transform;
    inverse.Invert();
    Matrix4 product = *bias;
    MultiplyMatrix(product, *projection);
    MultiplyMatrix(product, inverse);
    *result = product;
}

bool SubViewport(void* display)
{
    return std::memcmp(&Field<Rect>(display, 0x1c), &Field<Rect>(display, 0x2c), sizeof(Rect)) != 0;
}

void __cdecl LoadProjection(void* display, const Matrix4* matrix)
{
    glMatrixMode(GL_PROJECTION);
    glLoadMatrixf(matrix->m);
    CopyMatrix(Projection(display), *matrix);
    glMatrixMode(GL_MODELVIEW);
}

float* BeginProjection(void* display)
{
    glMatrixMode(GL_PROJECTION);
    auto& matrix = Projection(display);
    matrix = {};
    return matrix.m;
}

void ApplyProjection(const float* matrix)
{
    glLoadMatrixf(matrix);
    glMatrixMode(GL_MODELVIEW);
}

// 0x9c80: subviewports scale both axes by X, but translate Y using its own scale.
void __cdecl Orthographic(void* display, float left, float right, float bottom, float top, float nearZ, float farZ)
{
    const float x = 1.0f / (right - left), y = 1.0f / (top - bottom), z = 1.0f / (farZ - nearZ);
    float* m = BeginProjection(display);
    m[12] = -0.0f - (left + right) * x;
    m[13] = -0.0f - (bottom + top) * y;
    float scale = 2.0f;
    if (SubViewport(display)) {
        const auto& v = Field<Vector4>(display, 0xc);
        scale *= v.x;
        m[12] = m[12] * v.x + (v.z < 0 ? v.x - 1.0f : -(v.x - 1.0f));
        m[13] = m[13] * v.y + (v.w < 0 ? -(v.y - 1.0f) : v.y - 1.0f);
    }
    m[0] = scale * x;
    m[5] = scale * y;
    m[10] = -2.0f * z;
    m[14] = -0.0f - (nearZ + farZ) * z;
    m[15] = 1.0f;
    ApplyProjection(m);
}

// 0x9f00: the sign is applied before subtracting one, unlike the two other projections.
void __cdecl Transitional(void* display, float blend, float nearZ, float farZ, float width, float height,
                          float nearWidth, float nearHeight)
{
    const float t = blend - 1.0f;
    const float ortho = 1.0f - t * t;
    const float perspective = 1.0f - ortho;
    const float n = perspective * nearZ;
    float* m = BeginProjection(display);
    m[0] = (n / nearWidth + ortho / width) * 2.0f;
    m[5] = (n / nearHeight + ortho / height) * 2.0f;
    if (SubViewport(display)) {
        const auto& v = Field<Vector4>(display, 0xc);
        m[0] *= v.x;
        m[5] *= v.y;
        m[8] = ((v.z < 0 ? v.x : -v.x) - 1.0f) * perspective;
        m[9] = ((v.w < 0 ? -v.y : v.y) - 1.0f) * perspective;
    }
    m[10] = (-0.0f - (nearZ + farZ) * perspective - ortho * 2.0f) / (farZ - nearZ);
    m[11] = -0.0f - perspective;
    m[14] = (n * farZ * -2.0f - (nearZ + farZ) * ortho) / (farZ - nearZ);
    m[15] = ortho;
    ApplyProjection(m);
}

void __cdecl Perspective(void* display, float width, float height, float nearZ, float farZ)
{
    float* m = BeginProjection(display);
    m[0] = nearZ / (width * 0.5f);
    m[5] = nearZ / (height * 0.5f);
    if (SubViewport(display)) {
        const auto& v = Field<Vector4>(display, 0xc);
        m[0] *= v.x;
        m[5] *= v.y;
        m[8] = v.z < 0 ? v.x - 1.0f : -(v.x - 1.0f);
        m[9] = v.w < 0 ? -(v.y - 1.0f) : v.y - 1.0f;
    }
    m[10] = -0.0f - (nearZ + farZ) / (farZ - nearZ);
    m[11] = -1.0f;
    m[14] = nearZ * farZ * -2.0f / (farZ - nearZ);
    ApplyProjection(m);
}
}  // namespace

void InstallTransformSlots(void** table)
{
    table[0x50 / 4] = reinterpret_cast<void*>(&ResetModel);
    table[0x54 / 4] = reinterpret_cast<void*>(&LoadModel);
    table[0x58 / 4] = reinterpret_cast<void*>(&ResetIndexedModel);
    table[0x5c / 4] = reinterpret_cast<void*>(&LoadIndexedModel);
    table[0x68 / 4] = reinterpret_cast<void*>(&GetModel);
    table[0x70 / 4] = reinterpret_cast<void*>(&GetProjection);
    table[0x80 / 4] = reinterpret_cast<void*>(&TexelOffset);
    table[0x84 / 4] = reinterpret_cast<void*>(&ClipPlane);
    table[0x88 / 4] = reinterpret_cast<void*>(&EnableClipPlane);
    table[0xc8 / 4] = reinterpret_cast<void*>(&ProjectTexture);
    table[0x180 / 4] = reinterpret_cast<void*>(&Orthographic);
    table[0x184 / 4] = reinterpret_cast<void*>(&Transitional);
    table[0x188 / 4] = reinterpret_cast<void*>(&Perspective);
    table[0x19c / 4] = reinterpret_cast<void*>(&LoadProjection);
}
}  // namespace Jet::GL
