#pragma once

#include <jet/DynamicArray.h>

namespace Jet {

class Camera;
class Sphere;

class ObjectLOD {
public:
    enum CalcPoint { Center, Nearest, Farthest };
    ObjectLOD();
    ObjectLOD(const ObjectLOD& source);
    ObjectLOD& operator=(const ObjectLOD& source);
    virtual ~ObjectLOD();
    JET_HEAP_OBJECT

    bool __cdecl Init(const Array<float, 128>& values, CalcPoint point);
    virtual float __cdecl FindLOD(const Sphere& sphere, const Camera* camera);
    virtual unsigned __cdecl FindLODIndex(const Sphere& sphere, const Camera* camera);
    virtual unsigned __cdecl FindLODIndex(float value);
    const Array<float, 128>& __cdecl GetLevels() const;
    float __cdecl GetLastLOD() const;
    unsigned __cdecl GetCurrentIndex() const;
    void __cdecl SetCalcPoint(CalcPoint point);
    CalcPoint __cdecl GetCalcPoint() const;
    void __cdecl SetCalcMultiplier(float value);
    float __cdecl GetCalcMultiplier() const;
    void __cdecl SetPopOffset(float value);
    float __cdecl GetPopOffset() const;

protected:
    void __cdecl InitInstance(ObjectLOD& target) const;
    Array<float, 128> levels;
    float maximum = 1;
    unsigned index = 0;
    float multiplier = 1;
    float popOffset = 0;
    CalcPoint calcPoint = Center;
    float lastLOD = 0;
};
JET_LAYOUT32(sizeof(ObjectLOD) == 0x28);

}
