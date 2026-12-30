#include "Projector.h"
#include "ProjectorFloat.h"

#include <jet/Render3DCoreCaches.h>
#include <jet/Render3DCoreCamera.h>
#include <jet/Render3DCoreGeometry.h>
#include <jet/RenderSystem.h>

#include <cmath>
#include <cstring>

namespace Jet {
using ProjectorDetail::Stored;
namespace {

constexpr float radians = 0.017453292f;
constexpr float halfPi = 1.57079637f;

void CopyMatrix(Matrix4& dst, const Matrix4& src)
{
    for (int i = 0; i < 16; ++i) dst.m[i] = Stored(src.m[i]);
}

// Keep the tangent in the x87 register through the near-plane multiplication.
float HalfExtent(float angle, float distance, bool full = false)
{
#if defined(_M_IX86)
    static const float half = 0.5f;
    float result;
    __asm {
        fld angle
        fmul half
        fptan
        fstp st(0)
        fmul distance
        cmp full, 0
        je store
        fadd st, st
    store:
        fstp result
    }
    return result;
#else
    return static_cast<float>(std::tan(angle * 0.5) * distance * (full ? 2 : 1));
#endif
}

float ProjectionScale(float angle)
{
#if defined(_M_IX86)
    static const float half = 0.5f;
    float result;
    __asm {
        fld angle
        fmul half
        fsubr halfPi
        fptan
        fstp st(0)
        fstp result
    }
    return result;
#else
    return static_cast<float>(std::tan(halfPi - angle * 0.5));
#endif
}

// The first column is summed in a different order in the retail matrix product (0x198c0).
Matrix4 Multiply(const Matrix4& left, const Matrix4& right)
{
    Matrix4 result;
    for (int i = 0; i < 16; i += 4) {
        const float* b = right.m + i;
        for (int j = 0; j < 4; ++j) {
            const float* a = left.m + j;
            const float x = b[0] * a[0], y = b[1] * a[4], z = b[2] * a[8], w = b[3] * a[12];
            result.m[i + j] = i == 0 ? y + w + z + x : w + z + x + y;
        }
    }
    return result;
}

Matrix4 InverseRigid(const Matrix4& m)
{
    Matrix4 result{};
    for (int i = 0; i < 3; ++i) {
        const float* axis = m.m + i * 4;
        result.m[i] = axis[0];
        result.m[i + 4] = axis[1];
        result.m[i + 8] = axis[2];
        result.m[i + 12] = -(m.m[14] * axis[2] + m.m[13] * axis[1] + m.m[12] * axis[0]);
    }
    result.m[15] = 1;
    return result;
}

Vector3 Scaled(Vector3 a, float scale) { return {a.x * scale, a.y * scale, a.z * scale}; }
Vector3 Plus(Vector3 a, Vector3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vector3 Minus(Vector3 a, Vector3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }

Vector3 UnitCross(Vector3 a, Vector3 b)
{
    const Vector3 n{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
    const volatile float inverse = StdMath::InvSqrt(n.x * n.x + n.y * n.y + n.z * n.z);
    return Scaled(n, inverse);
}

void RenderTarget(const Geometry* target, Display* display, ViewPort* port, Matrix4& matrix, bool lit)
{
    VCall<void>(target, 4, display, port, &matrix, lit);
}

}

TextureProjector::TextureProjector(RenderKernel* owner, bool lighting, const Texture* image,
                                   bool clipping, bool alwaysUpdate, bool flip)
    : lit(lighting), flipY(flip), dynamic(alwaysUpdate), clip(clipping), kernel(owner),
      bias{{0.5f, 0, 0, 0, 0, 0.5f, 0, 0, 0, 0, 0.5f, 0, 0.5f, 0.5f, 0.5f, 1}}, flippedBias(bias)
{
    flippedBias.m[5] = -0.5f;
    if (image) image->AddReference();
    texture = const_cast<Texture*>(image);
    Init(kernel);
    BuildDebugFrustum();
    declaration = kernel->GetDisplay()->GetDeclaration(3);
    GetBoundingVolume()->SetLocalVolume(Sphere({0, 0, 0}, 1000000.0f));
}

TextureProjector::TextureProjector(const TextureProjector& o)
    : Projector(o), Particle(o), texture(o.texture), textureMatrix(o.textureMatrix), modelView(o.modelView),
      projection(o.projection), targets(o.targets), color(o.GetColor()), scale(Stored(o.scale)),
      verticalFov(Stored(o.verticalFov)), horizontalFov(Stored(o.horizontalFov)), nearDistance(Stored(o.nearDistance)),
      farDistance(Stored(o.farDistance)), showFrustum(o.showFrustum), lit(o.lit), flipY(o.flipY),
      needsUpdate(o.needsUpdate), dynamic(o.dynamic), clip(o.clip), kernel(o.kernel), range(Stored(o.range)),
      planeCount(o.planeCount), planes{o.planes[0], o.planes[1], o.planes[2], o.planes[3], o.planes[4], o.planes[5]},
      debug(o.debug), declaration(o.declaration), bias(o.bias), flippedBias(o.flippedBias)
{
}

TextureProjector& TextureProjector::operator=(const TextureProjector& o)
{
    Particle::operator=(o);
    texture = o.texture;
    CopyMatrix(textureMatrix, o.textureMatrix);
    CopyMatrix(modelView, o.modelView);
    CopyMatrix(projection, o.projection);
    targets = o.targets;
    SetColor(o.color);
    scale = Stored(o.scale);
    verticalFov = Stored(o.verticalFov);
    horizontalFov = Stored(o.horizontalFov);
    nearDistance = Stored(o.nearDistance);
    farDistance = Stored(o.farDistance);
    showFrustum = o.showFrustum;
    lit = o.lit;
    flipY = o.flipY;
    needsUpdate = o.needsUpdate;
    dynamic = o.dynamic;
    clip = o.clip;
    kernel = o.kernel;
    range = Stored(o.range);
    planeCount = o.planeCount;
    for (int i = 0; i < 6; ++i) planes[i] = o.planes[i];
    debug = o.debug;
    declaration = o.declaration;
    CopyMatrix(bias, o.bias);
    CopyMatrix(flippedBias, o.flippedBias);
    return *this;
}

TextureProjector::~TextureProjector()
{
    if (projectorCache) projectorCache->ReleaseReference();
}

bool __cdecl TextureProjector::Init(RenderKernel* kernel)
{
    auto& manager = *reinterpret_cast<RenderingCacheManager*>(reinterpret_cast<char*>(kernel) + 0x6c);
    projectorCache = static_cast<ProjectorCache*>(manager.FindCache(PString("ProjectorCache")));
    if (projectorCache) projectorCache->AddReference();
    else {
        projectorCache = new ProjectorCache;
        manager.AddCache(projectorCache);
    }
    return projectorCache != nullptr;
}

Particle* __cdecl TextureProjector::CreateInstance() const
{
    auto* instance = new TextureProjector(kernel, lit, texture.Get(), clip, flipY, dynamic);
    InitInstance(*instance);
    return instance;
}

void __cdecl TextureProjector::InitInstance(TextureProjector& target) const
{
    Particle::InitInstance(target);
    Projector::InitInstance(target);
    target.clip = clip;
    target.declaration = declaration;
    target.texture = texture;
    CopyMatrix(target.textureMatrix, textureMatrix);
    CopyMatrix(target.modelView, modelView);
    target.verticalFov = Stored(verticalFov);
    target.horizontalFov = Stored(horizontalFov);
    target.nearDistance = Stored(nearDistance);
    target.farDistance = Stored(farDistance);
    target.showFrustum = showFrustum;
    target.lit = lit;
    target.flipY = flipY;
    target.dynamic = dynamic;
    target.kernel = kernel;
    target.range = range;
    target.planeCount = planeCount;
    target.targets += targets;
    for (int i = 0; i < planeCount; ++i) target.planes[i] = planes[i];
    target.debug = debug;
}

int __cdecl TextureProjector::GetID() const { return 27; }
bool __cdecl TextureProjector::IsOfType(int id) const { return id == 27 || id == 1; }
void __cdecl TextureProjector::SetNeedsUpdate(bool value) { needsUpdate = value; }
bool __cdecl TextureProjector::GetNeedsUpdate() const { return needsUpdate; }
void __cdecl TextureProjector::ShowFrustum(bool show) { showFrustum = show; }
void __cdecl TextureProjector::SetTexture(const AutoReference<Texture>& value) { texture = value; }
void __cdecl TextureProjector::SetColor(const Color& value)
{
    color = {Stored(value.r), Stored(value.g), Stored(value.b), Stored(value.a)};
}
Color __cdecl TextureProjector::GetColor() const
{
    return {Stored(color.r), Stored(color.g), Stored(color.b), Stored(color.a)};
}
void __cdecl TextureProjector::SetAmount(float value) { color = {value, value, value, value}; }
float __cdecl TextureProjector::GetScale() const { return scale; }

void __cdecl TextureProjector::SetScale(float value)
{
    scale = value;
    const float half = value * 0.5f;
    bias.m[0] = bias.m[5] = bias.m[12] = bias.m[13] = half;
    flippedBias.m[0] = flippedBias.m[12] = flippedBias.m[13] = half;
    flippedBias.m[5] = -half;
}

void __cdecl TextureProjector::AddTarget(const Geometry* target)
{
    targets.Add(target);
    needsUpdate = true;
}

void __cdecl TextureProjector::RemoveTarget(const Geometry* target)
{
    targets.Remove(targets.Find(target));
    needsUpdate = true;
}

void __cdecl TextureProjector::SetFov(float vertical, float horizontal)
{
    verticalFov = vertical * radians;
    horizontalFov = horizontal == 0 ? verticalFov : horizontal * radians;
    needsUpdate = true;
}

void __cdecl TextureProjector::ChangeFov(float vertical, float horizontal)
{
    verticalFov = vertical * radians + verticalFov;
    horizontalFov = horizontal * radians + horizontalFov;
    needsUpdate = true;
}

void __cdecl TextureProjector::ChangeFov(float value)
{
    verticalFov += value * radians;
    horizontalFov += value * radians;
    needsUpdate = true;
}

void __cdecl TextureProjector::SetRange(float value)
{
    range = value;
    planeCount = value > 0 ? 5 : 4;
    needsUpdate = true;
    GetBoundingVolume()->SetLocalVolume(Sphere({0, 0, 0}, value > 0 ? value : 1000000.0f));
}

Matrix4 __cdecl TextureProjector::InverseFrustum(float left, float right, float bottom, float top,
                                               float nearZ, float farZ) const
{
    const float span = nearZ * 2;
    const float depth = nearZ * farZ * 2;
    return {{(right - left) / span, 0, 0, (left + right) / span,
             0, (top - bottom) / span, 0, (bottom + top) / span,
             0, 0, 0, -1, 0, 0, -((farZ - nearZ) / depth), (nearZ + farZ) / depth}};
}

Matrix4 __cdecl TextureProjector::InversePerspective(float angle, float aspect, float nearZ, float farZ) const
{
    const float top = HalfExtent(angle, nearZ);
    const float right = top * aspect;
    return InverseFrustum(-right, right, -top, top, nearZ, farZ);
}

void TextureProjector::ProjectTexture(Matrix4& output, Display* display, const Matrix4& matrix,
                                      const Camera* camera, bool flip)
{
    Matrix4 view = camera->GetViewTransform();
    VCall<void>(display, 0xc8, &output, flip ? &flippedBias : &bias, &projection, &view, &matrix);
}

void __cdecl TextureProjector::UpdateTextureMatrix(Matrix4& output, Display* display, const Matrix4& matrix,
                                                  const Camera* camera, bool flip)
{
    if (needsUpdate || dynamic) {
        const float cotangent = ProjectionScale(verticalFov);
        const float inverse = 1 / (nearDistance - farDistance);
        projection = {{(verticalFov / horizontalFov) * cotangent, 0, 0, 0,
                       0, cotangent, 0, 0, 0, 0, (nearDistance + farDistance) * inverse, -1,
                       0, 0, nearDistance * farDistance * 2 * inverse, 0}};
    }
    ProjectTexture(output, display, matrix, camera, flip);
}

void __cdecl TextureProjector::UpdatePyramid(Matrix4)
{
    if (!needsUpdate && !dynamic) return;
    Quaternion q{0, 0, 0, 1};
    LocalToGlobal(q);
    const float x = 2 * q.x, y = 2 * q.y, z = 2 * q.z;
    const Vector3 right{1 - (q.z * z + q.y * y), q.w * z + y * q.x, z * q.x - q.w * y};
    const Vector3 up{y * q.x - q.w * z, 1 - (q.z * z + x * q.x), q.w * x + q.y * z};
    const Vector3 back{q.w * y + z * q.x, q.y * z - q.w * x, 1 - (q.y * y + x * q.x)};
    Vector3 origin{};
    LocalToGlobal(origin);
    const Vector3 forward{-back.x, -back.y, -back.z};
    if (range >= 0) planes[4] = Plane(back, Plus(Scaled(forward, range), origin));
    const float height = HalfExtent(verticalFov, nearDistance);
    const Vector3 h = Scaled(right, (horizontalFov / verticalFov) * height);
    const Vector3 v = Scaled(up, height);
    const Vector3 center = Scaled(forward, nearDistance);
    planes[0] = Plane(UnitCross(Plus(center, v), h), origin);
    planes[1] = Plane(UnitCross(h, Minus(center, v)), origin);
    planes[2] = Plane(UnitCross(v, Plus(center, h)), origin);
    planes[3] = Plane(UnitCross(Minus(center, h), v), origin);
}

bool __cdecl TextureProjector::CullObject(const Sphere& sphere)
{
    for (int i = 0; i < planeCount; ++i)
        if (planes[i].WhichSide(sphere) == BACK) return false;
    return true;
}

void __cdecl TextureProjector::BuildDebugFrustum()
{
    debug.vertexCount = 8;
    debug.indexCount = 24;
    for (int i = 0; i < 8; ++i) {
        debug.vertices[i].position = {i & 1 ? 4.0f : -4.0f, i & 2 ? 4.0f : -4.0f, i & 4 ? 4.0f : -4.0f};
        debug.vertices[i].color = Display::ConvertColor({0.4f, 0.4f, 1, 1});
    }
    constexpr unsigned short edges[]{0,1, 2,3, 0,2, 1,3, 4,5, 6,7, 4,6, 5,7, 0,4, 1,5, 2,6, 3,7};
    std::memcpy(debug.indices, edges, sizeof(edges));
}

void __cdecl TextureProjector::Cull(ViewPoint& view, const Matrix4& matrix)
{
    if (!GetEnabled()) return;
    view.Add(this, matrix);
    texture.Get()->Activate(-1);
}

void __cdecl TextureProjector::Render(Display* display, ViewPort& port, Matrix4& matrix)
{
    CopyMatrix(modelView, matrix);
    UpdateTextureMatrix(textureMatrix, display, modelView, port.GetCamera(), flipY);
    UpdatePyramid(modelView);
    if (showFrustum) {
        Matrix4 transform = Multiply(modelView, InversePerspective(verticalFov, horizontalFov / verticalFov, 0.1f, 1));
        VCall<void>(display, 0x54, &transform);
        VCall<void>(display, 0xac, false);
        VCall<void>(display, 0xf0, declaration, 1, debug.indexCount / 2, debug.vertices, debug.vertexCount,
                    debug.indices, debug.indexCount);
        VCall<void>(display, 0xac, true);
    }
    projectorCache->Add(this);
}

void TextureProjector::BeginProjection(Display* display, bool lighting)
{
    VCall<void>(display, 0x74, 0, &textureMatrix);
    VCall<void>(display, 0x50);
    display->SetDepthWriteMode(false);
    if (clip) {
        const Vector4 plane{0, 0, -1, 0};
        VCall<void>(display, 0x84, 0, &modelView, &plane);
        VCall<void>(display, 0x88, 0, true);
    }
    display->SetLightingMode(lighting);
    VCall<void>(display, 0xc4, 0, true, lit);
}

void __cdecl TextureProjector::SetDisplayState(Display* display)
{
    BeginProjection(display, true);
    if (!lit) {
        DisplayMaterial material;
        material.ambient = material.diffuse = color;
        VCall<void>(display, 0xcc, &material);
    }
}

void __cdecl TextureProjector::ClearDisplayState(Display* display)
{
    VCall<void>(display, 0xc4, 0, false, false);
    display->SetDepthWriteMode(true);
    if (clip) VCall<void>(display, 0x88, 0, false);
    VCall<void>(display, 0x78, 0);
}

template<class DrawTarget>
void TextureProjector::VisitTargets(Display* display, DrawTarget draw)
{
    Sphere sphere;
    for (auto item = targets.First(); item != targets.End(); ++item) {
        if (VCall<bool>(*item, 8, display)) continue;
        VCall<void>(*item, 0xc, &sphere, true);
        if (CullObject(sphere)) draw(*item);
    }
}

void __cdecl TextureProjector::Draw(Display* display, ViewPort* port)
{
    bool active = false;
    VisitTargets(display, [&](const Geometry* target) {
        if (!active) {
            texture.Get()->Bind(0);
            SetDisplayState(display);
            active = true;
        }
        Matrix4 matrix = target->GetRenderMatrix(*port);
        VCall<void>(display, 0x54, &matrix);
        RenderTarget(target, display, port, matrix, lit);
    });
    if (active) ClearDisplayState(display);
    needsUpdate = false;
}

SharedContext* OccludedTextureProjector::sharedContext;
void* OccludedTextureProjector::textureStage0;
void* OccludedTextureProjector::textureStage1;
int OccludedTextureProjector::numObjects;
int OccludedTextureProjector::texNum;

namespace {

// The depth pass has a private, initially disabled one-texel guard band (0x5a5bc).
bool clearBorder;
constexpr TexArg Unused{false, {}, MODE_NONE, static_cast<Source>(3)};
constexpr TexArg TextureColor{false, {}, MODE_COLOR, static_cast<Source>(0)};
constexpr TexArg TextureAlphaArg{false, {}, MODE_ALPHA, static_cast<Source>(0)};
constexpr TexArg PreviousColor{false, {}, MODE_COLOR, static_cast<Source>(2)};
constexpr TexArg PreviousAlpha{false, {}, MODE_ALPHA, static_cast<Source>(2)};
const TextureArgs color0(0, 1, MODE_COLOR, static_cast<DTexFuncType>(1), TextureColor, PreviousColor, Unused, Unused);
const TextureArgs alpha0(0, 1, MODE_ALPHA, static_cast<DTexFuncType>(1), TextureAlphaArg, PreviousAlpha, Unused, Unused);
const TextureArgs color1(1, 1, MODE_COLOR, static_cast<DTexFuncType>(1), TextureColor, PreviousColor, Unused, Unused);
const TextureArgs alpha1(1, 1, MODE_ALPHA, static_cast<DTexFuncType>(0), TextureAlphaArg, Unused, Unused, Unused);

}

OccludedTextureProjector::OccludedTextureProjector(RenderKernel* owner, bool lighting, const Texture* image,
                                                 bool clipping, bool alwaysUpdate, bool flip, bool depthFlip)
    : TextureProjector(owner, lighting, image, clipping, alwaysUpdate, flip), projector(this), flipDepth(depthFlip)
{
    if (numObjects++ == 0) {
        Display* display = kernel->GetDisplay();
        sharedContext = VCall<SharedContext*>(display, 0xb0);
        textureStage0 = VCall<void*>(display, 0x11c, 0, &color0, &alpha0);
        textureStage1 = VCall<void*>(display, 0x11c, 1, &color1, &alpha1);
    } else {
        reinterpret_cast<ReferenceCount*>(sharedContext)->AddReference();
    }
}

// The exported copies are shallow; only normal construction acquires the shared context and stages.
OccludedTextureProjector::OccludedTextureProjector(const OccludedTextureProjector&) = default;
OccludedTextureProjector& OccludedTextureProjector::operator=(const OccludedTextureProjector&) = default;

OccludedTextureProjector::~OccludedTextureProjector()
{
    if (depthTexture) depthTexture->ReleaseReference();
    if (sharedContext) reinterpret_cast<ReferenceCount*>(sharedContext)->ReleaseReference();
    if (--numObjects == 0) {
        sharedContext = nullptr;
        Display* display = kernel->GetDisplay();
        VCall<void>(display, 0x124, textureStage0);
        VCall<void>(display, 0x124, textureStage1);
    }
}

bool __cdecl OccludedTextureProjector::Initialize(const Size& size, const PString& name)
{
    if (depthTexture) return true;
    Display* display = kernel->GetDisplay();
    if (!VCall<bool>(display, 0x1c, 8) || !VCall<bool>(display, 0x1c, 9) ||
        !VCall<bool>(display, 0x1c, 1) || !textureStage0 || !textureStage1) return false;
    PString generated;
    if (!name.Text()) generated.Setf("OccludedTextureProjector_%08x", texNum++);
    viewport.w = size.w;
    viewport.h = size.h;
    auto* surface = VCall<DisplayTexture*>(display, 0x98);
    const RenderTextureConstruct construct(static_cast<TextureTarget>(2), false, true, false, sharedContext);
    const auto filter = static_cast<TextureFilter>(1);
    const auto wrap = static_cast<TextureWrap>(1);
    if (!surface->Create(size, DisplayFormat(static_cast<DFormatId>(18)), TextureDimension{}, 0,
                         TextureAutoMip{}, 0, 1.0f, TextureHint{}, filter, filter, filter, wrap, wrap, construct))
        return false;
    depthTexture = new Texture(name.Text() ? name : generated, kernel->GetTextureManager(), surface, TextureAlpha{});
    return true;
}

Texture* __cdecl OccludedTextureProjector::GetDepthTexture() const { return depthTexture; }
void __cdecl OccludedTextureProjector::SetProjector(const Particle* value) { projector = value; }

void __cdecl OccludedTextureProjector::SetDepthTexture(Texture* value, bool update)
{
    if (depthTexture) depthTexture->ReleaseReference();
    depthTexture = value;
    if (value) {
        value->AddReference();
        const Size size = value->GetSize();
        viewport = {0, 0, size.w, size.h};
    }
    updateDepth = update;
}

void __cdecl OccludedTextureProjector::Draw(Display* display, ViewPort* port)
{
    if (needsUpdate) UpdateDepthTexture(display, port);
    bool active = false;
    VisitTargets(display, [&](const Geometry* target) {
        if (!active) {
            texture.Get()->Bind(0);
            BeginProjection(display, lit);
            VCall<void>(display, 0x128, textureStage0);
            VCall<void>(display, 0x128, textureStage1);
            if (flipY != flipDepth) {
                Matrix4 depthMatrix;
                ProjectTexture(depthMatrix, display, modelView, port->GetCamera(), flipDepth);
                VCall<void>(display, 0x74, 1, &depthMatrix);
            } else {
                VCall<void>(display, 0x74, 1, &textureMatrix);
            }
            depthTexture->Bind(1);
            VCall<void>(display, 0xc4, 1, true, lit);
            active = true;
        }
        Matrix4 matrix = target->GetRenderMatrix(*port);
        RenderTarget(target, display, port, matrix, lit);
    });
    if (!active) return;
    VCall<void>(display, 0x12c, 1);
    VCall<void>(display, 0x78, 1);
    VCall<void>(display, 0xc4, 1, false, false);
    VCall<void>(display, 0x78, 0);
    VCall<void>(display, 0xc4, 0, false, false);
    display->SetDepthWriteMode(true);
    if (clip) VCall<void>(display, 0x88, 0, false);
}

void __cdecl OccludedTextureProjector::UpdateDepthTexture(Display* display, ViewPort* port)
{
    if (!updateDepth) return;
    display->SetRenderTarget(depthTexture->GetDisplayTexture(), 0);
    display->SetViewport(viewport);
    if (clearBorder) {
        display->SetClearColor({0, 0, 0, 1});
        display->SetClearDepth(0);
        VCall<void>(display, 0xd0, 7);
        display->SetViewport({viewport.x + 1, viewport.y + 1, viewport.w - 2, viewport.h - 2});
    }
    const float height = HalfExtent(verticalFov, nearDistance, true);
    const float width = HalfExtent(horizontalFov, nearDistance, true);
    display->Set3DView(width, height, nearDistance, farDistance);
    const DFunction alphaFunction = display->GetAlphaTestFunction();
    const float alphaReference = display->GetAlphaTestReference();
    const bool alphaTest = display->GetAlphaTestMode();
    const bool depthTest = display->GetDepthTestMode();
    const bool depthWrite = display->GetDepthWriteMode();
    const bool textureMode = VCall<bool>(display, 0xa8);
    const bool lighting = display->GetLightingMode();
    display->SetAlphaTestMode(true);
    display->SetAlphaTestFunction(static_cast<DFunction>(5), port->GetAlphaMaskReference());
    display->SetDepthWriteMode(true);
    display->SetDepthTestMode(true);
    display->SetClearDepth(1);
    VCall<void>(display, 0xd0, 6);

    Matrix4 inverseView = port->GetCamera()->GetViewTransform();
    inverseView.Invert();
    const Matrix4 projectorView = InverseRigid(Multiply(inverseView, modelView));
    VCall<void>(display, 0xac, false);
    display->SetLightingMode(false);
    display->SetPolygonOffset(2, 4);
    display->EnablePolygonOffset(static_cast<DPolygonOffsetMode>(2), true);
    VisitTargets(display, [&](const Geometry* target) {
        const Matrix4 world = Multiply(inverseView, target->GetRenderMatrix(*port));
        Matrix4 transformed = Multiply(projectorView, world);
        RenderTarget(target, display, port, transformed, false);
    });
    display->SetAlphaTestMode(alphaTest);
    display->SetAlphaTestFunction(alphaFunction, alphaReference);
    display->SetDepthWriteMode(depthWrite);
    display->SetDepthTestMode(depthTest);
    display->SetLightingMode(lighting);
    VCall<void>(display, 0xac, textureMode);
    display->EnablePolygonOffset(static_cast<DPolygonOffsetMode>(2), false);
    display->SetRenderTarget(nullptr, 0);
}

}
