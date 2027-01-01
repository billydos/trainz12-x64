#include "../graphics/Render3DFoundation_7c/GeometryConfigData.h"
#include <jet/Config.h>
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace {
using namespace Jet;
using Geometry = GeometryConfigData;
unsigned checks;

void Check(bool ok, const char* label)
{
    ++checks;
    if (!ok) {
        std::fprintf(stderr, "geometryconfig: %s failed at check %u\n", label, checks);
        std::exit(1);
    }
}

template<class T>
void Same(const T& a, const T& b, const char* label)
{
    Check(!std::memcmp(&a, &b, sizeof(T)), label);
}

struct Object {
    HMODULE module;
    alignas(Geometry) unsigned char storage[sizeof(Geometry)]{};
    Geometry* config;

    template<class T> T Proc(const char* name)
    {
        auto p = GetProcAddress(module, name);
        Check(p != nullptr, name);
        return reinterpret_cast<T>(p);
    }
    explicit Object(HMODULE m) : module(m)
    {
        config = Proc<Geometry*(__thiscall*)(void*)>("??0GeometryConfigData@Jet@@QAE@XZ")(storage);
        Check(*reinterpret_cast<void**>(storage) == reinterpret_cast<void*>(GetProcAddress(m, "??_7GeometryConfigData@Jet@@6B@")), "vftable");
    }
    ~Object() { Proc<void(__thiscall*)(Geometry*)>("??1GeometryConfigData@Jet@@UAE@XZ")(config); }
    bool Load(const ConfigData& data, bool rest)
    {
        using LoadFn = bool(__cdecl*)(Geometry*, const ConfigData&, bool, bool, bool, const char*);
        return Proc<LoadFn>("?LoadConfigData@GeometryConfigData@Jet@@QAA_NABVConfigData@2@_N11PBD@Z")(
            config, data, false, false, rest, "unit.im");
    }
};

void BuildScene(ConfigData& data, bool invalid, bool badFace, int lastUV = 2)
{
    ConfigData& scene = data(PString("Scenes"))(PString("Scene"));
    scene(PString("Units"))(PString("Meters")) << 0.5f;
    scene(PString("AnimationStartFrame")) << 3;
    scene(PString("AnimationEndFrame")) << 4;
    scene(PString("AnimationCompressionErrorTolerance")) << 0.002f;
    scene(PString("AnimationCompressionErrorToleranceUser")) << PString("exporter");
    scene(PString("XRefFileName")) << PString("reference.im");
    ConfigData& options = scene(PString("ExporterOptions"));
    options(PString("TexturesRoot")) << PString("assets");
    options(PString("BuildNeighborArray")) << true;
    options(PString("DefaultMaterialColor")) << true;
    options(PString("DisableAutoBillboard")) << true;
    ConfigData& socket = scene(PString("Node"), PString("Attachment"));
    socket(PString("Id")) << 6;
    socket(PString("Name")) << PString("a.test");
    socket(PString("Position")) << Vector3(3, 5, 7);
    ConfigData& root = scene(PString("Node"), PString("Bone"));
    ConfigData& child = root(PString("Node"), PString("Bone"));
    child(PString("ParentId")) << 12;
    ConfigData& animation = data(PString("Animations"))(PString("Animation"));
    animation(PString("NumBones")) << 2;
    animation(PString("Rate")) << 30;
    animation(PString("Duration")) << 0.5f;
    animation(PString("Scale")) << 0.25f;
    for (int i = 0; i < 2; ++i) {
        ConfigData& bone = i ? child : root;
        bone(PString("Id")) << 12 + i;
        bone(PString("Name")) << PString(i ? "child" : "root");
        bone(PString("Position")) << Vector3(1, 2, i ? 8.f : 3.f);
        bone(PString("Orientation")) << Quaternion{0, 0, 0.6f, 0.8f};
        bone(PString("RestPosition")) << Vector3(i ? 7.f : 1.f, 2, 0);
        ConfigData& track = animation(PString("Track"));
        track(PString("BoneId")) << 12 + i;
        float times[] = {0, 0.5f}, positions[] = {1, 2, float(i), 4, float(i+4), 6};
        float rotations[] = {0, 0, 0, 1, 0, 0.8f, 0, 0.6f};
        float scales[] = {1, 1, 1, 2, 3, 4};
        track(PString("Time")).SetFloatArray(times, 2);
        track(PString("Position")).SetFloatArray(positions, 6);
        track(PString("Orientation")).SetFloatArray(rotations, invalid && i ? 4 : 8);
        track(PString("Scale")).SetFloatArray(scales, 6);
    }
    ConfigData& event = animation(PString("Events"))(PString("Event"));
    event(PString("Name")) << PString("marker");
    event(PString("Time")) << 1;
    event(PString("Type")) << PString("aTtAcH");

    ConfigData& material = data(PString("Materials"))(PString("Material"));
    material(PString("Name")) << PString("test.m.notex");
    material(PString("Id")) << 9;
    material(PString("TwoSided")) << true;
    material(PString("Opacity")) << 0.5f;
    ConfigData& node = scene(PString("Node"), PString("Geometry"));
    node(PString("Id")) << 5;
    node(PString("Position")) << Vector3(1, 2, 3);
    node(PString("Orientation")) << Quaternion{0, 0, 0.6f, 0.8f};
    ConfigData& mesh = node(PString("Mesh"));
    mesh(PString("Winding")) << PString("ccw");
    ConfigData& soup = mesh(PString("Soup"));
    ConfigData& points = soup(PString("Vertices"));
    float p[] = {0,0,0, 0,2,0, 3,0,0, 3,2,0};
    float rgb[] = {0.5f,0,1, 0,1,0, 2,0,-1, 0,0,0};
    float opacity[] = {0.5f,1,0,1};
    float uv[] = {0,0, 0,1, 1,0, 1,1};
    points(PString("Position")).SetFloatArray(p, 12);
    points(PString("Diffuse")).SetFloatArray(rgb, 12);
    points(PString("DiffuseAlpha")).SetFloatArray(opacity, 4);
    points(PString("Texture")).SetFloatArray(uv, 8);
    ConfigData& faces = soup(PString("Faces"));
    int indices[] = {0,1,2, 1,3,2, 0,1,2, 1,3,2}, ids[] = {9,9,9,9};
    if (badFace) indices[11] = 4;
    float normals[] = {0,0,1, 0,0,1, 0,0,1, 0,0,1};
    faces(PString("NumFaces")) << 4;
    faces(PString("Position")).SetIntArray(indices, 12);
    faces(PString("Material")).SetIntArray(ids, 4);
    faces(PString("Diffuse")).SetIntArray(indices, 12);
    if (!badFace) indices[11] = lastUV;
    faces(PString("Texture")).SetIntArray(indices, 12);
    faces(PString("FaceNormal")).SetFloatArray(normals, 12);
    ConfigData& influence = mesh(PString("Influences"))(PString("Influence"));
    influence(PString("BoneRef")) << 12;
    ConfigData& binding = influence(PString("Vertices"));
    int bound[] = {0,1,2,3};
    binding(PString("Index")).SetIntArray(bound, 4);
    binding(PString("Position")).SetFloatArray(p, 12);
    binding(PString("Weight")).SetFloatArray(opacity, 4);
}

void Compare(Geometry& a, Geometry& b, bool valid)
{
    Same(a.GetOrientation(), b.GetOrientation(), "orientation");
    Check(a.GetBuildNeighborArray() == b.GetBuildNeighborArray() && a.GetDefaultMaterialColor() == b.GetDefaultMaterialColor() &&
          a.GetDisableAutoBillboard() == b.GetDisableAutoBillboard() && a.GetTexturesRoot() == b.GetTexturesRoot(), "options");
    Check(a.GetXRefFileName() == b.GetXRefFileName() && a.GetAnimationErrorTolerance() == b.GetAnimationErrorTolerance() &&
          a.GetAnimationErrorOverrideUser() == b.GetAnimationErrorOverrideUser(), "animation options");
    Check(a.GetNumAttachments() == 1 && b.GetNumAttachments() == 1 && a.GetAttachmentName(0) == b.GetAttachmentName(0), "attachment");
    Same(a.GetAttachmentPosition(0), b.GetAttachmentPosition(0), "attachment position");
    Same(a.GetAttachmentOrientation(0), b.GetAttachmentOrientation(0), "attachment orientation");
    Check(a.GetNumBones() == 2 && b.GetNumBones() == 2 && a.GetRootBoneId() == b.GetRootBoneId(), "bones");
    Check(a.GetBoneNumChildren(0) == b.GetBoneNumChildren(0) && a.GetBoneChildId(0,0) == b.GetBoneChildId(0,0) &&
          a.GetBoneChildId(0,1) == b.GetBoneChildId(0,1), "children");
    Check(a.GetNumFrames() == 2 && b.GetNumFrames() == 2 && a.GetFrameRate() == b.GetFrameRate() &&
          a.IsAnimationBoneScaled() == b.IsAnimationBoneScaled(), "frame metadata");
    for (int i = 0; i < 2; ++i) {
        Check(a.GetBoneName(i) == b.GetBoneName(i) && a.GetParentBoneName(i) == b.GetParentBoneName(i), "names");
        Same(a.GetBonePosition(i), b.GetBonePosition(i), "bone position");
        Same(a.GetBoneOrientation(i), b.GetBoneOrientation(i), "bone orientation");
        if (!valid) continue;
        Same(a.GetBoneInvRefDist(i), b.GetBoneInvRefDist(i), "reference distance");
        Placement pa[2], pb[2];
        a.GetBonePlacements(i,pa); b.GetBonePlacements(i,pb);
        Same(pa,pb,"placements");
        Vector3 sa[2], sb[2];
        a.GetBoneScaling(i,sa); b.GetBoneScaling(i,sb);
        Same(sa,sb,"scales");
    }
    Check(a.GetNumEvents() == 1 && b.GetNumEvents() == 1 && a.GetEventType(0) == b.GetEventType(0) &&
          a.GetEventName(0) == b.GetEventName(0) && a.GetEventFrameNum(0) == b.GetEventFrameNum(0), "event");
    Check(a.GetNumChunks() == 1 && b.GetNumChunks() == 1 && a.GetMaxVertices() == b.GetMaxVertices(), "chunks");
    Check(a.GetNumVertices(0) == 4 && b.GetNumVertices(0) == 4 && a.GetNumIndices(0) == 12 && b.GetNumIndices(0) == 12 &&
          a.GetNumPrimitives(0) == b.GetNumPrimitives(0) && a.GetNumTexCoordSets(0) == b.GetNumTexCoordSets(0), "dedup");
    Check(a.GetMaterialName(0) == b.GetMaterialName(0) && a.GetMaterialTwoSided(0) == b.GetMaterialTwoSided(0) &&
          a.GetMaterialOpacity(0) == b.GetMaterialOpacity(0), "material");
    struct Streams {
        struct Vertex { Vector3 p, normal; Vector2 uv; unsigned long color, secondary; } v[4];
        Vector3 normals[4];
        unsigned short indices[12];
        InfluenceVertex skin[4];
    };
    auto read = [](Geometry& g) {
        Streams s{};
        constexpr unsigned stride = sizeof(Streams::Vertex);
        g.GetPositions(0, {stride, &s.v[0].p});
        g.GetVertexNormals(0, {stride, &s.v[0].normal});
        g.GetTexCoords(0, 0, {stride, &s.v[0].uv});
        g.GetVertexColors(0, {stride, &s.v[0].color}, 0xabcdef, true);
        g.GetVertexColors(0, {stride, &s.v[0].secondary}, 0xabcdef, false);
        g.GetFaceNormals(0, s.normals);
        g.GetIndices(0, s.indices);
        Check(g.GetBoneChunks(0) == 1 && g.GetInfluenceGeomChunk(0,0) == 0 && g.GetNumInfluenceVertices(0,0) == 3, "binding");
        g.GetInfluenceVertices(0,0,s.skin);
        return s;
    };
    Same(read(a), read(b), "interleaved streams, winding and influence remap");
    Check(a.GetMaxInfluencePerVertex() == b.GetMaxInfluencePerVertex() && a.GetMaxInfluencePerChunk() == b.GetMaxInfluencePerChunk() &&
          a.GetMaxInfluence(0) == b.GetMaxInfluence(0), "influence maxima");
}
}

