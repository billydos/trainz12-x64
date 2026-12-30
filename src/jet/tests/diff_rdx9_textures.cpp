#define CINTERFACE
#include <d3d9.h>
#include <jet/GfxLanguage.h>
#include <jet/RenderSystem.h>
#include "rdx9_private.h"

#include <array>
#include <bit>
#include <cstdlib>
#include <vector>

namespace {
using namespace Jet;
static_assert(sizeof(void*) == 4);

using Image = std::array<unsigned char, 0x46a0>;
alignas(8) Image image;
alignas(8) unsigned char state[0x118];
alignas(8) unsigned char target[0x6c];
auto* display = reinterpret_cast<Display*>(image.data());
void* slots[155];
void* textureSlots[21];
IDirect3DDevice9Vtbl deviceTable{};
IDirect3DDevice9 device{&deviceTable}, cache{&deviceTable};
IDirect3DSurface9Vtbl surfaceTable{};
IDirect3DSurface9 surfaces[]{{&surfaceTable}, {&surfaceTable}, {&surfaceTable}, {&surfaceTable}};
IDirect3DPixelShader9Vtbl shaderTable{};
IDirect3DPixelShader9 shader{&shaderTable};
bool rejectShader;
std::vector<DWORD> trace;

template<class T>
T& Field(unsigned offset) { return *reinterpret_cast<T*>(image.data() + offset); }

void Require(bool condition, const char* what)
{
    if (!condition) {
        std::printf("DX9 textures: %s at trace word %zu\n", what, trace.size());
        std::exit(1);
    }
}

void Record(std::initializer_list<DWORD> words) { trace.insert(trace.end(), words); }

void Callbacks()
{
    deviceTable.SetTexture = [](IDirect3DDevice9* d, DWORD unit, IDirect3DBaseTexture9* texture) {
        Record({65, d == &cache, unit, reinterpret_cast<DWORD>(texture)});
        return S_OK;
    };
    deviceTable.SetSamplerState = [](IDirect3DDevice9* d, DWORD unit, D3DSAMPLERSTATETYPE key, DWORD value) {
        Record({69, d == &cache, unit, static_cast<DWORD>(key), value});
        return S_OK;
    };
    deviceTable.SetTextureStageState = [](IDirect3DDevice9* d, DWORD unit, D3DTEXTURESTAGESTATETYPE key, DWORD value) {
        Record({67, d == &cache, unit, static_cast<DWORD>(key), value});
        return S_OK;
    };
    deviceTable.SetRenderState = [](IDirect3DDevice9* d, D3DRENDERSTATETYPE key, DWORD value) {
        Record({57, d == &cache, static_cast<DWORD>(key), value});
        return S_OK;
    };
    deviceTable.GetBackBuffer = [](IDirect3DDevice9* d, UINT chain, UINT index, D3DBACKBUFFER_TYPE type,
                                   IDirect3DSurface9** out) {
        Record({18, d == &device, chain, index, static_cast<DWORD>(type)});
        *out = surfaces;
        return S_OK;
    };
    deviceTable.GetDepthStencilSurface = [](IDirect3DDevice9* d, IDirect3DSurface9** out) {
        Record({40, d == &device});
        *out = surfaces + 1;
        return S_OK;
    };
    deviceTable.SetRenderTarget = [](IDirect3DDevice9* d, DWORD index, IDirect3DSurface9* surface) {
        Record({37, d == &device, index, static_cast<DWORD>(surface - surfaces)});
        return S_OK;
    };
    deviceTable.SetDepthStencilSurface = [](IDirect3DDevice9* d, IDirect3DSurface9* surface) {
        Record({39, d == &device, static_cast<DWORD>(surface - surfaces)});
        return S_OK;
    };
    surfaceTable.Release = [](IDirect3DSurface9* surface) -> ULONG {
        Record({2, static_cast<DWORD>(surface - surfaces)});
        return 1;
    };
    textureSlots[19] = reinterpret_cast<void*>(+[](void* self, unsigned level, unsigned face) {
        Record({19, self == target, level, face});
        return surfaces + 2;
    });
    textureSlots[20] = reinterpret_cast<void*>(+[](void* self, unsigned level, unsigned face) {
        Record({20, self == target, level, face});
        return face ? surfaces + 3 : nullptr;
    });
    deviceTable.SetTransform = [](IDirect3DDevice9* d, D3DTRANSFORMSTATETYPE type, const D3DMATRIX* matrix) {
        Record({44, d == &cache, static_cast<DWORD>(type), matrix == &Field<D3DMATRIX>(0x1098), std::bit_cast<DWORD>(matrix->_22)});
        return S_OK;
    };
    slots[118] = reinterpret_cast<void*>(+[](Display* self, unsigned mode) {
        Record({118, self == display, mode, Field<unsigned char>(0x1070), target[0x2c]});
    });
    deviceTable.CreatePixelShader = [](IDirect3DDevice9* d, const DWORD* code, IDirect3DPixelShader9** out) {
        Record({106, d == &device, *code, rejectShader});
        *out = rejectShader ? nullptr : &shader;
        return rejectShader ? E_FAIL : S_OK;
    };
    deviceTable.SetPixelShaderConstantF = [](IDirect3DDevice9* d, UINT reg, const float* values, UINT count) {
        Record({109, d == &cache, reg, count});
        for (unsigned i = 0; i < count * 4; ++i) trace.push_back(std::bit_cast<DWORD>(values[i]));
        return S_OK;
    };
    deviceTable.SetPixelShader = [](IDirect3DDevice9* d, IDirect3DPixelShader9* value) {
        Record({107, d == &cache, value == &shader});
        return S_OK;
    };
    shaderTable.Release = [](IDirect3DPixelShader9* value) -> ULONG {
        Record({2, value == &shader});
        return 0;
    };
}

void Stages()
{
    TextureArgs none;
    Require(!VCall<void*>(display, 0x11c, 1, &none, &none) && !VCall<void*>(display, 0x120, nullptr),
            "disabled stage support");
    Field<bool>(0x1079) = true;
    void* empty = VCall<void*>(display, 0x11c, 0, &none, &none);
    Require(empty != nullptr, "empty stage");
    VCall<void>(display, 0x128, empty);
    VCall<void>(display, 0x124, empty);
    VCall<void>(display, 0x124, nullptr);
    for (unsigned fn = 0; fn < 10; ++fn) {
        for (unsigned scale : {1u, 2u, 4u}) {
            for (unsigned source = 0; source < 4; ++source) {
                TexArg a{true, {}, MODE_COLOR, static_cast<Source>((source + 1) % 4)};
                TexArg b{false, {}, MODE_ALPHA, static_cast<Source>((source + 2) % 4)};
                TexArg c{true, {}, MODE_ALPHA, static_cast<Source>(source)};
                TextureArgs color(2, scale, MODE_COLOR, static_cast<DTexFuncType>(fn), a, b, c, a);
                TextureArgs alpha(3, scale, MODE_ALPHA, static_cast<DTexFuncType>(fn), b, a, c, b);
                auto* stage = VCall<void*>(display, 0x11c, 6, &color, &alpha);
                for (bool enabled : {false, true}) {
                    Field<bool>(0x4a) = enabled;
                    VCall<void>(display, 0x128, stage);
                    VCall<void>(display, 0x128, stage);
                }
                VCall<void>(display, 0x124, stage);
            }
        }
    }
    // Feed the file path through its parser hook, including a rejected line and EOF.
    struct Input {
        char lines[3][64]{"COLOR MODULATE TEX COLOR PREV COLOR #", "unused", "ALPHA REPLACE TEX ALPHA #"};
        unsigned index = 0;
    } input;
    slots[94] = reinterpret_cast<void*>(+[](Display* self, void* stage, Input* file) {
        if (file->index == 3) return false;
        TextureArgs args;
        if (args.Decode(file->lines[file->index++])) VCall<void>(self, 0x17c, stage, &args);
        return true;
    });
    auto* stage = VCall<void*>(display, 0x120, &input);
    Require(input.index == 3, "stage parser loop");
    VCall<void>(display, 0x128, stage);
    VCall<void>(display, 0x124, stage);
    for (bool enabled : {false, true}) {
        Field<bool>(0x4a) = enabled;
        VCall<void>(display, 0x128, nullptr);
        VCall<void>(display, 0x12c, 0);
        VCall<void>(display, 0x12c, 1);
        VCall<void>(display, 0x12c, 5);
    }
}

void Targets()
{
    *reinterpret_cast<void***>(target) = textureSlots;
    *reinterpret_cast<DWORD*>(state + 0x28) = 2;
    Field<unsigned char>(0x1070) = 0x31;
    for (bool allow : {false, true}) {
        Field<bool>(0x49) = allow;
        for (bool antialias : {false, true}) {
            state[0xa1] = antialias ? 8 : 0;
            target[0x2c] = 0x75;
            for (unsigned face : {0u, 4u, 2u}) {
                VCall<void>(display, 0x1d0, target, face);
                Record({target[0x2c], Field<IDirect3DSurface9*>(0x19d0) == surfaces + 1});
            }
            VCall<void>(display, 0x1d0, nullptr, 0);
            VCall<void>(display, 0x1d0, nullptr, 0);
        }
    }
}

std::string Instructions(TextureCombiner* combiner)
{
    using T = TextureCombiner;
    auto modifier = [](int type) {
        auto* m = new T::ModifierItem(static_cast<T::ModifierType>(type));
        return new ParseList<T::ModifierItem>{m, m, 1};
    };
    for (int op = 0; op < 35; ++op) {
        auto* first = new T::RegisterItem(static_cast<T::RegType>(op % 4), op);
        auto* last = first->next = new T::RegisterItem(static_cast<T::RegType>(1), 2);
        last->mods1 = modifier(11);
        last->mods2 = modifier(15);
        auto* operands = new ParseList<T::RegisterItem>{first, last, 2};
        T::Instruction ins(static_cast<T::TextureOpcode>(op), operands, modifier(op % 29),
                           static_cast<T::TextureAddressType>(0), 1.4f, op % 2 == 0);
        ins.field18 = std::bit_cast<int>(1.5f);
        ins.field1c = std::bit_cast<int>(-2.125f);
        ins.field20 = 0;
        ins.field24 = std::bit_cast<int>(3.0f);
        Require(combiner->AddInstruction(&ins), "instruction");
    }
    return static_cast<const char*>(combiner->GetProgramString());
}

std::string Programs()
{
    auto* c = VCall<TextureCombiner*>(display, 0x13c);
    Require(c && c->GetDisplay() == display && c->GetReferenceCount() == 1 && c->GetApi() == 2, "combiner factory");
    Require(reinterpret_cast<unsigned char*>(static_cast<ReferenceCount*>(c)) == reinterpret_cast<unsigned char*>(c) + 0x6c,
            "combiner virtual base");
    Require(c->Defines(PString("DirectX9")) && !c->Defines(PString("DirectX")) && !c->Bind(), "combiner API");
    const auto text = Instructions(c);
    const PString name("DX9TextureTest");
    Require(!c->LoadNativeFormat(name, "invalid") && c->GetProgramName() == name, "invalid assembly");
    const char* valid = "ps_2_0\ndcl v0\nmov oC0, v0\n";
    rejectShader = true;
    Require(c->LoadNativeFormat(name, valid) && !c->Bind(), "device rejected assembled shader");
    rejectShader = false;
    Require(c->CompileProgram(), "assemble pixel shader");
    Vector4 matrix{0.25f, -0.5f, 0.75f, -0.0f};
    Require(c->TrackConstant(5, AnsiString(), matrix) && c->TrackConstant(1, AnsiString(), matrix), "track constants");
    c->SetBumpEnvScale(1, 0.5f, true);
    c->SetBumpEnvBias(2, -3.0f, true);
    c->SetBumpEnvMatrix(4, matrix, true);
    matrix.x = 2.0f;
    c->SetBumpEnvScale(1, 1.0f, false);
    c->SetBumpEnvBias(2, 0.0f, false);
    c->SetBumpEnvMatrix(4, matrix, false);
    Require(c->Bind() && c->SetConstantRegister(1, matrix) && c->Bind() && c->End() && c->End(), "bind and end");
    c->ReleaseReference();
    return text;
}

std::string Run(bool replay)
{
    trace.clear();
    image.fill(0);
    Field<void**>(0) = slots;
    Field<void*>(0x54) = state;
    Field<IDirect3DDevice9*>(0xf08) = &device;
    Field<IDirect3DDevice9*>(0x468c) = &cache;
    Field<bool>(0x4688) = replay;
    Field<DWORD>(0xf0c) = 0x11220000;
    Field<DWORD>(0xf10) = 0x33440000;
    Field<DWORD>(0x2834) = 2;
    Callbacks();
    VCall<void>(display, 0xb8);
    for (unsigned unit : {0u, 2u, 7u}) {
        VCall<void>(display, 0xa0, unit);
        VCall<void>(display, 0xa0, unit);
        VCall<void>(display, 0xa4, unit);
        VCall<void>(display, 0xa4, unit);
    }
    for (Color color : {Color{1, 0, 0.25f, 0.5f}, Color{-1, 0, 1, -0.75f}, Color{1.25f, -3.5f, 0.002f, 2}}) {
        VCall<void>(display, 0x130, 0, &color);
        VCall<void>(display, 0x134, 1, &color);
        VCall<void>(display, 0x134, 3, &color);
    }
    Stages();
    Targets();
    return Programs();
}
}  // namespace

