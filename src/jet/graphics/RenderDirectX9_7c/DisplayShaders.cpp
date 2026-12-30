#include "DisplayShaders.h"
#include "DisplayDX9.h"
#include "DisplayFrame.h"
#include "../../core/KernelStandard_7c/X87.h"

#include <jet/Geometry.h>
#include <jet/GfxLanguage.h>
#include <jet/VCall.h>

#include <new>

// The renderer constructs these itself (0x11b40); RenderSystem does not export the nested class.
Jet::VertexProgramBasic::VPSymbol::VPSymbol() : indexed(false), number(0) {}
Jet::VertexProgramBasic::VPSymbol::~VPSymbol() = default;

namespace Jet {
using namespace DX9;

HRESULT DX9::AssembleShader(const AnsiString& text, ID3DXBuffer** code, ID3DXBuffer** errors, DWORD flags)
{
    using Assemble = HRESULT(WINAPI*)(const char*, UINT, const void*, void*, DWORD, ID3DXBuffer**, ID3DXBuffer**);
    static const auto assemble = reinterpret_cast<Assemble>(D3DXProc("D3DXAssembleShader"));
    return assemble ? assemble(text, text.Length(), nullptr, nullptr, flags, code, errors) : E_FAIL;
}

namespace {

// D3DX9_42 effect methods use stdcall, unlike Jet's display slots.
using Handle = const char*;
template<class R = HRESULT, class... A>
R EffectCall(ID3DXEffect* effect, unsigned offset, A... args)
{
    using Method = R(WINAPI*)(ID3DXEffect*, A...);
    return (*reinterpret_cast<Method**>(effect))[offset / 4](effect, args...);
}
}

class CGShaderTechniqueDirectX9 final : public CGShaderTechnique {
public:
    explicit CGShaderTechniqueDirectX9(Handle handle) : effect(dx9Effect), technique(handle) {}

    // 0x1870: the Win32 caller supplies a pass index after this, absent from the base declaration.
    bool __cdecl BeginPass() override;
    bool __cdecl EndPass() override
    {
        return EffectCall(effect, 0x108) == S_OK && EffectCall(effect, 0x10c) == S_OK;
    }
    bool __cdecl ApplyPass() override { return true; }
    bool __cdecl Slot3() override { return EffectCall(effect, 0x104) == S_OK; } // CommitChanges
    int __cdecl IsValid() override { return technique != nullptr; }

private:
    static bool __cdecl BeginIndexed(CGShaderTechniqueDirectX9* self, unsigned index)
    {
        UINT passes = 0;
        return EffectCall(self->effect, 0xe8, self->technique) == S_OK &&
               EffectCall(self->effect, 0xfc, &passes, 0u) == S_OK && index < passes &&
               EffectCall(self->effect, 0x100, index) == S_OK;
    }

    ID3DXEffect* effect;
    Handle technique;
};
JET_LAYOUT32(sizeof(CGShaderTechniqueDirectX9) == 12);

__declspec(naked) bool __cdecl CGShaderTechniqueDirectX9::BeginPass() { __asm jmp BeginIndexed }

class CGShaderConstantDirectX9 final : public CGShaderConstant {
public:
    explicit CGShaderConstantDirectX9(Handle handle) : effect(dx9Effect), param(handle) {}

