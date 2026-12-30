#include "ParticleBone.h"

namespace Jet {

ParticleBone::ParticleBone() = default;
ParticleBone::ParticleBone(const ParticleBone&) = default;
ParticleBone::~ParticleBone() = default;
ParticleBone& ParticleBone::operator=(const ParticleBone&) = default;

Particle* __cdecl ParticleBone::CreateInstance() const
{
    auto* instance = new ParticleBone;
    InitInstance(*instance);
    return instance;
}

void __cdecl ParticleBone::InitInstance(ParticleBone& instance) const
{
    // The cull cache belongs to the instance, not to the template.
    instance.identity = identity;
    instance.scale = scale;
    instance.framePosition = framePosition;
    instance.frameOrientation = frameOrientation;
    instance.frameDistance = frameDistance;
    Particle::InitInstance(instance);
}

int __cdecl ParticleBone::GetID() const { return 23; }
bool __cdecl ParticleBone::IsOfType(int id) const { return id == 23 || id == 1; }
Color __cdecl ParticleBone::GetDebugSphereColor() const { return {1, 0, 0, 0.15f}; }

void __cdecl ParticleBone::Cull(ViewPoint& view, const Matrix4& matrix)
{
    modelView = matrix;
    Particle::Cull(view, matrix);
}

const Matrix4& __cdecl ParticleBone::GetCachedModelView(ViewPort&) const { return modelView; }
bool __cdecl ParticleBone::IsScaleIdentity() const { return identity; }
const Vector3& __cdecl ParticleBone::GetGeometryScale() const { return scale; }
const Vector3& __cdecl ParticleBone::GetFramePosition() const { return framePosition; }
const Quaternion& __cdecl ParticleBone::GetFrameOrientation() const { return frameOrientation; }
float __cdecl ParticleBone::GetFrameDistance() const { return frameDistance; }

void __cdecl ParticleBone::SetGeometryScale(const Vector3& value)
{
    scale = value;
    identity = scale.x == 1 && scale.y == 1 && scale.z == 1;
}

void __cdecl ParticleBone::SetFramePosition(const Vector3& p)
{
    framePosition = p;
    frameDistance = StdMath::Sqrt(p.x * p.x + p.y * p.y + p.z * p.z);
}

void __cdecl ParticleBone::SetFrameOrientation(const Quaternion& value) { frameOrientation = value; }

void __cdecl ParticleBone::ConvertToParent(Vector3& v)
{
    const auto& q = frameOrientation;
    const float x = 2 * q.x, y = 2 * q.y, z = 2 * q.z;
    // Keep the retail order of additions for each row.
    v = {(1 - (y*q.y + z*q.z))*v.x + (q.x*z + q.w*y)*v.z + (q.x*y - q.w*z)*v.y + framePosition.x,
         (1 - (x*q.x + z*q.z))*v.y + (q.y*z - q.w*x)*v.z + (q.x*y + q.w*z)*v.x + framePosition.y,
         (1 - (x*q.x + y*q.y))*v.z + (q.y*z + q.w*x)*v.y + (q.x*z - q.w*y)*v.x + framePosition.z};
}

Quaternion MultiplyFrameOrientation(const Quaternion& q, const Quaternion& v)
{
    return {(q.y*v.z - q.z*v.y) + v.x*q.w + q.x*v.w,
            (q.z*v.x - q.x*v.z) + v.y*q.w + q.y*v.w,
            (q.x*v.y - q.y*v.x) + v.z*q.w + q.z*v.w,
            q.w*v.w - (v.y*q.y + v.z*q.z + v.x*q.x)};
}

void __cdecl ParticleBone::ConvertToParent(Quaternion& v)
{
    v = MultiplyFrameOrientation(frameOrientation, v);
}

}  // namespace Jet