int main(int argc, char** argv)
{
    if (argc != 2) return 2;
    SetDllDirectoryA(argv[1]);
    auto local = LoadLibraryA((std::string(argv[1]) + "\\RenderDirectX9_7c.dll").c_str());
    auto retail = LoadLibraryA((std::string(argv[1]) + "\\RenderDirectX9_7c_orig.dll").c_str());
    auto* base = reinterpret_cast<unsigned char*>(retail);
    Require(local && retail && GetProcAddress(retail, "??_7DisplayTextureDirectX9@Jet@@6B@") ==
            reinterpret_cast<FARPROC>(base + 0x1448c), "61388 modules");
    const auto install = reinterpret_cast<void(__cdecl*)(void**)>(DX9Private(argv[1], "?DX9InstallDisplaySlots@Jet@@"));
    Require(install != nullptr, "local display map");
    size_t words = 0;
    for (bool replay : {false, true}) {
        std::memcpy(slots, base + 0x14dfc, sizeof slots);
        const auto text = Run(replay);
        const auto expected = trace;
        const auto memory = image;
        std::memset(slots, 0, sizeof slots);
        install(slots);
        Require(Run(replay) == text, "instruction text");
        Require(trace == expected, "device calls");
        Require(image == memory, "display state");
        words += trace.size();
    }
    FreeLibrary(retail);
    FreeLibrary(local);
    std::printf("DX9 textures: %zu trace words, stage cache, targets and pixel programs matched\n", words);
    return 0;
}
