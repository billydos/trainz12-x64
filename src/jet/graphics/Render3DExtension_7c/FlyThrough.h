#pragma once

#include <jet/DynamicArray.h>
#include <jet/Render3DCoreSplines.h>

namespace Jet {

class Particle;
class RenderKernel;

class FlyThrough {
public:
    JET_HEAP_OBJECT
    FlyThrough();
    FlyThrough(const FlyThrough& other);
    FlyThrough& operator=(const FlyThrough& other);
    virtual ~FlyThrough();

    bool __cdecl LoadConfigData(ResourceDatabase* database, const ConfigData& config);
    bool __cdecl LoadFile(ResourceDatabase* database, const PString& name);
    bool __cdecl SaveConfigData(ConfigData& config, const DynamicArray<PString>& splineNames,
                                const DynamicArray<PString>& lookAtNames, bool includeVersion);
    bool __cdecl SaveFile(ResourceDatabase* database, const PString& name,
                          const DynamicArray<PString>& splineNames, const DynamicArray<PString>& lookAtNames);
    bool __cdecl InitSplines();
    void __cdecl Reset();
    bool __cdecl GetNextPoint(float elapsed, Vector3& position, Quaternion& orientation);
    void __cdecl AddPoint(const Vector3& position, const Vector3& lookAt);
    bool __cdecl GetLoopingFlag();
    void __cdecl SetLoopingFlag(bool enabled);
    float __cdecl GetSpeed(int index);
    void __cdecl SetSpeed(float value, int index);
    void __cdecl TestRender(Particle* parent, RenderKernel* kernel);
    const Spline* __cdecl GetSpline(int index);
    const Spline* __cdecl GetLookAtSpline(int index);
    SplineDefinition& __cdecl GetPathSplineDefinition(int index);
    SplineDefinition& __cdecl GetLookAtSplineDefinition(int index);

protected:
    void __cdecl ResetPointArrays();

public:
    struct Path {
        JET_HEAP_OBJECT
        ~Path();
        void ClearSplines();

        float speed = 0.0f;
        SplineDefinition pathDefinition;
        SplineDefinition lookAtDefinition;
        Spline* spline = nullptr;
        Spline* lookAtSpline = nullptr;
    };

    PString fileName;
    int current = 0;
    Array<Path*, 128> paths;
    SplineSegmentArray::Iterator pathSegment;
    SplineSegmentArray::Iterator lookAtSegment;
    bool looping = true;
    float distance = 0.0f;
    float speed = 0.0f;
    float segmentLength = 10.0f;
    Vector3 finalPosition;
    Quaternion finalOrientation;

private:
    Path& ClampedPath(int index);
    void BeginPath(int index);
    bool Advance(float elapsed);
};

JET_LAYOUT32(sizeof(FlyThrough::Path) == 0x54);
JET_LAYOUT32(offsetof(FlyThrough::Path, spline) == 0x4c);
JET_LAYOUT32(sizeof(FlyThrough) == 0x5c);
JET_LAYOUT32(offsetof(FlyThrough, paths) == 0x0c);
JET_LAYOUT32(offsetof(FlyThrough, pathSegment) == 0x18);
JET_LAYOUT32(offsetof(FlyThrough, looping) == 0x30);
JET_LAYOUT32(offsetof(FlyThrough, finalPosition) == 0x40);

}