    bool __cdecl Set1f(float x) const override
    {
        float value;
        X87Copy(value, x);
        return EffectCall(effect, 0x78, param, value) == S_OK;
    }
    bool __cdecl Set2f(float x, float y) const override { return Set4f(x, y, 0, 0); }
    bool __cdecl Set3f(float x, float y, float z) const override { return Set4f(x, y, z, 0); }
    bool __cdecl Set4f(float x, float y, float z, float w) const override
    {
        const Vector4 v{x, y, z, w};
        return EffectCall(effect, 0x88, param, &v) == S_OK;
    }
    // Only the four-component array setter is implemented by this backend (0x13b0).
    bool __cdecl SetArray1f(const float*, int, int) const override { return false; }
    bool __cdecl SetArray3f(const float*, int, int) const override { return false; }
    bool __cdecl SetArray4f(const float* v, int count, int first) const override
    {
        const Handle start = first > 0 ? Element(first) : param;
        return start && EffectCall(effect, 0x90, start, v, count) == S_OK;
    }
    bool __cdecl SetMatrix4x4(const float* m) const override { return EffectCall(effect, 0xb0, param, m) == S_OK; }
    bool __cdecl SetMatrix4x4Transpose(const float* m) const override { return EffectCall(effect, 0x98, param, m) == S_OK; }
    bool __cdecl SetMatrix4x4Index(const float* m, unsigned index) const override
    {
        const Handle element = Element(index);
        return element && EffectCall(effect, 0xb0, element, m) == S_OK;
    }
    bool __cdecl SetMatrix4x4Array(const float* m, unsigned, unsigned count) const override
    {
        return EffectCall(effect, 0xa0, param, m, count) == S_OK;
    }
    bool __cdecl SetTexture(DisplayTexture* texture) const override
    {
        return EffectCall(effect, 0xd0, param, texture->GetAPITexture()) == S_OK;
    }
    int __cdecl IsValid() override { return param != nullptr; }

private:
    Handle Element(unsigned i) const { return EffectCall<Handle>(effect, 0x2c, param, i); }
    ID3DXEffect* effect;
    Handle param;
};
JET_LAYOUT32(sizeof(CGShaderConstantDirectX9) == 12);

class CGShaderLoaderDirectX9 final : public CGShaderLoader {
public:
    explicit CGShaderLoaderDirectX9(Display* d) : display(d) {}

