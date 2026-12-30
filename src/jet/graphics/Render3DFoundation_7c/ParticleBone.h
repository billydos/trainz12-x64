#pragma once

#include <jet/Render3DCoreParticle.h>
#include <jet/SmallTypes.h>

namespace Jet {

Quaternion MultiplyFrameOrientation(const Quaternion& q, const Quaternion& v);

class ParticleBone : public Particle {
public:
    ParticleBone();
    ParticleBone(const ParticleBone&);
    ~ParticleBone() override;
    ParticleBone& operator=(const ParticleBone&);

    Particle* __cdecl CreateInstance() const override;
    int __cdecl GetID() const override;
    bool __cdecl IsOfType(int id) const override;
    void __cdecl Cull(ViewPoint&, const Matrix4&) override;
    const Matrix4& __cdecl GetCachedModelView(ViewPort&) const;
    bool __cdecl IsScaleIdentity() const;
    const Vector3& __cdecl GetGeometryScale() const;
    void __cdecl SetGeometryScale(const Vector3&);
    const Vector3& __cdecl GetFramePosition() const;
    void __cdecl SetFramePosition(const Vector3&);
    const Quaternion& __cdecl GetFrameOrientation() const;
    void __cdecl SetFrameOrientation(const Quaternion&);
    float __cdecl GetFrameDistance() const;
    void __cdecl ConvertToParent(Vector3&);
    void __cdecl ConvertToParent(Quaternion&);

protected:
    void __cdecl InitInstance(ParticleBone& instance) const;
    virtual Color __cdecl GetDebugSphereColor() const;

private:
    Matrix4 modelView;
    bool identity = true;
    Vector3 scale{1, 1, 1};
    Vector3 framePosition{0, 0, 0};
    Quaternion frameOrientation{0, 0, 0, 1};
    float frameDistance = 0;
};
JET_LAYOUT32(sizeof(ParticleBone) == 0x19c);

}  // namespace Jet