int main(int argc, char** argv)
{
    static_assert(sizeof(void*) == 4);
    const char* path = argc > 1 ? argv[1] : ".";
    Check(SetDllDirectoryA(path) != 0, "fixture");
    std::string dir = std::string(path) + "\\";
    HMODULE original = LoadLibraryA((dir + "Render3DFoundation_7c_orig.dll").c_str());
    HMODULE local = LoadLibraryA((dir + "Render3DFoundation_7c.dll").c_str());
    Check(original && local && original != local, "load DLLs");
    for (int test = 0; test < 4; ++test) {
        ConfigData data;
        BuildScene(data, test == 2, test == 3);
        Object a(original), b(local);
        bool expected = a.Load(data, test == 1);
        Check(expected == (test < 2) && b.Load(data, test == 1) == expected, "load result");
        if (test == 3) {
            Check(!a.config->GetMaxVertices() && !b.config->GetMaxVertices() &&
                  !a.config->GetNumChunks() && !b.config->GetNumChunks(), "invalid face rolls back entire mesh");
            continue;
        }
        Compare(*a.config, *b.config, expected);
    }
    // Retail compares against eight floats, then reads an eight-byte pair at that index.
    for (int index : {4, 7}) {
        ConfigData data;
        BuildScene(data, false, false, index);
        Object b(local);
        Check(!b.Load(data, false) && !b.config->GetMaxVertices() && !b.config->GetNumChunks(),
              "invalid UV pair rolls back entire mesh");
    }
    std::printf("GeometryConfigData: %u checks, 0 mismatches\n", checks);
}