    bool __cdecl LoadEffect(const char* path, const char* const* defines) override // 0x1600
    {
        if (dx9Effect || !path || !defines) return false;
        struct Macro { const char* name; const char* value; };
        using Create = HRESULT(WINAPI*)(IDirect3DDevice9*, const char*, const Macro*, void*, DWORD,
                                       void*, ID3DXEffect**, ID3DXBuffer**);
        static const auto create = reinterpret_cast<Create>(D3DXProc("D3DXCreateEffectFromFileA"));
        if (!create) return false;
        unsigned n = 0;
        while (defines[n]) ++n;
        const unsigned pairs = n / 2;
        auto* macros = static_cast<Macro*>(Alloc::New((pairs + 1) * sizeof(Macro)));
        for (unsigned i = 0; i < pairs; ++i) macros[i] = {defines[2 * i], defines[2 * i + 1]};
        macros[pairs] = {};
        ID3DXBuffer* errors = nullptr;
        if (create(Device(display), path, macros, nullptr, 0x100, nullptr, &dx9Effect, &errors) != S_OK) {
            if (errors) lastError = static_cast<const char*>(errors->GetBufferPointer());
            UnloadEffect();
            dx9Effect = nullptr;
        }
        Alloc::Delete(macros);
        return dx9Effect != nullptr;
    }
    String* __cdecl GetProfile(String* result, int) override { return ::new (result) String(""); }
    void UnloadEffect() override
    {
        // 0x1730 releases the shared effect but does not clear the pointer or the lost flag.
        if (dx9Effect) EffectCall<ULONG>(dx9Effect, 8);
    }
    CGShaderTechnique* CreateTechnique(const char* name) override
    {
        if (!HasEffect(name)) return nullptr;
        if (Handle handle = EffectCall<Handle>(dx9Effect, 0x34, name)) return new CGShaderTechniqueDirectX9(handle);
        lastError.Setf("Cannot find technique named [%s]", name);
        return nullptr;
    }
    CGShaderConstant* CreateConstant(const char* name) override
    {
        if (!HasEffect(name)) return nullptr;
        if (Handle handle = EffectCall<Handle>(dx9Effect, 0x24, Handle{}, name)) return new CGShaderConstantDirectX9(handle);
        lastError.Setf("Failed to find shader constant [%s]", name);
        return nullptr;
    }

private:
    bool HasEffect(const char* name)
    {
        if (dx9Effect && !dx9EffectLost) return true;
        lastError.Setf("Cannot create technique[%s] - No context loaded.", name);
        return false;
    }
    Display* display;
};
JET_LAYOUT32(sizeof(CGShaderLoaderDirectX9) == 0x24);

namespace {
CGShaderLoader* __cdecl CreateShaderLoader(Display* display) { return new CGShaderLoaderDirectX9(display); }

// The writable VertexProgramBasic exports have the original const-qualified data names.
template<class T>
T& Parameter(const char* name)
{
    return *reinterpret_cast<T*>(GetProcAddress(GetModuleHandleA("RenderSystem_7c.dll"), name));
}

Vector4*& Environment()
{
    static auto& env = Parameter<Vector4*>("?envParameters@VertexProgramBasic@Jet@@1PAVVector4@2@A");
    return env;
}

const PString directX("DirectX"), directX9("DirectX9");

void InitializeParameters(Display* display)
{
    using Opcode = VertexProgramBasic::OpcodeMap;
    using Result = VertexProgramBasic::ResultMap;
    static const Opcode opcodes[] = {
        {"ERROR ", 0}, {nullptr, 1}, {"add ", 2}, {"mov ", 3}, {"dp3 ", 4}, {"dp4 ", 5},
        {nullptr, 6}, {"dst ", 7}, {"exp ", 8}, {"expp ", 9}, {nullptr, 10}, {"frc ", 11},
        {"log ", 12}, {"lit ", 13}, {"logp ", 14}, {nullptr, 15}, {"mad ", 16}, {"max ", 17},
        {"min ", 18}, {"mov ", 19}, {"mul ", 20}, {nullptr, 21}, {nullptr, 22}, {"rcp ", 23},
        {"rsq ", 24}, {"sge ", 25}, {nullptr, 26}, {"slt ", 27}, {"sub ", 28}, {nullptr, 29},
        {nullptr, 30}, {"m3x2 ", 31}, {"m3x3 ", 32}, {"m3x4 ", 33}, {"m4x3 ", 34}, {"m4x4 ", 35}
    };
    static const Result outputs[] = {
        {"oPos", false, 0}, {"oD0", false, 1}, {"oD1", false, 2}, {"oFog", false, 3},
        {"oPts", false, 4}, {"oBugger", false, 5}, {"oT", true, 6}
    };
    Parameter<const Opcode*>("?opcodeMap@VertexProgramBasic@Jet@@1PBUOpcodeMap@12@B") = opcodes;
    Parameter<const Result*>("?resultMap@VertexProgramBasic@Jet@@1PBUResultMap@12@B") = outputs;
    Parameter<const char*>("?apiName@VertexProgramBasic@Jet@@1PBDB") = "DirectX9";
    Parameter<const char*>("?vertexSymbol@VertexProgramBasic@Jet@@1PBDB") = "v%d";
    Parameter<const char*>("?resultSymbol@VertexProgramBasic@Jet@@1PBDB") = "%s%d";
    Parameter<const char*>("?addressSymbol@VertexProgramBasic@Jet@@1PBDB") = "a0";
    Parameter<const char*>("?tempSymbol@VertexProgramBasic@Jet@@1PBDB") = "r%d";
    Parameter<const char*>("?logInstr@VertexProgramBasic@Jet@@1PBDB") = "logp ";
    Parameter<const char*>("?expInstr@VertexProgramBasic@Jet@@1PBDB") = "expp ";
    Parameter<const char*>("?instSeperator@VertexProgramBasic@Jet@@1PBDB") = "\n";
    D3DCAPS9 caps;
    Device(display)->GetDeviceCaps(&caps);
    Parameter<int>("?numTmpRegisters@VertexProgramBasic@Jet@@1HA") = 12;
    Parameter<int>("?numEnvParameters@VertexProgramBasic@Jet@@1HA") = caps.MaxVertexShaderConst;
    Parameter<int>("?numLocalParameters@VertexProgramBasic@Jet@@1HA") = caps.MaxVertexShaderConst;
    Parameter<int>("?numTotalParameters@VertexProgramBasic@Jet@@1HA") = caps.MaxVertexShaderConst;
    Environment() = static_cast<Vector4*>(Alloc::New(caps.MaxVertexShaderConst * sizeof(Vector4)));
}

}

class VertexProgramDirectX9 final : public VertexProgramBasic {
public:
    VertexProgramDirectX9(Display* d, VertexType* type) : VertexProgram(d, type), VertexProgramBasic(d, type), owner(d)
    {
        static auto& users = Parameter<int>("?staticParameterInit@VertexProgramBasic@Jet@@1HA");
        if (users++ == 0) InitializeParameters(d);
    }
    ~VertexProgramDirectX9() override
    {
        if (code) code->Release();
        if (shader) {
            shader->Release();
            if (bound == this) End();
        }
    }
    VertexProgram* __cdecl CreateShared() override
    {
        auto* copy = new VertexProgramDirectX9(nullptr, nullptr);
        InitInstance(*copy);
        copy->owner = owner;
        if ((copy->code = code)) code->AddRef();
        if ((copy->shader = shader)) shader->AddRef();
        return copy;
    }
    int __cdecl GetApi() const override { return 2; }
    bool __cdecl Defines(const PString& name) const override { return name == directX || name == directX9; }
    bool __cdecl CompileProgram() override { return LoadNativeProgram(source); }
    bool __cdecl RestoreProgram() override { return !vertexType || LoadNativeProgram(source); }
    bool __cdecl LoadNativeProgram(AnsiString& text) override // 0x120a0
    {
        if (used) Alloc::Delete(used);
        used = nullptr;
        ID3DXBuffer* errors = nullptr;
        if (AssembleShader(text, &code, &errors, 1) != S_OK) {
            if (errors) errors->Release();
            return false;
        }
        auto* words = static_cast<const DWORD*>(code->GetBufferPointer());
        Device(owner)->CreateVertexShader(words, &shader);
        if (!vertexType) return true; // Keep bytecode until SetVertexType supplies the declaration.
        InstallDeclaration(words);
        return (vertexType->GetApiFlags() & 0x80000000u) != 0;
    }
    bool __cdecl SetVertexType(VertexType* type) override
    {
        if (!VertexProgram::SetVertexType(type)) return false;
        if (code) InstallDeclaration(static_cast<const DWORD*>(code->GetBufferPointer()));
        return true;
    }
    bool __cdecl End() const override
    {
        SetShader(nullptr);
        bound = nullptr;
        if (field5c) SetSpecular(oldSpecular);
        return true;
    }
    void __cdecl LoadConstantRegisters() const override
    {
        for (unsigned i = 0; i < constants.count; ++i) {
            const auto* c = constants.data[i];
            if (c->kind == 1) Upload(c->reg, &c->state, 1);
            else if (c->kind == 2) Upload(c->reg, reinterpret_cast<const float*>(c->state), 1);
        }
    }
    bool __cdecl SetLocalConstant(int reg, const Vector4& value) const override { return SetLocals(reg, &value, 1); }
    bool __cdecl SetLocalConstantDirect(int reg, const Vector4& value) const override
    {
        Upload(reg, &value, 1);
        return true;
    }
    bool __cdecl SetLocalConstants(int reg, const Vector4* values, int count) const override
    {
        Upload(reg, values, count);
        return false; // 0x129fc, even after a successful upload
    }
    bool __cdecl SetEnvConstant(int reg, const Vector4& value) const override { return SetEnvironment(reg, &value, 1); }

