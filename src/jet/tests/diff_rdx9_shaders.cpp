#include "../graphics/RenderDirectX9_7c/DisplayDX9.h"
#include "rdx9_private.h"

#include <jet/Geometry.h>
#include <jet/GfxLanguage.h>
#include <jet/VCall.h>

#include <array>
#include <bit>
#include <cstdlib>
#include <new>
#include <vector>

namespace {
using namespace Jet;
using DX9::Field;
static_assert(sizeof(void*) == 4);

void Require(bool ok, const char* message)
{
    if (!ok) {
        std::printf("FAIL: %s\n", message);
        std::exit(1);
    }
}

struct Trace {
    std::vector<unsigned> calls;
    std::vector<std::string> strings;
    bool operator==(const Trace&) const = default;
} trace;

void Record(unsigned id, unsigned a = 0, unsigned b = 0)
{
    trace.calls.insert(trace.calls.end(), {id, a, b});
}
void Floats(const float* v, unsigned n)
{
    for (unsigned i = 0; i < n; ++i) trace.calls.push_back(std::bit_cast<unsigned>(v[i]));
}

alignas(8) unsigned char image[0x46a0], context[0x118];
auto* display = reinterpret_cast<Display*>(image);
void* deviceSlots[119], *shaderSlots[5], *effectSlots[71], *textureSlots[17];
void** device = deviceSlots, **shader = shaderSlots, **effect = effectSlots, **texture = textureSlots;
unsigned caps, shaderRefs;

bool __cdecl Extension(Display*, int id)
{
    Record(1, id);
    return (caps & (1u << (id - 6))) != 0;
}
HRESULT WINAPI State(void*, DWORD state, DWORD value)
{
    Record(2, state, value);
    return S_OK;
}
HRESULT WINAPI DeviceCaps(void*, D3DCAPS9* info)
{
    Record(3);
    info->MaxVertexShaderConst = 96;
    return S_OK;
}
HRESULT WINAPI CreateShader(void*, const DWORD* words, void** out)
{
    Record(4, *words);
    *out = &shader;
    ++shaderRefs;
    return S_OK;
}
ULONG WINAPI AddShaderRef(void*) { Record(5, ++shaderRefs); return shaderRefs; }
ULONG WINAPI ReleaseShader(void*) { Record(6, --shaderRefs); return shaderRefs; }
HRESULT WINAPI BindShader(void*, void* ptr)
{
    Require(!ptr || ptr == &shader, "shader object");
    Record(7, ptr != nullptr);
    return E_FAIL;
}
HRESULT WINAPI Constants(void*, unsigned reg, const float* values, unsigned count)
{
    Record(8, reg, count);
    Floats(values, count * 4);
    return S_OK;
}
void __cdecl Declaration(Display*, VertexType* type, const DWORD* words, const char* name)
{
    Record(9, *words, type->GetReferenceCount());
    trace.strings.emplace_back(name ? name : "");
    type->SetApiFlags(0x80000000u);
}

void Coverage()
{
    for (caps = 0; caps < 4; ++caps) {
        for (bool replay : {false, true}) {
            Field<bool>(image, 0x4688) = replay;
            for (bool enabled : {true, true, false, false}) {
                context[0xa0] = 0x5b;
                VCall<void>(display, 86 * 4, enabled);
                Record(10, context[0xa0]);
            }
        }
    }
    Field<bool>(image, 0x4688) = false;
}

VertexSymbolEntry* Symbol(VertexSymbolTable& table, int cls, int type)
{
    auto* entry = new VertexSymbolEntry(static_cast<VertexSymbolClass>(cls), static_cast<SymbolType>(type), true);
    entry->field0c = 2;
    table.AddSymbol(entry);
    return entry;
}

void Programs()
{
    auto create = [] { return VCall<VertexProgram*>(display, 81 * 4, nullptr); };
    Require(!create(), "vertex program capability gate");
    Field<bool>(image, 0x211) = true;
    auto* p = create();
    Require(p && p->GetApi() == 2 && p->GetMaxTotalRegisters() == 96, "program construction");
    Record(11, p->GetMaxEnvRegisters(), p->GetMaxLocalRegisters());
    for (const char* define : {"DirectX", "DirectX9", "DirectX8", "DIRECTX"}) Record(12, p->Defines(PString(define)));
    DisplayLightList lights;
    Record(13, VCall<bool>(p, 12 * 4, &lights));
    lights.Add(nullptr);
    Record(13, VCall<bool>(p, 12 * 4, &lights));

    VertexSymbolTable table;
    auto* pos = Symbol(table, 6, 3);
    auto* out = Symbol(table, 7, 0x2c);
    Symbol(table, 7, 0x2e);
    auto* local = Symbol(table, 1, 0);
    local->field10 = 2;
    local->field14 = 5;
    auto* env = Symbol(table, 2, 0);
    env->field10 = 8;
    env->field14 = 9;
    Require(p->LoadSymbolTable(table, false), "program symbols");
    auto* args = ::new (Alloc::New(sizeof(RegisterList))) RegisterList;
    for (auto* operand : {out, pos}) args->Add(new RegisterItem(operand, nullptr, false, nullptr, nullptr));
    VertexInstruction move(static_cast<VertexOpcode>(19), args);
    Array<VertexInstruction*, 128> instructions;
    instructions.Add(&move);
    Require(p->LoadInstructions(instructions), "generate instructions");
    trace.strings.emplace_back(p->GetProgramString());
    p->SetProgramName(PString("dx9_position"));
    Require(p->CompileProgram() && shaderRefs == 1, "D3DX assemble and create");
    Require(p->RestoreProgram() && shaderRefs == 1, "deferred declaration");
    auto* copy = p->CreateShared();
    Require(copy && shaderRefs == 2, "shared shader lifetime");
    auto* type = new VertexType(static_cast<VertexTypeID>(1));
    Require(p->SetVertexType(type) && !p->SetVertexType(type) && copy->SetVertexType(type), "attach vertex type");
    copy->ReleaseReference();
    type->ReleaseReference();

    const Vector4 v[] = {{1, 2, 3, std::bit_cast<float>(0x7f800123u)}, {5, 6, 7, 8}, {-1, -2, -3, -4}, {0, 3, 9, 15}};
    GfxSymbolId symbol{true, 8, 2};
    Record(14, VCall<bool>(p, 25 * 4, 2, v, 4));
    Record(15, VCall<bool>(p, 22 * 4, &symbol, v));
    Record(16, VCall<bool>(p, 15 * 4, true));
    Record(17, VCall<bool>(p, 20 * 4, &symbol, v));
    symbol.extra = 1;
    Record(18, VCall<bool>(p, 21 * 4, &symbol, v + 1));
    symbol = {false, 3, 1};
    Record(19, VCall<bool>(p, 20 * 4, &symbol, v + 2));
    Record(20, p->SetLocalConstant(2, v[3]));
    Record(21, p->SetEnvConstant(9, v[2]));
    Record(22, p->SetLocalConstantDirect(11, v[1]));
    Record(23, p->SetLocalConstants(12, v, 3));
    p->LoadConstantRegisters();
    const bool ended = p->End();
    Record(24, ended, Field<bool>(image, 0x1c0d));
    Record(25, VCall<bool>(p, 15 * 4, false));
    p->ReleaseReference(); // bound destruction unsets the shader and restores specular
    Require(!shaderRefs && !Field<void*>(image, 0x383c), "shader release and unbind");

    p = create();
    VertexSymbolTable symbols;
    for (int typeId = 3; typeId <= 11; ++typeId) Symbol(symbols, 6, typeId);
    Require(p->LoadSymbolTable(symbols, false), "input declarations");
    auto* basic = reinterpret_cast<unsigned char*>(p) - 0x7c;
    for (float version : {1.0f, 1.1f, 2.0f}) {
        p->SetGeneration(version);
        AnsiString header;
        VCall<void>(basic, 0, &header);
        trace.strings.emplace_back(header);
    }
    Record(26, VCall<int>(basic, 5 * 4));
    Record(26, VCall<int>(basic, 5 * 4));
    trace.strings.emplace_back(Field<AnsiString>(basic, 8));
    AnsiString lines("one;two;;three;");
    VCall<void>(basic, 6 * 4, &lines);
    trace.strings.emplace_back(lines);
    AnsiString invalid("not a shader");
    Require(!p->LoadNativeProgram(invalid), "assembler rejection");
    p->ReleaseReference();
}

constexpr unsigned technique = 7, parameter = 21;
unsigned failedSlot;
HRESULT EffectResult(unsigned slot, unsigned a = 0, unsigned b = 0)
{
    Record(100 + slot, a, b);
    return failedSlot == slot ? S_FALSE : S_OK;
}
unsigned WINAPI Technique(void*, const char* name) { return !std::strcmp(name, "Draw") ? technique : 0; }
unsigned WINAPI Constant(void*, unsigned parent, const char* name)
{
    return !parent && !std::strcmp(name, "values") ? parameter : 0;
}
unsigned WINAPI ParameterElement(void*, unsigned parent, unsigned i)
{
    Record(30, parent, i);
    return i < 4 ? parent + i : 0;
}
HRESULT WINAPI SetTechnique(void*, unsigned id) { return EffectResult(58, id); }
HRESULT WINAPI Begin(void*, UINT* count, DWORD flags) { *count = 2; return EffectResult(63, flags); }
HRESULT WINAPI BeginPass(void*, unsigned pass) { return EffectResult(64, pass); }
template<unsigned Slot> HRESULT WINAPI Simple(void*) { return EffectResult(Slot); }
HRESULT WINAPI Scalar(void*, unsigned id, float value) { return EffectResult(30, id, std::bit_cast<unsigned>(value)); }
template<unsigned Slot, unsigned Width> HRESULT WINAPI Value(void*, unsigned id, const float* data)
{
    Floats(data, Width);
    return EffectResult(Slot, id);
}
template<unsigned Slot, unsigned Width> HRESULT WINAPI Values(void*, unsigned id, const float* data, unsigned count)
{
    Floats(data, Width * count);
    return EffectResult(Slot, id, count);
}
void* __cdecl TextureHandle(void*) { return &texture; }
HRESULT WINAPI SetTexture(void*, unsigned id, void* value) { return EffectResult(52, id, value == &texture); }

void Effects(void*& shared, bool& lost)
{
    auto* loader = VCall<CGShaderLoader*>(display, 85 * 4);
    const char* macros[] = {"MODE", "2", "ODD", nullptr};
    Require(loader && !loader->LoadEffect(nullptr, macros) && !loader->LoadEffect("unused.fx", nullptr), "effect arguments");
    Field<void*>(image, 0xf08) = nullptr;
    Require(!loader->LoadEffect("__missing_dx9_effect__.fx", macros) && !shared, "effect creation failure");
    trace.strings.emplace_back(loader->GetLastError());
    Field<void*>(image, 0xf08) = &device;
    alignas(String) unsigned char storage[sizeof(String)];
    String* profile = loader->GetProfile(reinterpret_cast<String*>(storage), 2);
    trace.strings.emplace_back(*profile);
    profile->~String();
    for (int state = 0; state < 3; ++state) {
        shared = state ? &effect : nullptr;
        lost = state == 1;
        Require(!loader->CreateTechnique("missing"), "unknown technique");
        trace.strings.emplace_back(loader->GetLastError());
        Require(!loader->CreateConstant("missing"), "unknown constant");
        trace.strings.emplace_back(loader->GetLastError());
    }
    Require(!loader->LoadEffect("unused.fx", macros), "one effect at a time");
    auto* t = loader->GetShader("Draw");
    auto* c = loader->GetShaderConstant("values");
    Require(t && t->IsValid() && c && c->IsValid(), "effect handles");
    for (unsigned failure : {0, 58, 63, 64, 65, 66, 67}) {
        failedSlot = failure;
        for (unsigned i : {0, 1, 2}) Record(31, VCall<bool>(t, 0, i));
        Record(32, t->ApplyPass());
        Record(33, t->Slot3());
        Record(34, t->EndPass());
    }
    float data[32];
    for (unsigned i = 0; i < 32; ++i) data[i] = i * 0.125f - 3;
    Record(35, c->Set1f(std::bit_cast<float>(0x7f800123u)));
    for (unsigned failure : {0, 34, 44}) {
        failedSlot = failure;
        Record(35, c->Set1f(-2));
        Record(36, c->Set2f(3, 4));
        Record(37, c->Set3f(3, 4, 5));
        Record(38, c->Set4f(3, 4, 5, 6));
        Record(39, c->SetArray1f(data, 2, 1));
        Record(40, c->SetArray3f(data, 2, 1));
        for (int i : {-1, 0, 1, 4}) Record(41, c->SetArray4f(data, 2, i));
        Record(42, c->SetMatrix4x4(data));
        Record(43, c->SetMatrix4x4Transpose(data));
        for (unsigned i : {0, 2, 4}) Record(44, c->SetMatrix4x4Index(data, i));
        Record(45, c->SetMatrix4x4Array(data, 1, 2));
        Record(46, c->SetTexture(reinterpret_cast<DisplayTexture*>(&texture)));
    }
    loader->UnloadEffect();
    Record(47, shared == &effect, lost);
    shared = nullptr;
    delete loader;
}

Trace Run(void* const* table, void*& shared, bool& lost)
{
    trace = {};
    std::memset(image, 0, sizeof(image));
    void* slots[155]{};
    slots[7] = reinterpret_cast<void*>(Extension);
    slots[14] = reinterpret_cast<void*>(Declaration);
    for (int i : {81, 85, 86}) slots[i] = table[i];
    Field<void**>(image, 0) = slots;
    Field<void*>(image, 0x54) = context;
    Field<void*>(image, 0xf08) = Field<void*>(image, 0x468c) = &device;
    Coverage();
    Programs();
    Effects(shared, lost);
    return std::move(trace);
}
} // namespace

