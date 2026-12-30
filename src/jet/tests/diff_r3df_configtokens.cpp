#include "../graphics/Render3DFoundation_7c/MaterialConfigData.h"

#include <jet/Config.h>
#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace {
using namespace Jet;
using Tex = TextureConfigData;
using Mat = MaterialConfigData;
using UVs = Array<Vector2, 128>;
unsigned checks;

void Check(bool ok, const char* label)
{
    ++checks;
    if (!ok) {
        std::fprintf(stderr, "FAILED: %s (%u)\n", label, checks);
        std::exit(1);
    }
}

template<class T>
T Proc(HMODULE module, const char* name)
{
    auto address = GetProcAddress(module, name);
    Check(address != nullptr, name);
    return reinterpret_cast<T>(address);
}

template<class T>
struct Life {
    T* (__thiscall* make)(T*);
    T* (__thiscall* copy)(T*, const T&);
    T& (__thiscall* assign)(T*, const T&);
    void (__thiscall* destroy)(T*);

    Life(HMODULE m, const char* type)
    {
        std::string name = std::string(type) + "@Jet@@";
        make = Proc<decltype(make)>(m, ("??0" + name + "QAE@XZ").c_str());
        copy = Proc<decltype(copy)>(m, ("??0" + name + "QAE@ABV01@@Z").c_str());
        assign = Proc<decltype(assign)>(m, ("??4" + name + "QAEAAV01@ABV01@@Z").c_str());
        destroy = Proc<decltype(destroy)>(m, ("??1" + name + "QAE@XZ").c_str());
    }
};

struct Api {
    HMODULE dll;
    Life<Tex> tex{dll, "TextureConfigData"};
    Life<Mat> mat{dll, "MaterialConfigData"};
    bool (__cdecl* initTex)(Tex*, const ConfigData&) = Proc<decltype(initTex)>(dll, "?Init@TextureConfigData@Jet@@QAA_NABVConfigData@2@@Z");
    bool (__cdecl* initMat)(Mat*, const ConfigData&, const Tex*, int, bool, bool, const char*) =
        Proc<decltype(initMat)>(dll, "?Init@MaterialConfigData@Jet@@QAA_NABVConfigData@2@PBVTextureConfigData@2@H_N2PBD@Z");
    void (__cdecl* tile)(const Tex*, bool&, bool&) = Proc<decltype(tile)>(dll, "?GetTileOptions@TextureConfigData@Jet@@QBAXAA_N0@Z");
    void (__thiscall* tileMat)(Mat*, unsigned, bool&, bool&) = Proc<decltype(tileMat)>(dll, "?GetTileOptions@MaterialConfigData@Jet@@QAEXIAA_N0@Z");
    bool (__cdecl* equal)(const Mat*, const Mat&) = Proc<decltype(equal)>(dll, "?IsEqual@MaterialConfigData@Jet@@QBA_NABV12@@Z");
    const Tex* (__cdecl* find)(Mat*, const Tex*, int, int) = Proc<decltype(find)>(dll, "?FindTex@MaterialConfigData@Jet@@IAAPBVTextureConfigData@2@PBV32@HH@Z");
    void (__cdecl* properties)(Mat*, DisplayMaterial&) = Proc<decltype(properties)>(dll, "?GetDisplayMaterialProperties@MaterialConfigData@Jet@@QAAXAAUDisplayMaterial@2@@Z");
    using Crop = void (__cdecl*)(const void*, const UVs&, unsigned, const unsigned*, const Tex::UVOutput&);
#define UV_ARGS "XABV?$Array@VVector2@Jet@@$0IA@@2@IPBIABV?$VertexItemPtr@VVector2@Jet@@V?$VertexItemPtr@$$CBVVector2@Jet@@VVIPConstHelper@2@@2@@2@@Z"
    Crop cropTex = Proc<Crop>(dll, "?CropUV@TextureConfigData@Jet@@QBA" UV_ARGS);
    Crop cropMat = Proc<Crop>(dll, "?CropUV@MaterialConfigData@Jet@@QAA" UV_ARGS);
#undef UV_ARGS
};

template<class T>
struct Storage {
    alignas(T) unsigned char data[sizeof(T)];
    Storage() { std::memset(data, 0x55, sizeof(data)); }
    T* ptr() { return reinterpret_cast<T*>(data); }
};

