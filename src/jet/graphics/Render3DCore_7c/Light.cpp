// Unit U7 of Render3DCore_7c: Jet::Light and Jet::AmbientLight, transcribed from the TS12 assembly.
//
// Light is DisplayLight (0x50) followed by Particle (0x12c) and the lighting-begin byte at 0x17c: 0x180 bytes.
// Its primary vtable is DisplayLight's eight slots plus SetLightingBegin and operator==(const Light&); the
// secondary one is Particle's. All virtual members are __cdecl, constructors are __thiscall and Light's
// operator= is __cdecl.
#include <jet/Render3DCoreLights.h>
#include <jet/RenderSystem.h>

#include <new>

namespace Jet {

namespace {

// Preserve the original SSE operand order for NaN payloads.
float fmul(float a, float b)
{
    __asm {
        movss xmm0, a
        mulss xmm0, b
        movss a, xmm0
    }
    return a;
}

}  // namespace

// ---------------------------------------------------------------------------------------------------------------
// Light (0x10007b60..0x10008a40)

Light::Light(DLightTypes type) : DisplayLight(type), Particle(), lightingBegin(1)
{
}

Light::Light(DLightTypes type, const Vector3& position, float radius) : DisplayLight(type), Particle(), lightingBegin(1)
{
    Particle::SetPosition(position);
    SetRange(radius);
}

Light::Light(const Light& o) : DisplayLight(o), Particle(o), lightingBegin(o.lightingBegin)
{
}

Light::~Light() {}

// 0x7e90
bool __cdecl Light::operator==(const Light& o) const
{
    if (!DisplayLight::operator==(o)) return false;
    if (lightingBegin != o.lightingBegin) return false;

    const Vector3& d2 = o.GetLightDirection();
    const Vector3& d1 = GetLightDirection();
    if (!(d1.x == d2.x && d1.y == d2.y && d1.z == d2.z)) return false;

    const Vector3& p2 = o.GetLightPosition();
    const Vector3& p1 = GetLightPosition();
    return p1.x == p2.x && p1.y == p2.y && p1.z == p2.z;
}

// 0x7f60
Light& __cdecl Light::operator=(const Light& o)
{
    SetLightPosition(o.GetLightPosition());
    SetLightDirection(o.GetLightDirection());
    DisplayLight::operator=(o);
    return *this;
}

// 0x7d90 (the AmbientLight export shares this code)
void Light::InitInstance(Light& o) const
{
    Particle::InitInstance(o);
    DisplayLight::InitInstance(o);
    o.lightingBegin = 0;
}

// 0x7dd0
int __cdecl Light::GetID() const
{
    return 5;
}

// 0x7de0
bool __cdecl Light::IsOfType(int id) const
{
    return id == 5 || id == 1;
}

// 0x7e00
void __cdecl Light::SetLightingBegin()
{
    lightingBegin = 1;
}

// 0x7e10
const Vector3& __cdecl Light::GetLightPosition() const
{
    return GetGlobalPosition();
}

// 0x7e30
void __cdecl Light::SetLightPosition(const Vector3& position)
{
    if (Particle* const parent = GetParent()) {
        Vector3 local = position;
        parent->GlobalToLocal(local);
        SetPosition(local);
    } else {
        SetPosition(position);
    }
}

// 0x79e0: Light has neither a diffuse contribution nor a direction. Its three
// slots return zero in EAX, unlike the concrete lights' empty void setters.
#define LIGHT_ZERO { __asm xor eax, eax __asm ret }
__declspec(naked) void __cdecl Light::BatchCalculateDiffuse(Display*, int, LightVertexPtr, LightVertexPtr,
                                                            LightColorPtr, const Matrix4&, const Matrix4&,
                                                            Material*) const LIGHT_ZERO
__declspec(naked) void __cdecl Light::SetLightDirection(const Vector3&) LIGHT_ZERO
__declspec(naked) const Vector3& __cdecl Light::GetLightDirection() const LIGHT_ZERO
#undef LIGHT_ZERO

// ---------------------------------------------------------------------------------------------------------------
// AmbientLight (0x10007fa0..0x100083b0 and 0x10070440)

AmbientLight::AmbientLight() : Light(static_cast<DLightTypes>(0))
{
    const Color white{1.0f, 1.0f, 1.0f, 1.0f};
    SetAmbient(white);
}

AmbientLight::AmbientLight(const Vector3& position, float radius, const Color& color)
    : Light(static_cast<DLightTypes>(0), position, radius)
{
    SetAmbient(color);
}

AmbientLight::AmbientLight(const AmbientLight& o) : Light(o) {}

AmbientLight::~AmbientLight() {}

AmbientLight& AmbientLight::operator=(const AmbientLight& o)
{
    Light::operator=(o);
    return *this;
}

// 0x8180
Particle* __cdecl AmbientLight::CreateInstance() const
{
    AmbientLight* const instance = static_cast<AmbientLight*>(Alloc::New(sizeof(AmbientLight)));
    if (!instance) return nullptr;
    ::new (instance) AmbientLight();
    InitInstance(*instance);
    return static_cast<Particle*>(instance);
}

// 0x8220
int __cdecl AmbientLight::GetID() const
{
    return 6;
}

// 0x8230
bool __cdecl AmbientLight::IsOfType(int id) const
{
    return id == 6 || id == 5 || id == 1;
}

// 0x8250: the light's ambient colour (through the material's diffuse block at +0x44 when one is given) is
// converted once and added to every colour item; the destination alpha is kept. The colours advance by the
// item stride; positions, normals and the matrices are not read here.
void __cdecl AmbientLight::BatchCalculateDiffuse(Display* display, int count, LightVertexPtr positions,
                                                 LightVertexPtr normals, LightColorPtr colors, const Matrix4& world,
                                                 const Matrix4& view, Material* material) const
{
    (void)display;
    (void)positions;
    (void)normals;
    (void)world;
    (void)view;

    const Color& ambient = GetAmbient();
    Color scaled;
    const Color* source;
    if (material) {
        const float* const m = reinterpret_cast<const float*>(material);
        scaled.r = fmul(ambient.r, m[0x44 / 4]);
        scaled.g = fmul(ambient.g, m[0x48 / 4]);
        scaled.b = fmul(ambient.b, m[0x4c / 4]);
        scaled.a = m[0x50 / 4];
        source = &scaled;
    } else {
        source = &ambient;
    }
    const unsigned long packed = Display::ConvertColor(*source);

    unsigned long* out = colors.data;
    for (int i = 0; i < count; ++i) {
        const unsigned long d = *out;
        unsigned int b0 = (d & 0xff) + (packed & 0xff);
        if (b0 > 0xff) b0 = 0xff;
        unsigned int b1 = ((d >> 8) & 0xff) + ((packed >> 8) & 0xff);
        if (b1 > 0xff) b1 = 0xff;
        unsigned int b2 = ((d >> 16) & 0xff) + ((packed >> 16) & 0xff);
        if (b2 > 0xff) b2 = 0xff;
        *out = b0 | (d & 0xff000000) | (b2 << 16) | (b1 << 8);
        out = reinterpret_cast<unsigned long*>(reinterpret_cast<unsigned char*>(out) + colors.stride);
    }
}

void __cdecl AmbientLight::SetLightDirection(const Vector3&)
{
}

// 0x83b0
const Vector3& __cdecl AmbientLight::GetLightDirection() const
{
    static const Vector3 zero{0.0f, 0.0f, 0.0f};
    return zero;
}

// 0x7d90
void __cdecl AmbientLight::InitInstance(AmbientLight& o) const
{
    Light::InitInstance(o);
}

}  // namespace Jet
