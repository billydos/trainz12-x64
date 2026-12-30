#define CINTERFACE
#include <d3d9.h>
#include <jet/RenderTypes.h>
#include "rdx9_private.h"

#include <array>
#include <cstdlib>
#include <vector>

namespace {
using namespace Jet;
using Image = std::array<unsigned char, 0x46a0>;
alignas(8) Image image;
void* const* slots;
IDirect3DDevice9Vtbl methods{};
IDirect3DDevice9 direct{&methods}, cached{&methods};
std::vector<unsigned char> trace;

void Require(bool ok, const char* message)
{
    if (!ok) {
        std::fprintf(stderr, "DX9 transforms: %s\n", message);
        std::exit(1);
    }
}

template<class T>
T& Field(unsigned offset) { return *reinterpret_cast<T*>(image.data() + offset); }

template<class T>
void Record(const T& value)
{
    auto* bytes = reinterpret_cast<const unsigned char*>(&value);
    trace.insert(trace.end(), bytes, bytes + sizeof(value));
}

template<class... Args>
void Call(unsigned slot, Args... args)
{
    Record(slot);
    reinterpret_cast<void(__cdecl*)(void*, Args...)>(slots[slot])(image.data(), args...);
}

template<class... Args>
HRESULT Event(IDirect3DDevice9* device, unsigned method, const Args&... args)
{
    Record(device == &cached);
    Record(method);
    (Record(args), ...);
    return D3DERR_INVALIDCALL; // Retail retains the new state even on failure.
}

void InitDevice()
{
    using Device = IDirect3DDevice9*;
    methods.SetTransform = [](Device d, D3DTRANSFORMSTATETYPE state, const D3DMATRIX* m) {
        return Event(d, 44, state, *m);
    };
    methods.SetViewport = [](Device d, const D3DVIEWPORT9* v) { return Event(d, 47, *v); };
    methods.SetMaterial = [](Device d, const D3DMATERIAL9* m) { return Event(d, 49, *m); };
    methods.SetLight = [](Device d, DWORD i, const D3DLIGHT9* l) { return Event(d, 51, i, *l); };
    methods.LightEnable = [](Device d, DWORD i, BOOL on) { return Event(d, 53, i, on); };
    methods.SetClipPlane = [](Device d, DWORD i, const float* p) { return Event(d, 55, i, p[0], p[1], p[2], p[3]); };
    methods.SetRenderState = [](Device d, D3DRENDERSTATETYPE state, DWORD v) { return Event(d, 57, state, v); };
    methods.SetTextureStageState = [](Device d, DWORD i, D3DTEXTURESTAGESTATETYPE s, DWORD v) { return Event(d, 67, i, s, v); };
    methods.SetScissorRect = [](Device d, const RECT* r) { return Event(d, 75, *r); };
}

const Vector3& __cdecl Position(void*)
{
    Record(3u);
    static const Vector3 position(10.23f, -93.5f, 0.374f);
    return position;
}

const Vector3& __cdecl Direction(void*)
{
    Record(5u);
    static const Vector3 direction(0.9f, -0.293f, 0.301f);
    return direction;
}

void Lights(const Matrix4& matrix)
{
    void* table[]{nullptr, nullptr, nullptr, reinterpret_cast<void*>(Position), nullptr, reinterpret_cast<void*>(Direction)};
    struct {
        void** table;
        unsigned type;
        Color ambient, diffuse, specular;
        float attenuation[3], exponent, cutoff, range;
    } light{table, 0, {0.1f, 0.2f, 0.3f, 0.4f}, {0.5f, 0.6f, 0.7f, 0.8f}, {0.3f, 0.4f, 0.5f, 1},
            {1.5f, 0.9f, 0.3f}, 0.275f, 38.2f, 24.9f};
    static_assert(sizeof(light) == sizeof(DisplayLight));
    Call(138, &matrix);
    for (light.type = 0; light.type < 5; ++light.type) {
        Call(137, light.type, true);
        Call(139, light.type, &light);
        Call(139, light.type, &light);
        Call(137, light.type, true);
        Call(137, light.type, false);
    }
    Call(37);
    light.type = 2;
    Call(139, 2, &light);
    Call(140, &light.ambient);
    Call(140, &light.ambient);
    DisplayMaterial material;
    material.ambient = light.ambient;
    material.diffuse = light.diffuse;
    material.emissive = {0, 0, 0, 1};
    material.power = 2.45f;
    for (bool suppress : {false, true}) {
        Field<bool>(0x1c0d) = suppress;
        material.specular = light.specular;
        Call(135, &material);
        Call(135, &material);
        material.specular = {0, 0, 0, 1};
        Call(135, &material);
    }
}

void Projection()
{
    Matrix4 out;
    Field<Rect>(0x1c) = {0, 0, 999, 533};
    for (bool enabled : {false, true}) {
        Field<bool>(0x49) = enabled;
        for (int tile = 0; tile < 5; ++tile) {
            Field<Rect>(0x2c) = {0, 0, 999, 533 - tile};
            Field<Vector4>(0xc) = {1.833f, 2.409f, tile & 1 ? -1.f : 1.f, tile & 2 ? -1.f : 1.f};
            Call(96, -3.538f, 1.275f, -4.25f, 8.759f, 0.091f, 481.3f);
            for (float blend : {0.f, 0.217f, 0.99997f, 1.f})
                Call(97, blend, 0.138f, 934.18f, 41.3f, 43.1f, 0.511f, 0.229f);
            Call(98, 1.267f, 1.618f, 0.023f, 912.35f);
            Call(28, &out);
            Record(out);
        }
    }
}

void Run(void* const* table, unsigned char flags, bool replay)
{
    slots = table;
    image.fill(0);
    trace.clear();
    Field<IDirect3DDevice9*>(0xf08) = &direct;
    Field<IDirect3DDevice9*>(0x468c) = &cached;
    Field<bool>(0x4688) = replay;
    Field<unsigned char>(0x1070) = flags;
    Field<int>(0x290) = 713;
    const Matrix4 a{{1.1f, 0.2f, -0.33f, 0.01f, 0.12f, 2.1f, 0.08f, 0.04f,
                     -0.32f, 0.81f, 1.21f, -0.01f, 12.51f, -0.1f, 7.3f, 1}};
    const Matrix4 b{{0.93f, -0.34f, 0.25f, -0.03f, 0.213f, 0.481f, 0.081f, 0.15f,
                     0.87f, -0.36f, 2.8f, -0.01f, 4.712f, 3.121f, 4.09f, 1}};
    Field<Matrix4>(0x1098) = a;
    Matrix4 out = b;
    Call(20);
    Call(21, &a);
    Call(22, 7);
    Call(23, 7, &b);
    Call(24, &out);
    Record(out);
    Call(25, &out);
    Record(out);
    Call(26, 7, &out);
    Record(out);
    Call(103, &a);
    Call(28, &out);
    Record(out);
    for (int stage : {-1, 0, 5}) {
        Call(29, stage, &b);
        Call(30, stage);
        Call(31, stage, &out);
        Record(out);
    }
    Record(reinterpret_cast<float(__cdecl*)(void*)>(slots[32])(image.data()));
    Vector4 plane{0.246f, 1.167f, -0.97f, 73.11f};
    Call(33, 2, &b, &plane);
    Call(34, 2, true);
    Call(34, 1, true);
    Call(34, 2, false);
    Call(34, 2, false);
    Call(50, &out, &a, &b, &a, &b);
    Record(out);
    Projection();
    Rect rect{23, 42, 814, 501};
    for (int i = 0; i < 2; ++i) {
        Call(100, &rect);
        Call(101, &rect);
        Call(102, true);
    }
    Call(102, false);
    Lights(a);
    for (int mode = 5; mode >= 0; --mode) {
        for (unsigned count = 0; count <= 5; ++count) {
            Call(144, 3, mode, count);
            Call(144, 3, mode, count);
        }
    }
}
} // namespace