int main(int argc, char** argv)
{
    if (argc != 2) return 2;
    SetDllDirectoryA(argv[1]);
    const auto* retail = reinterpret_cast<const unsigned char*>(
        LoadLibraryA((std::string(argv[1]) + "\\RenderDirectX9_7c_orig.dll").c_str()));
    Require(retail && LoadLibraryA((std::string(argv[1]) + "\\RenderDirectX9_7c.dll").c_str()), "load both renderers");
    auto* original = reinterpret_cast<void* const*>(retail + 0x14dfc);
    Require(original[81] == retail + 0xcd80 && original[85] == retail + 0xb8e0 && original[86] == retail + 0xb820,
            "61388 display table");
    auto install = reinterpret_cast<void(__cdecl*)(void**)>(DX9Private(argv[1], "?DX9InstallDisplaySlots@Jet@@"));
    auto** shared = static_cast<void**>(DX9Private(argv[1], "?dx9Effect@Jet@@"));
    auto* lost = static_cast<bool*>(DX9Private(argv[1], "?dx9EffectLost@Jet@@"));
    Require(install && shared && lost, "matching local map");
    void* local[155]{};
    install(local);
    deviceSlots[7] = reinterpret_cast<void*>(DeviceCaps);
    deviceSlots[57] = reinterpret_cast<void*>(State);
    deviceSlots[91] = reinterpret_cast<void*>(CreateShader);
    deviceSlots[92] = reinterpret_cast<void*>(BindShader);
    deviceSlots[94] = reinterpret_cast<void*>(Constants);
    shaderSlots[1] = reinterpret_cast<void*>(AddShaderRef);
    shaderSlots[2] = reinterpret_cast<void*>(ReleaseShader);
    textureSlots[16] = reinterpret_cast<void*>(TextureHandle);
    effectSlots[2] = reinterpret_cast<void*>(Simple<2>);
    effectSlots[9] = reinterpret_cast<void*>(Constant);
    effectSlots[11] = reinterpret_cast<void*>(ParameterElement);
    effectSlots[13] = reinterpret_cast<void*>(Technique);
    effectSlots[30] = reinterpret_cast<void*>(Scalar);
    effectSlots[34] = reinterpret_cast<void*>(Value<34, 4>);
    effectSlots[36] = reinterpret_cast<void*>(Values<36, 4>);
    effectSlots[38] = reinterpret_cast<void*>(Value<38, 16>);
    effectSlots[40] = reinterpret_cast<void*>(Values<40, 16>);
    effectSlots[44] = reinterpret_cast<void*>(Value<44, 16>);
    effectSlots[52] = reinterpret_cast<void*>(SetTexture);
    effectSlots[58] = reinterpret_cast<void*>(SetTechnique);
    effectSlots[63] = reinterpret_cast<void*>(Begin);
    effectSlots[64] = reinterpret_cast<void*>(BeginPass);
    effectSlots[65] = reinterpret_cast<void*>(Simple<65>);
    effectSlots[66] = reinterpret_cast<void*>(Simple<66>);
    effectSlots[67] = reinterpret_cast<void*>(Simple<67>);
    auto* base = const_cast<unsigned char*>(retail);
    const auto expected = Run(original, Field<void*>(base, 0x1be4c), Field<bool>(base, 0x1be50));
    const auto actual = Run(local, *shared, *lost);
    Require(expected.strings == actual.strings, "shader source, declarations, profiles and diagnostics");
    Require(expected.calls == actual.calls, "shader device calls, arguments, state and results");
    std::printf("DX9 shaders: %zu trace words and %zu texts matched\n", actual.calls.size(), actual.strings.size());
    return 0;
}