    // These Win32 cdecl slots have extra stack arguments not declared on the RenderSystem base.
    int __cdecl Slot12() override;
    int __cdecl Slot15() override;
    int __cdecl Slot20() override;
    int __cdecl Slot21() override;
    int __cdecl Slot22() override;
    int __cdecl Slot25() override;

private:
    void __cdecl GetProgramHeader(AnsiString& header) const override
    {
        header.Setf("vs.%.1f\n", generation == 1.0f ? 1.1f : generation);
    }
    void __cdecl FinishLine(AnsiString& line) const override
    {
        for (char* c = const_cast<char*>(static_cast<const char*>(line)); *c; ++c)
            if (*c == ';') *c = '\n';
    }
    int __cdecl GetSwizzleConstant() override
    {
        if (field48 < 0) {
            field48 = GetFreeRegisters(1, PString("__swizConst"), used, false);
            if (field48 < 0) return -1;
            declarations.Addf("def c%d,0,1,-1,0\n", field48);
        }
        return field48;
    }
    bool __cdecl ProcessVertexSymbol(const VertexSymbolEntry* s) override
    {
        struct Input { const char* declaration; int reg; bool indexed; };
        static const Input inputs[] = {
            {"dcl_position0 v0\n", 0}, {"dcl_blendweight0 v1\n", 1}, {"dcl_normal0 v2\n", 2},
            {"dcl_color0 v3\n", 3}, {"dcl_color1 v4\n", 4}, {"dcl_fog0 v5\n", 5},
            {"dcl_texcoord%d v%d\n", 8, true}, {"dcl_blendindices0 v6\n", 6}, {"dcl_position%d v%d\n", 10, true}
        };
        const auto& input = inputs[s->type - 3];
        const int reg = input.reg + (input.indexed ? s->field0c : 0);
        auto* api = new VPSymbol;
        api->name.Setf("v%d", reg);
        if (input.indexed) declarations.Addf(input.declaration, s->field0c, reg);
        else declarations += input.declaration;
        s->api = api;
        return true;
    }
    void InstallDeclaration(const DWORD* words)
    {
        VCall<void>(display, 0x38, vertexType, words, programName.Text());
        code->Release();
        code = nullptr;
    }
    void SetShader(IDirect3DVertexShader9* next) const
    {
        if (Changed(owner, 0x383c, next)) CachedDevice(owner)->SetVertexShader(next);
    }
    void SetSpecular(bool enabled) const
    {
        auto& current = Field<bool>(owner, 0x1c0d);
        if (current == enabled) return;
        if (!Field<bool>(owner, 0x1c0c)) RenderState(owner, D3DRS_SPECULARENABLE, enabled);
        current = enabled;
    }
    void Upload(int reg, const void* values, int count) const
    {
        CachedDevice(owner)->SetVertexShaderConstantF(reg, static_cast<const float*>(values), count);
    }
    static void CopyConstant(Vector4& dst, const Vector4& value)
    {
        X87Copy(dst.x, value.x);
        X87Copy(dst.y, value.y);
        X87Copy(dst.z, value.z);
        X87Copy(dst.w, value.w);
    }
    bool SetLocals(int reg, const Vector4* values, int count) const
    {
        auto** entries = LocalRegMap(reg);
        if (entries) {
            for (int i = 0; i < count; ++i) CopyConstant(*reinterpret_cast<Vector4*>(&entries[i]->state), values[i]);
            if (bound == this) Upload(reg, values, count);
        }
        return true;
    }
    static bool SetEnvironment(int reg, const Vector4* values, int count)
    {
        auto* dst = Environment() + reg;
        for (int i = 0; i < count; ++i) CopyConstant(dst[i], values[i]);
        if (auto* active = bound) {
            for (int i = 0; i < count; ++i)
                if (auto* entry = active->EnvRegMap(reg + i)) active->Upload(entry->reg, values + i, 1);
        }
        return true;
    }
    // The vtordisp thunk passes the virtual VertexProgram subobject, 0x7c bytes into the allocation.
    static VertexProgramDirectX9* Program(VertexProgram* base)
    {
        return reinterpret_cast<VertexProgramDirectX9*>(reinterpret_cast<char*>(base) - 0x7c);
    }
    static bool __cdecl NoLights(VertexProgram*, const DisplayLightList& lights) { return lights.Count() == 0; }
    static bool __cdecl BindProgram(VertexProgram* base, bool loadConstants)
    {
        auto* p = Program(base);
        bound = p;
        if (loadConstants) p->LoadConstantRegisters();
        p->LoadProgramMatrices();
        p->SetShader(p->shader);
        if (p->field5c) {
            p->oldSpecular = Field<bool>(p->owner, 0x1c0d);
            p->SetSpecular(true);
        }
        return true;
    }
    static bool __cdecl SetSymbol(VertexProgram* base, const GfxSymbolId& id, const Vector4* value)
    {
        return id.extra == 1 && SetSymbols(base, id, value);
    }
    static bool __cdecl SetSymbols(VertexProgram* base, const GfxSymbolId& id, const Vector4* values)
    {
        return id.local ? SetEnvironment(id.number, values, id.extra) : Program(base)->SetLocals(id.number, values, id.extra);
    }
    static bool __cdecl SetLocalRange(VertexProgram* base, int reg, const Vector4* values, int count)
    {
        return Program(base)->SetLocals(reg, values, count);
    }