void CompareUV(Api::Crop a, Api::Crop b, const void* first, const void* second)
{
    UVs source;
    source.Add({0.123456f, -8.7f});
    source.Add({13.49f, 0.5f});
    source.Add({-0.8f, 1.21f});
    unsigned order[] = {2, 0, 1, 0, 2};
    struct Vertex { Vector2 uv; unsigned guard; } x[5]{}, y[5]{};
    for (unsigned n : {0u, 3u, 5u}) {
        a(first, source, n, order, {sizeof(Vertex), &x[0].uv});
        b(second, source, n, order, {sizeof(Vertex), &y[0].uv});
        Check(!std::memcmp(x, y, sizeof(x)), "indexed UVs with stride");
    }
}

void TestMaterial(Api& a, Api& b, Tex* tex, const ConfigData& data, bool useText, bool defaults, bool valid)
{
    Storage<Mat> left, right, ca, cb;
    auto* x = a.mat.make(left.ptr());
    auto* y = b.mat.make(right.ptr());
    Check(!std::memcmp(x, y, sizeof(Mat)), "material construction");
    const char* root = defaults ? nullptr : "base/";
    Check(a.initMat(x, data, tex, 1, useText, defaults, root) == valid &&
          b.initMat(y, data, tex, 1, useText, defaults, root) == valid, "init material");
    Check(!std::strcmp(x->root, y->root) && x->name == y->name && x->id == y->id && x->config == y->config &&
          x->numTextures == y->numTextures && x->diffuse == y->diffuse && !!x->textures == !!y->textures &&
          !std::memcmp(&x->properties, &y->properties, 0x49), "material state");
    Check(a.find(x, tex, 1, 73) == b.find(y, tex, 1, 73) && !b.find(y, tex, 1, -1), "find texture");
    DisplayMaterial expected, actual;
    a.properties(x, expected);
    b.properties(y, actual);
    Check(!std::memcmp(&expected, &actual, sizeof(actual)), "display properties");
    Check(x->textureList.Count() == y->textureList.Count(), "filtered texture count");
    auto j = y->textureList.First();
    for (auto i = x->textureList.First(); i != x->textureList.End(); ++i, ++j)
        Check(i->type == j->type && i->name == j->name && i->weight == j->weight, "map type, name, amount");
    if (valid && x->numTextures) {
        Check(!std::memcmp(x->textures, y->textures, sizeof(Tex*) * x->numTextures), "texture references");
        bool s, t, u, v;
        a.tileMat(x, 0, s, t);
        b.tileMat(y, 0, u, v);
        Check(s == u && t == v, "material tile flags");
    }
    CompareUV(a.cropMat, b.cropMat, x, y);
    auto* px = a.mat.copy(ca.ptr(), *x);
    auto* py = b.mat.copy(cb.ptr(), *y);
    Check(px->textures == x->textures && py->textures == y->textures &&
          px->textureList.Count() == py->textureList.Count(), "material copy");
    auto compare = [&] { Check(a.equal(x, *px) == b.equal(y, *py), "material equality"); };
    compare();
    px->name = py->name = PString("different");
    compare();
    px->name = py->name = PString("m.decorated");
    compare();
    a.mat.assign(px, *x);
    b.mat.assign(py, *y);
    if (px->textureList.head) {
        Check(px->textureList.head != x->textureList.head && py->textureList.head != y->textureList.head, "list copy");
        px->textureList.head->data[0].weight = py->textureList.head->data[0].weight = -42;
        compare();
    }
    px->opacity = py->opacity = 0.125f;
    compare();
    // Retail copies the owning pointer verbatim. Release it once, via the source.
    px->textures = py->textures = nullptr;
    a.mat.destroy(px);
    b.mat.destroy(py);
    a.mat.destroy(x);
    b.mat.destroy(y);
}

