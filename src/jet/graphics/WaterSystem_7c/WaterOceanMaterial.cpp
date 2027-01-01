// WaterSystem_7c U8a: WaterOceanMaterial. Behaviour follows the original; the rendering paths keep the
// original's raw vtable calls because the RenderSystem classes they drive stay in RenderSystem_7c.
#include <jet/WaterMaterial.h>

#include "WaterMaterialInternal.h"

#include <jet/FrameAnimation.h>
#include <jet/Geometry.h>
#include <jet/GfxLanguage.h>
#include <jet/KernelStandard.h>
#include <jet/Render3DCoreCamera.h>
#include <jet/RenderSystem.h>
#include <jet/Texture.h>
#include <jet/VCall.h>
#include <jet/WaterManagerConfig.h>
#include <jet/WaterTextureAnimation.h>

#include <cmath>

namespace Jet {

// 0x396dc / 0x396ec
const UId WaterOceanMaterial::uid("EF9795F6-F515-4AEE-A89F-6FBD9CF42FF6");
const PString WaterOceanMaterial::UNDECORATED_TYPE("WaterOceanMaterial");
const PString WaterOceanMaterial::DECORATED_TYPE("m.WaterOceanMaterial");

GeometryChunk* WsCreateOceanGeometryChunk(const WaterOceanMaterial& material, unsigned int numVertices,
                                          unsigned int numPrimitives, unsigned int numIndices,
                                          unsigned int numFaceNormals, Material::GeometryType type,
                                          GeometryChunkCreateHint* hint, bool waveVertexProgram);

namespace {

void AddTexture(Texture* texture)
{
    if (texture) texture->AddReference();
}
void ReleaseTexture(Texture* texture)
{
    if (texture) texture->ReleaseReference();
}
Material::Result Code(int code) { return Material::Result(code); }

// 0x1002f854: the display frame RenderChunk last ran the interpolation for (Ocean only)
unsigned int lastLerpFrame = 0xffffffffu;

}  // namespace

// 0x10014170
WaterOceanMaterial::WaterOceanMaterial(MaterialManager* manager)
    : WaterMaterial(manager)
    , reflectionTexture(nullptr)
    , vertexProgram(nullptr)
    , interpProgram(nullptr)
    , combiner(nullptr)
    , lerpCombiner(nullptr)
    , vertexType(nullptr)
    , refractiveIndex(1.3333f)
    , color{0.1f, 0.2f, 0.3f, 1.0f}
    , colourScale{1.0f, 1.0f, 1.0f, 1.0f}
    , depthRange(0.1f)
    , depthFalloff{0.1f, 0.1f, 1.0f}
    , waveDir{0.0f, 0.70710678f, -0.70710678f}
    , enableTextureInterpolation(true)
    , enableRefraction(true)
    , elapsedTime(0.0f)
    , waveAttribute0(1.0f)
    , waveAttribute1(1.0f)
    , waveAttribute2(1.0f)
    , scaleNormXY(1.0f)
{
}

// 0x10014330
WaterOceanMaterial::~WaterOceanMaterial()
{
    if (vertexProgram) vertexProgram->ReleaseReference();
    if (combiner) combiner->ReleaseReference();
    if (vertexType) vertexType->ReleaseReference();
    if (lerpCombiner) lerpCombiner->ReleaseReference();
    if (interpProgram) interpProgram->ReleaseReference();
    if (renderTarget) VCall<void>(renderTarget, 0, 1u);
    ReleaseTexture(reflectionTexture);
}

// 0x10014440
Material* WaterOceanMaterial::CreateInstance() const
{
    Material* const instance = Material::CreateInstance(uid, materialManager);
    if (instance) {
        Material::InitInstance(*instance);
        Texture* const source = const_cast<WaterOceanMaterial*>(this)->reflectionTexture;
        auto* const target = reinterpret_cast<Texture**>(reinterpret_cast<unsigned char*>(instance) + 0xe4);
        AddTexture(source);
        ReleaseTexture(*target);
        *target = source;
    }
    return instance;
}

// 0x100140d0
bool WaterOceanMaterial::operator==(const Material& other) const
{
    const auto* const material = dynamic_cast<const WaterOceanMaterial*>(&other);
    return material ? Material::Equals(other) : false;
}

// 0x10005810
void WaterOceanMaterial::SetResourcePriority(float priority) const
{
    auto* const self = const_cast<WaterOceanMaterial*>(this);
    self->resourcePriority = priority;
    if (self->reflectionTexture) VCall<void>(self->reflectionTexture, 0x48, priority);
}

// 0x10014110
const PString& WaterOceanMaterial::GetType() const { return UNDECORATED_TYPE; }

// 0x10014560
void WaterOceanMaterial::Activate(int detail)
{
    if (reflectionTexture) VCall<void>(reflectionTexture, 0x3c, detail);
}

// 0x10014120
void WaterOceanMaterial::Bind(Display* display, ViewPort*, unsigned int pass)
{
    if (pass == 0) SetDisplayState(display);
}

// 0x10005850
void WaterOceanMaterial::Unbind(Display* display, ViewPort*, unsigned int pass)
{
    if (pass == 0) ClearDisplayState(display);
}

void WaterOceanMaterial::CacheChunk(Display*, ViewPort*, GeometryChunk*, const DisplayLightPtrList*,
                                            const Matrix4*) const
{
}
void WaterOceanMaterial::RenderNumChunks(Display*, ViewPort*, GeometryChunk**, const DisplayLightPtrList**,
                                                 const Matrix4**, unsigned int, int) const
{
}
void WaterOceanMaterial::RenderPrimitives(Display*, ViewPort*, GeometryChunk*, const DisplayLightPtrList*,
                                                  const Matrix4*, unsigned int, const unsigned short*, unsigned int,
                                                  DPrimitive, int) const
{
}

// 0x10014750
GeometryChunk* WaterOceanMaterial::CreateGeometryChunk(unsigned int numVertices, unsigned int numPrimitives,
                                                               unsigned int numIndices, unsigned int numFaceNormals,
                                                               GeometryType type, GeometryChunkCreateHint* hint,
                                                               bool waveVertexProgram) const
{
    return WsCreateOceanGeometryChunk(*this, numVertices, numPrimitives, numIndices, numFaceNormals, type, hint,
                                      waveVertexProgram);
}

// 0x10014580
void WaterOceanMaterial::CreateVertexType()
{
    if (vertexType) return;
    auto* const memory = static_cast<VertexType*>(Alloc::New(sizeof(VertexType)));
    if (memory) {
        ::new (memory) VertexType(static_cast<VertexTypeID>(99));
        vertexType = memory;
        vertexType->CreateStreams(1);
        vertexType->CreateItems(0, 4);
        const PString empty;
        vertexType->AddItem(0, static_cast<VertexItemType>(1), -1, static_cast<DVertexItemDataType>(0),
                            static_cast<VertexItemSemanticType>(1), empty, -1, static_cast<VertexType::BoolEnum>(-1));
        vertexType->AddItem(0, static_cast<VertexItemType>(24), 4, static_cast<DVertexItemDataType>(7),
                            static_cast<VertexItemSemanticType>(1), empty, -1, static_cast<VertexType::BoolEnum>(-1));
        vertexType->AddItem(0, static_cast<VertexItemType>(25), 4, static_cast<DVertexItemDataType>(7),
                            static_cast<VertexItemSemanticType>(1), empty, -1, static_cast<VertexType::BoolEnum>(-1));
        vertexType->AddItem(0, static_cast<VertexItemType>(15), -1, static_cast<DVertexItemDataType>(0),
                            static_cast<VertexItemSemanticType>(1), empty, -1, static_cast<VertexType::BoolEnum>(-1));
    }
}

// 0x10005df0 (shared body with Bump)
Material::Result WaterOceanMaterial::SetTexture(int type, const ResourceDatabase* database,
                                                        const PString& name, float amount, const String& request)
{
    if (type != 9) return Code((type == 1 || type == 6) ? 0 : 2);
    auto* const manager = reinterpret_cast<TextureManager*>(
        *reinterpret_cast<void**>(reinterpret_cast<unsigned char*>(materialManager) + 0xc));
    using CreateFn = Texture*(__cdecl*)(TextureManager*, const ResourceDatabase*, const PString&, const String&);
    auto* const table = *reinterpret_cast<CreateFn* const*>(manager);
    Texture* texture = table[3](manager, database, name, request);
    ReleaseTexture(reflectionTexture);
    reflectionTexture = texture;
    if (!texture) return Code(3);
    VCall<void>(texture, 0x48, resourcePriority);
    SetTextureDefinition(9, name, amount);
    return Code(0);
}

// 0x10005eb0 (shared body with Bump)
Material::Result WaterOceanMaterial::SetTexture(int type, const AutoReference<Texture>& texture, float amount)
{
    if (type != 9) return Code((type == 1 || type == 6) ? 0 : 2);
    Texture* const source = texture.Get();
    if (!source) return Code(3);
    AddTexture(source);
    ReleaseTexture(reflectionTexture);
    reflectionTexture = source;
    VCall<void>(reflectionTexture, 0x48, resourcePriority);
    SetTextureDefinition(9, *reinterpret_cast<const PString*>(reinterpret_cast<unsigned char*>(reflectionTexture) + 0x10),
                         amount);
    return Code(0);
}

// 0x10014500
Material::Result WaterOceanMaterial::DuplicateTexture(int type)
{
    if (type != 9) return Code(2);
    if (!reflectionTexture) return Code(3);
    Texture* const copy = VCall<Texture*>(reflectionTexture, 8);
    ReleaseTexture(reflectionTexture);
    reflectionTexture = copy;
    return Code(0);
}

Texture* WaterOceanMaterial::GetTexture(int type) { return type == 9 ? reflectionTexture : nullptr; }
const Texture* WaterOceanMaterial::GetTexture(int type) const { return type == 9 ? reflectionTexture : nullptr; }

// 0x10005870
Material::Result WaterOceanMaterial::IsLoaded() const
{
    if (reflectionTexture && VCall<bool>(reflectionTexture, 0xc)) return Code(0);
    return Code(4);
}

// 0x10013fd0 / 0x10013ff0
void WaterOceanMaterial::SetScaleNormXY(float value) { scaleNormXY = value; }
float WaterOceanMaterial::GetScaleNormXY() const { return scaleNormXY; }

// 0x10014160
void WaterOceanMaterial::EnableTextureInterpolation(bool value) { enableTextureInterpolation = value; }

// 0x10014000
void WaterOceanMaterial::SetWaveAttributes(float a, float b, float c)
{
    waveAttribute0 = a;
    waveAttribute1 = b;
    waveAttribute2 = c;
}

// 0x10015410
void WaterOceanMaterial::Update(float time) { elapsedTime = elapsedTime + time; }

// 0x10014140
void WaterOceanMaterial::SetRefractiveIndex(float value) { refractiveIndex = value; }

// 0x10013fb0 / 0x10013fc0
bool WaterOceanMaterial::SetReflectionType(int) { return false; }
int WaterOceanMaterial::GetReflectionType() const { return 1; }

// 0x100144f0
bool WaterOceanMaterial::Initialize(const ResourceDatabase*, const WaterManagerConfig*, FrameAnimation*,
                                    WaterTextureAnimation*, int)
{
    return false;
}

// 0x10014100
bool WaterOceanMaterial::Equals(const WaterOceanMaterial& other) const { return Material::Equals(other); }

// 0x100144a0 (shared body)
void WaterOceanMaterial::InitInstance(WaterOceanMaterial& instance) const
{
    Material::InitInstance(instance);
    Texture* const source = const_cast<WaterOceanMaterial*>(this)->reflectionTexture;
    AddTexture(source);
    ReleaseTexture(instance.reflectionTexture);
    instance.reflectionTexture = source;
}

// 0x10014830
void WaterOceanMaterial::RenderChunk(Display* display, ViewPort* view, GeometryChunk* chunk,
                                     const DisplayLightPtrList*, const Matrix4* modelView, int) const
{
    const unsigned frame = *reinterpret_cast<const unsigned*>(reinterpret_cast<const unsigned char*>(display) + 0x3c);
    if (frame != lastLerpFrame) {
        if (textureAnimation && enableTextureInterpolation) CalculateLerpTexture(display);
        lastLerpFrame = frame;
    }
    display->SetCullMode((flags & 1) ? static_cast<DCull>(0) : static_cast<DCull>(1));
    if (reflectionTexture) VCall<void>(reflectionTexture, 0x44, 3);
    if (textureAnimation) {
        if (!enableTextureInterpolation) {
            Texture* const texture =
                textureAnimation->GetTexture(frameAnimation ? frameAnimation->GetCurrentFrame() : 0);
            if (texture) VCall<void>(texture, 0x44, 0);
        } else if (renderTarget) {
            VCall<void>(renderTarget, 0x20, 0);
        }
    }
    const VertexProgram* const program = chunk->GetVertexProgram(0);
    VCall<void>(display, 0x54, modelView);
    SetupVertexProgramConstants(display, view->GetCamera(), modelView);
    if (combiner) VCall<void>(combiner, 0x14);
    if (vertexProgram) {
        VCall<void>(vertexProgram, 0x4c);
        VCall<void>(vertexProgram, 0x3c, 1);
    }
    chunk->RenderGeometry(display, view, program, true, 0);
    for (int i = 3; i >= 0; --i) VCall<void>(display, 0x12c, i);
    if (combiner) VCall<void>(combiner, 0x18);
    if (vertexProgram) VCall<void>(vertexProgram, 0x18);
    display->SetCullMode(static_cast<DCull>(1));
}

// 0x1003540
void WaterOceanMaterial::SetDisplayState(Display*) const {}
void WaterOceanMaterial::ClearDisplayState(Display*) const {}

// 0x10015060
void WaterOceanMaterial::CalculateLerpTexture(Display* display) const
{
    FrameAnimation* const animation = frameAnimation;
    display->SetRenderTarget(static_cast<DisplayTexture*>(renderTarget), 0);
    Texture* const first = textureAnimation->GetTexture(animation->GetCurrentFrame());
    Texture* const second =
        textureAnimation->GetTexture((animation->GetCurrentFrame() + 1) % animation->GetNumFrames());

    const float delta = animation->GetDeltaFrame();
    const Vector4 lerp{delta, delta, delta, delta};
    VCall<void>(lerpCombiner, 0x30, 0, &lerp);

    const Vector4 texSize{uvScrollX * 0.5f, uvScrollY * 0.5f, 0.0f, 0.0f};
    const PString directX("DirectX");
    if (VCall<bool>(interpProgram, 0x1c, &directX)) {
        const int reg = interpProgram->GetLocalConstantNumber(PString("texSize"));
        VCall<void>(interpProgram, 0x5c, reg, &texSize);
    }
    VCall<void>(lerpCombiner, 0x14);
    VCall<void>(interpProgram, 0x3c, 1);
    VCall<void>(display, 0xac, 1);
    display->SetDepthTestMode(false);
    VCall<void>(first, 0x44, 0);
    VCall<void>(second, 0x44, 1);
    RenderSquare(display);
    VCall<void>(lerpCombiner, 0x18);
    VCall<void>(interpProgram, 0x18);
    display->SetRenderTarget(nullptr, 0);
    display->SetDepthTestMode(true);
    for (int i = 0; i < 4; ++i) VCall<void>(display, 0x12c, i);
}

// 0x10015340
void WaterOceanMaterial::RenderSquare(Display* display) const
{
    WsDrawLerpSquare(display);
}

// 0x100149e0
void WaterOceanMaterial::SetupVertexProgramConstants(Display*, Camera* camera, const Matrix4* modelView) const
{
    Matrix4 reverse, transposed;
    WsWaterMatrices(camera->GetCachedOrientation(), *modelView, reverse, transposed);

    if (vertexProgram) {
        VCall<void>(vertexProgram, 0x64, 0x14, reverse.m, 3);
        VCall<void>(vertexProgram, 0x64, 0x2b, transposed.m, 3);
        vertexProgram->SetLocalConstant(10, Color{colourScale[0], colourScale[1], colourScale[2], colourScale[3]});
        const Vector4 wave{waveDir[0], waveDir[1], waveDir[2], 0.0f};
        VCall<void>(vertexProgram, 0x5c, 8, &wave);
        if (enableRefraction) {
            const double r = refractiveIndex;
            const float numerator = static_cast<float>(std::pow(1.0 - r, 2.0));
            const double denominator = std::pow(1.0 + r, 2.0);
            const double quotient = static_cast<double>(numerator) / denominator;
            const Vector4 refraction{static_cast<float>(quotient), static_cast<float>(1.0 - quotient), 0.0f, 0.0f};
            VCall<void>(vertexProgram, 0x5c, 9, &refraction);
        }
    }
    if (combiner) {
        combiner->SetConstantRegister(0, Color{color.r, color.g, color.b, 1.0f});
        combiner->SetConstantRegister(1, Color{depthRange, depthFalloff[0], depthFalloff[1], 0.0f});
    }
}

}  // namespace Jet
