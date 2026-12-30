#include "ObjectLOD.h"
#include "ProjectorFloat.h"

#include <jet/Render3DCoreCamera.h>

namespace Jet {
using ProjectorDetail::Stored;

namespace {
void CopyLevels(Array<float, 128>& target, const Array<float, 128>& source, unsigned capacity)
{
    target.RemoveAll();
    target.Reserve(capacity);
    for (unsigned i = 0; i < source.Count(); ++i) target.Add(Stored(source[i]));
}
}

ObjectLOD::ObjectLOD() = default;
ObjectLOD::ObjectLOD(const ObjectLOD& source) { *this = source; }
ObjectLOD& ObjectLOD::operator=(const ObjectLOD& source)
{
    CopyLevels(levels, source.levels, source.levels.Size());
    maximum = Stored(source.maximum);
    index = source.index;
    multiplier = Stored(source.multiplier);
    popOffset = Stored(source.popOffset);
    calcPoint = source.calcPoint;
    lastLOD = Stored(source.lastLOD);
    return *this;
}
ObjectLOD::~ObjectLOD() = default;

const Array<float, 128>& __cdecl ObjectLOD::GetLevels() const { return levels; }
float __cdecl ObjectLOD::GetLastLOD() const { return lastLOD; }
unsigned __cdecl ObjectLOD::GetCurrentIndex() const { return index; }
void __cdecl ObjectLOD::SetCalcPoint(CalcPoint point) { calcPoint = point; }
ObjectLOD::CalcPoint __cdecl ObjectLOD::GetCalcPoint() const { return calcPoint; }
void __cdecl ObjectLOD::SetCalcMultiplier(float value) { multiplier = value; }
float __cdecl ObjectLOD::GetCalcMultiplier() const { return multiplier; }
void __cdecl ObjectLOD::SetPopOffset(float value) { popOffset = value; }
float __cdecl ObjectLOD::GetPopOffset() const { return popOffset; }

bool __cdecl ObjectLOD::Init(const Array<float, 128>& values, CalcPoint point)
{
    if (!levels.IsEmpty() || values.IsEmpty()) return false;
    CopyLevels(levels, values, values.Count());
    index = levels.Count() - 1;
    maximum = levels[index];
    calcPoint = point;
    return true;
}

void __cdecl ObjectLOD::InitInstance(ObjectLOD& target) const
{
    target.calcPoint = calcPoint;
    target.index = index;
    target.lastLOD = Stored(lastLOD);
    target.maximum = Stored(maximum);
    target.popOffset = Stored(popOffset);
    target.multiplier = Stored(multiplier);
    CopyLevels(target.levels, levels, levels.Count());
}

float __cdecl ObjectLOD::FindLOD(const Sphere& sphere, const Camera* camera)
{
    struct CameraAccess : Camera {
        using Camera::GetRelevantWidth;
        using Camera::GetRelevantHeight;
    };
    const float width = (camera->*&CameraAccess::GetRelevantWidth)();
    const float height = (camera->*&CameraAccess::GetRelevantHeight)();
    const float halfExtent = (width > height ? width : height) * 0.5f;
    const float offset = calcPoint == Nearest ? -sphere.radius : calcPoint == Farthest ? sphere.radius : 0.0f;
    const Vector3& pos = camera->GetPosition();
    const Vector3 forward = camera->GetForward();
    const float depth = forward.z * (sphere.center.z - pos.z) + forward.y * (sphere.center.y - pos.y)
                      + forward.x * (sphere.center.x - pos.x) + offset;
    float level = maximum;
    if (!(depth <= 0)) {
        level = sphere.radius / ((halfExtent / camera->GetNearClipDistance()) * depth);
        if (level > maximum) level = maximum;
    }
    lastLOD = multiplier * level;
    return lastLOD;
}

unsigned __cdecl ObjectLOD::FindLODIndex(const Sphere& sphere, const Camera* camera)
{
    return FindLODIndex(FindLOD(sphere, camera));
}

unsigned __cdecl ObjectLOD::FindLODIndex(float value)
{
    const float lower = value - popOffset;
    if (lower > levels[index]) {
        while (index + 1 < levels.Count()) {
            if (levels[++index] > lower) break;
        }
    } else {
        const float upper = popOffset + value;
        while (index && !(upper > levels[index - 1])) --index;
    }
    return index;
}

}