    inline static VertexProgramDirectX9* bound;
    Display* owner;
    ID3DXBuffer* code = nullptr;
    IDirect3DVertexShader9* shader = nullptr;
    bool oldSpecular = false;
};
JET_LAYOUT32(sizeof(VertexProgramDirectX9) == 0xc4);

__declspec(naked) int __cdecl VertexProgramDirectX9::Slot12() { __asm jmp NoLights }
__declspec(naked) int __cdecl VertexProgramDirectX9::Slot15() { __asm jmp BindProgram }
__declspec(naked) int __cdecl VertexProgramDirectX9::Slot20() { __asm jmp SetSymbol }
__declspec(naked) int __cdecl VertexProgramDirectX9::Slot21() { __asm jmp SetSymbol }
__declspec(naked) int __cdecl VertexProgramDirectX9::Slot22() { __asm jmp SetSymbols }
__declspec(naked) int __cdecl VertexProgramDirectX9::Slot25() { __asm jmp SetLocalRange }

namespace {
VertexProgram* __cdecl CreateVertexProgram(Display* display, VertexType* type)
{
    return Field<bool>(display, 0x211) ? new VertexProgramDirectX9(display, type) : nullptr;
}

void __cdecl SetAlphaToCoverage(Display* display, bool enabled)
{
    if (!VCall<bool>(display, 0x1c, 6)) return;
    if (VCall<bool>(display, 0x1c, 7))
        RenderState(display, D3DRS_POINTSIZE, MAKEFOURCC('A', '2', 'M', enabled ? '1' : '0'));
    else
        RenderState(display, D3DRS_ADAPTIVETESS_Y, enabled ? MAKEFOURCC('A', 'T', 'O', 'C') : 0);
    auto& flags = Field<unsigned char>(Field<void*>(display, 0x54), 0xa0);
    flags = (flags & 0x7f) | (enabled << 7);
}

} // namespace

void DX9::InstallShaders(void** slots)
{
    slots[81] = reinterpret_cast<void*>(CreateVertexProgram);
    slots[85] = reinterpret_cast<void*>(CreateShaderLoader);
    slots[86] = reinterpret_cast<void*>(SetAlphaToCoverage);
}

} // namespace Jet
