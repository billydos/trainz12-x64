#include "FlyThrough.h"

#include <jet/Config.h>
#include <jet/Render3DCorePrimitives.h>
#include <jet/Resource.h>

#include <bit>

namespace Jet {
namespace {

constexpr unsigned int steps = 20;

float X87Store(float value)
{
    auto bits = std::bit_cast<unsigned int>(value);
    if ((bits & 0x7fffffffu) > 0x7f800000u)
        bits |= 0x00400000u;
    return std::bit_cast<float>(bits);
}

void Sample(const SplineSegmentArray::Iterator& path, const SplineSegmentArray::Iterator& lookAt,
            float ratio, Vector3& position, Quaternion& orientation)
{
    using namespace SplinesDetail;
    (*path)->GetPositionByRatio(ratio, position);
    Vector3 target;
    (*lookAt)->GetPositionByRatio(ratio, target);
    Vector3 direction(Sub(target.x, position.x), Sub(target.y, position.y), Sub(target.z, position.z));
    const float squared = Add(Add(Mul(direction.z, direction.z), Mul(direction.y, direction.y)),
                              Mul(direction.x, direction.x));
    if (squared == 0.0f)
        direction = Vector3(0.0f, 1.0f, 0.0f);
    orientation.SetYAxis(direction, Vector3(0.0f, 0.0f, 1.0f));
}

}

FlyThrough::FlyThrough() = default;
FlyThrough::FlyThrough(const FlyThrough& other) = default;
FlyThrough& FlyThrough::operator=(const FlyThrough& other) = default;

FlyThrough::~FlyThrough()
{
    for (unsigned int index = 0; index < paths.Count(); ++index) {
        delete paths[index];
        paths[index] = nullptr;
    }
}

FlyThrough::Path::~Path()
{
    ClearSplines();
}

void FlyThrough::Path::ClearSplines()
{
    delete spline;
    spline = nullptr;
    delete lookAtSpline;
    lookAtSpline = nullptr;
}

void __cdecl FlyThrough::SetSpeed(float value, int index)
{
    // At 0x39a9 the original also writes through paths[-1] after updating the current path.
    const int selected = index == -1 ? current : index;
    if (static_cast<unsigned>(selected) >= paths.Count()) return;
    paths[selected]->speed = value;
    if (index == -1) speed = value;
}

void __cdecl FlyThrough::TestRender(Particle* parent, RenderKernel* kernel)
{
    auto attach = [&](const Spline& spline, const Color& color, unsigned samples) {
        auto* line = new RenderSpline;
        line->Init(kernel, color, spline, samples, 0);
        parent->Add(line);
    };
    for (unsigned index = 0; index < paths.Count(); ++index) {
        attach(*paths[index]->spline, {1, 0, 0, 1}, 100);
        attach(*paths[index]->lookAtSpline, {0, 0, 1, 1}, 10);
    }
}

bool __cdecl FlyThrough::LoadConfigData(ResourceDatabase* database, const ConfigData& config)
{
    const ConfigData& settings = config(PString("FlyThrough"));
    if (!settings)
        return false;
    looping = true;
    settings(PString("Loop")) >> looping;
    const PString pathKey("Path");
    const int count = settings.Count(pathKey);
    if (!count)
        return false;

    const auto readDefinition = [&](SplineDefinition& definition, const ConfigData& name) {
        if (!name)
            return false;
        File::Path path(fileName.Text());
        path.DelName(false);
        path.AddPath(static_cast<const char*>(name));
        path.Normalize();
        return definition.ReadTextFile(database, path.text);
    };
    for (int index = 0; index < count; ++index) {
        const ConfigData& entry = settings(pathKey, index);
        Path* path = new Path;
        paths.Add(path);
        path->speed = 1.0f;
        entry(PString("Speed")) >> path->speed;
        if (!readDefinition(path->pathDefinition, entry(PString("Spline"))) ||
            !readDefinition(path->lookAtDefinition, entry(PString("LookAtSpline"))))
            return false;
    }
    return InitSplines();
}

bool __cdecl FlyThrough::LoadFile(ResourceDatabase* database, const PString& name)
{
    fileName = name;
    ConfigParser parser;
    if (parser.Parse(database->GetFileName(name).Text()).code != 0)
        return false;
    return LoadConfigData(database, parser.Root());
}

bool __cdecl FlyThrough::SaveConfigData(ConfigData& config, const DynamicArray<PString>& splineNames,
                                        const DynamicArray<PString>& lookAtNames, bool includeVersion)
{
    if (includeVersion)
        config.New(PString("version")) << 1.0f;
    ConfigData& settings = config.New(PString("FlyThrough"));
    settings.New(PString("Loop")) << looping;
    ConfigData& path = settings.New(PString("Path"));
    auto spline = splineNames.First();
    auto lookAt = lookAtNames.First();
    for (unsigned int index = 0; index < paths.Count(); ++index, ++spline, ++lookAt) {
        path.New(PString("Speed")) << X87Store(paths[index]->speed);
        path.New(PString("Spline")) << *spline;
        path.New(PString("LookAtSpline")) << *lookAt;
    }
    return true;
}

bool __cdecl FlyThrough::SaveFile(ResourceDatabase* database, const PString& name,
                                  const DynamicArray<PString>& splineNames, const DynamicArray<PString>& lookAtNames)
{
    File file;
    ConfigData config(PString("FlyFile"));
    if (!name.Text() || splineNames.Count() != paths.Count() || lookAtNames.Count() != paths.Count())
        return false;
    if (file.Open(database ? database->GetFileName(name).Text() : name.Text(), File::CREATE_WRITE, 0).code != 0)
        return false;
    const bool written = SaveConfigData(config, splineNames, lookAtNames, true) && config.Write(file, 0);
    file.Close();
    if (!written)
        return false;

    auto spline = splineNames.First();
    auto lookAt = lookAtNames.First();
    for (unsigned int index = 0; index < paths.Count(); ++index, ++spline, ++lookAt) {
        if (!paths[index]->pathDefinition.WriteTextFile(database, spline->Text()) ||
            !paths[index]->lookAtDefinition.WriteTextFile(database, lookAt->Text()))
            return false;
    }
    return true;
}

bool __cdecl FlyThrough::InitSplines()
{
    pathSegment = {};
    lookAtSegment = {};
    for (unsigned int index = 0; index < paths.Count(); ++index) {
        Path& path = *paths[index];
        path.ClearSplines();
        path.spline = path.pathDefinition.CreateSpline();
        path.lookAtSpline = path.lookAtDefinition.CreateSpline();
        const auto count = path.spline ? path.spline->segments.Count() : 0;
        if (!count || !path.lookAtSpline || count != path.lookAtSpline->segments.Count()) {
            path.ClearSplines();
            return false;
        }
    }
    if (paths.IsEmpty()) {
        finalPosition = Vector3(0.0f, 0.0f, 0.0f);
        finalOrientation.SetZAxis(Vector3(0.0f, -1.0f, 0.0f), Vector3(0.0f, 0.0f, 1.0f));
    } else {
        const Path& last = *paths[paths.Count() - 1];
        Sample(last.spline->segments.Last(), last.lookAtSpline->segments.Last(), 1.0f,
               finalPosition, finalOrientation);
    }
    Reset();
    return true;
}

void FlyThrough::BeginPath(int index)
{
    const Path& path = *paths[index];
    pathSegment = path.spline->segments.First();
    lookAtSegment = path.lookAtSpline->segments.First();
    speed = path.speed;
    current = index;
}

void __cdecl FlyThrough::Reset()
{
    if (paths.IsEmpty())
        return;
    BeginPath(0);
    distance = 0.0f;
    segmentLength = pathSegment.node ? (*pathSegment)->GetLength(0.0f, 1.0f, steps) : 0.0f;
}

bool FlyThrough::Advance(float elapsed)
{
    using namespace SplinesDetail;
    if (!pathSegment.node || !lookAtSegment.node)
        return false;
    distance = Add(Mul(elapsed, speed), distance);
    while (distance > segmentLength) {
        distance = Sub(distance, segmentLength);
        ++pathSegment;
        ++lookAtSegment;
        if (!pathSegment.node || !lookAtSegment.node) {
            int next = current + 1;
            if (next == static_cast<int>(paths.Count())) {
                if (!looping)
                    return false;
                next = 0;
            }
            distance = Mul(Div(distance, speed), paths[next]->speed);
            BeginPath(next);
        }
        segmentLength = (*pathSegment)->GetLength(0.0f, 1.0f, steps);
    }
    return true;
}

bool __cdecl FlyThrough::GetNextPoint(float elapsed, Vector3& position, Quaternion& orientation)
{
    if (!Advance(elapsed)) {
        position = finalPosition;
        orientation = finalOrientation;
        return false;
    }
    const float ratio = (*pathSegment)->GetRatio(distance, 0.0f, 1.0f, steps);
    Sample(pathSegment, lookAtSegment, ratio, position, orientation);
    return true;
}

void __cdecl FlyThrough::AddPoint(const Vector3&, const Vector3&)
{
}

void __cdecl FlyThrough::ResetPointArrays()
{
}

bool __cdecl FlyThrough::GetLoopingFlag()
{
    return looping;
}

void __cdecl FlyThrough::SetLoopingFlag(bool enabled)
{
    if (looping != enabled) {
        looping = enabled;
        InitSplines();
    }
}

FlyThrough::Path& FlyThrough::ClampedPath(int index)
{
    const int last = static_cast<int>(paths.Count()) - 1;
    return *paths[index == -1 ? current : index > last ? last : index];
}

float __cdecl FlyThrough::GetSpeed(int index)
{
    return index == -1 ? speed : ClampedPath(index).speed;
}

const Spline* __cdecl FlyThrough::GetSpline(int index)
{
    if (index >= static_cast<int>(paths.Count()))
        return nullptr;
    return paths[index == -1 ? current : index]->spline;
}

const Spline* __cdecl FlyThrough::GetLookAtSpline(int index)
{
    if (index >= static_cast<int>(paths.Count()))
        return nullptr;
    return paths[index == -1 ? current : index]->lookAtSpline;
}

SplineDefinition& __cdecl FlyThrough::GetPathSplineDefinition(int index)
{
    return ClampedPath(index).pathDefinition;
}

SplineDefinition& __cdecl FlyThrough::GetLookAtSplineDefinition(int index)
{
    return ClampedPath(index).lookAtDefinition;
}

}