void Run(Api a, Api b)
{
    Storage<Tex> left, right, ca, cb;
    Tex* x = a.tex.make(left.ptr());
    Tex* y = b.tex.make(right.ptr());
    Check(!std::memcmp(x, y, sizeof(Tex)), "texture construction");
    ConfigData tex;
    tex(PString("Name")) << PString("tex");
    tex(PString("Bitmap")) << PString("paint.tga");
    tex(PString("Id")) << 73;
    tex(PString("UVW_U_Offset")) << 0.23f;
    tex(PString("UVW_V_Offset")) << -0.71f;
    tex(PString("UVW_U_Tiling")) << -1.27f;
    tex(PString("UVW_V_Tiling")) << 2.4f;
    tex(PString("CROP_U_Offset")) << -0.32f;
    tex(PString("CROP_V_Offset")) << 0.57f;
    tex(PString("CROP_U_Width")) << 0.66f;
    tex(PString("CROP_V_Height")) << 0.27f;
    auto& angle = tex(PString("UVW_Angle"));
    auto& crop = tex(PString("CROP_Apply"));
    auto& mode = tex(PString("CROP_Crop_Place_Mode"));
    auto& tile = tex(PString("Tile"));
    for (float radians : {0.0f, 0.0000001f, 1.75f, -0.423f, 0.0f}) {
        angle << radians;
        for (auto value : {"s", "T", "none", "sT"}) {
            tile << PString(value);
            crop << (value[0] != 'T');
            mode << PString(value[0] == 'n' ? "Place" : "cRoP");
            Check(a.initTex(x, tex) && b.initTex(y, tex), "init texture");
            Check(!std::memcmp(x, y, sizeof(Tex)), "texture transform and flags");
            bool s, t, u, v;
            a.tile(x, s, t);
            b.tile(y, u, v);
            Check(s == u && t == v, "tile options");
            CompareUV(a.cropTex, b.cropTex, x, y);
        }
    }
    auto* px = a.tex.copy(ca.ptr(), *x);
    auto* py = b.tex.copy(cb.ptr(), *y);
    Check(!std::memcmp(px, py, sizeof(Tex)), "texture copy");
    px->name = py->name = PString("old");
    a.tex.assign(px, *x);
    b.tex.assign(py, *y);
    Check(!std::memcmp(px, py, sizeof(Tex)), "texture assignment");
    a.tex.destroy(px);
    b.tex.destroy(py);

    ConfigData mat;
    mat(PString("Name")) << PString("panel");
    mat(PString("Id")) << 9;
    mat(PString("TwoSided")) << true;
    mat(PString("Opacity")) << 0.8f;
    mat(PString("Shininess")) << 3.25f;
    mat(PString("Diffuse")) << Color{0.1f, 0.3f, 0.5f, 0.7f};
    TestMaterial(a, b, x, ConfigData::unknownItem, false, false, true);
    TestMaterial(a, b, x, mat, false, false, true);
    for (auto type : {"AmbientMap", "dIFFuseMap", "SpecularMap", "ShininessMap", "ShineStrengthMap", "SelfIllumMap",
                      "OpacityMap", "FilterColorMap", "BumpMap", "ReflectMap", "RefractMap", "other"}) {
        auto& entry = mat.New(PString("Texture"));
        entry(PString("Id")) << 73;
        entry(PString("Type")) << PString(type);
        entry(PString("TextureTxt")) << PString("paint.texture.txt");
        entry(PString("Amount")) << 0.5f;
    }
    TestMaterial(a, b, x, mat, false, false, true);
    TestMaterial(a, b, x, mat, true, true, true);
    mat.New(PString("Texture"))(PString("Id")) << 74;
    TestMaterial(a, b, x, mat, false, true, false);
    a.tex.destroy(x);
    b.tex.destroy(y);
}
}

int main(int argc, char** argv)
{
    Check(argc > 1 && SetDllDirectoryA(argv[1]), "fixture directory");
    const std::string path = std::string(argv[1]) + "\\Render3DFoundation_7c";
    HMODULE a = LoadLibraryA((path + "_orig.dll").c_str());
    HMODULE b = LoadLibraryA((path + ".dll").c_str());
    Check(a && b && a != b, "load modules");
#define CONFIG_TOKEN(name, text) { \
    const char* symbol = "?" #name "@GeometryConfigDataTokens@Jet@@3VPString@2@B"; \
    auto* x = Proc<const PString*>(a, symbol); \
    auto* y = Proc<const PString*>(b, symbol); \
    Check(x != y && x->node && *x == *y && !std::strcmp(x->Text(), text), symbol); \
}
#define INTERNAL_TOKEN(name, text)
#include "../graphics/Render3DFoundation_7c/GeometryConfigDataTokens.inc"
#undef INTERNAL_TOKEN
#undef CONFIG_TOKEN
    const int refs = PString::Cache()->liveRefs;
    Run(Api{a}, Api{b});
    Check(PString::Cache()->liveRefs == refs, "config string lifetimes");
    std::printf("Geometry config tokens, textures, materials: %u checks, 0 mismatches\n", checks);
}