int main(int argc, char** argv)
{
    if (argc != 2) return 2;
    SetDllDirectoryA(argv[1]);
    std::string path = std::string(argv[1]) + "\\RenderDirectX9_7c";
    Require(LoadLibraryA((path + ".dll").c_str()) != nullptr, "local DLL");
    auto* retail = reinterpret_cast<unsigned char*>(LoadLibraryA((path + "_orig.dll").c_str()));
    Require(retail != nullptr, "retail DLL");
    auto** table = reinterpret_cast<void**>(retail + 0x14dfc);
    Require(table[20] == retail + 0x8a40 && table[144] == retail + 0x91e0, "61388 display table");
    auto install = reinterpret_cast<void(__cdecl*)(void**)>(DX9Private(argv[1], "?DX9InstallDisplaySlots@Jet@@"));
    Require(install != nullptr, "display installer");
    void* local[155]{};
    install(local);
    InitDevice();
    for (unsigned char flags : {0, 8, 0x20, 0x78}) {
        for (bool replay : {false, true}) {
            Run(table, flags, replay);
            const Image expected = image;
            const auto events = trace;
            Run(local, flags, replay);
            if (events != trace || image != expected) {
                size_t i = 0, j = 0;
                while (i < events.size() && i < trace.size() && events[i] == trace[i]) ++i;
                while (j < image.size() && expected[j] == image[j]) ++j;
                std::fprintf(stderr, "flags %02x replay %d: trace %zu/%zu/%zu image %zx\n",
                             flags, replay, i, events.size(), trace.size(), j);
                return 1;
            }
        }
    }
    std::puts("DX9 transforms: 8 display and device traces matched");
}
