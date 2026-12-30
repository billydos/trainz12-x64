#include "DisplayDX9.h"
#include "DisplayShaders.h"

#include <jet/RenderSystem.h>
#include <jet/VCall.h>

#include <bit>
#include <xmmintrin.h>

namespace Jet {
namespace DX9 {
namespace {

template<unsigned offset>
void __cdecl BindWhite(Display* display, unsigned unit)
{
    auto* texture = Field<IDirect3DBaseTexture9*>(display, offset);
    if (Changed(display, 0x3818 + unit * 4, texture)) CachedDevice(display)->SetTexture(unit, texture);
    SamplerState(display, unit, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
    SamplerState(display, unit, D3DSAMP_MAGFILTER, D3DTEXF_POINT);
    SamplerState(display, unit, D3DSAMP_MINFILTER, D3DTEXF_POINT);
    SamplerState(display, unit, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP);
    SamplerState(display, unit, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP);
}

// Slot 46 shares the single ret at RVA 0xa7f0 with the other inert DX9 hooks.
void __cdecl Slot46(Display*) {}

struct Command {
    unsigned unit;
    DWORD value;
    unsigned state;
    Command* next;
    JET_HEAP_OBJECT
};

struct Stage {
    Command* head = nullptr;
    Command* tail = nullptr;
    unsigned unused;
    JET_HEAP_OBJECT

    void Add(unsigned unit, unsigned state, DWORD value)
    {
        auto* command = new Command{unit, value, state, nullptr};
        if (head) tail->next = command;
        else head = command;
        tail = command;
    }

    ~Stage()
    {
        while (head) {
            Command* command = head;
            head = command->next;
            delete command;
        }
    }
};
JET_LAYOUT32(sizeof(Stage) == 12 && sizeof(Command) == 16);

Stage* __cdecl Build(Display* display, int, const TextureArgs* color, const TextureArgs* alpha)
{
    if (!Field<bool>(display, 0x1079)) return nullptr;
    auto* stage = new Stage;
    VCall<void>(display, 0x17c, stage, color);
    VCall<void>(display, 0x17c, stage, alpha);
    return stage;
}

Stage* __cdecl Load(Display* display, File* file)
{
    if (!Field<bool>(display, 0x1079)) return nullptr;
    auto* stage = new Stage;
    while (VCall<bool>(display, 0x178, stage, file)) {}
    return stage;
}

void __cdecl Release(Display*, Stage* stage) { delete stage; }

// RVA 0x14af0..0x14bff. INTERPOLATE's third source selects the blend operation itself.
void __cdecl Append(Display*, Stage* stage, const TextureArgs& args)
{
    static constexpr DWORD operations[]{D3DTOP_SELECTARG1, D3DTOP_MODULATE, D3DTOP_ADD, D3DTOP_ADDSIGNED,
        D3DTOP_MULTIPLYADD, D3DTOP_MULTIPLYADD, D3DTOP_SUBTRACT, D3DTOP_BLENDCURRENTALPHA,
        D3DTOP_DOTPRODUCT3, D3DTOP_DOTPRODUCT3};
    static constexpr DWORD blends[]{D3DTOP_BLENDCURRENTALPHA, D3DTOP_BLENDDIFFUSEALPHA,
                                     D3DTOP_BLENDTEXTUREALPHA, D3DTOP_BLENDFACTORALPHA};
    static constexpr DWORD sources[]{D3DTA_CURRENT, D3DTA_DIFFUSE, D3DTA_TEXTURE, D3DTA_TFACTOR};
    // MODE_STAGE indexes the next word of the adjacent retail tables.
    static constexpr unsigned states[][4]{
        {D3DTSS_COLOROP, D3DTSS_COLORARG1, D3DTSS_COLORARG2, D3DTSS_COLORARG0},
        {D3DTSS_ALPHAOP, D3DTSS_ALPHAARG1, D3DTSS_ALPHAARG2, D3DTSS_ALPHAARG0},
        {D3DTSS_COLORARG1, D3DTSS_COLORARG2, D3DTSS_COLORARG0, D3DTSS_COLOROP}};
    const unsigned unit = args.GetStage();
    const auto mode = args.GetMode();
    if (mode == MODE_NONE) return;
    const int fn = args.GetFn();
    DWORD op = operations[fn];
    if (fn == 7) op = blends[args.GetLoc(2)];
    else if ((fn == 1 || fn == 3) && args.GetMultiplier() != 1)
        op = fn == 3 ? D3DTOP_ADDSIGNED2X : (args.GetMultiplier() == 2 ? D3DTOP_MODULATE2X : D3DTOP_MODULATE4X);
    stage->Add(unit, states[mode][0], op);
    auto argument = [&](int i) {
        const DWORD modifier = args.IsArgMinus(i) ? D3DTA_COMPLEMENT : 0;
        stage->Add(unit, states[mode][i + 1], sources[args.GetLoc(i)] | modifier);
    };
    argument(0);
    if (args.GetNumArgs() > 1) argument(1);
    if (args.GetNumArgs() > 2 && fn != 7) argument(2);
}

void __cdecl Apply(Display* display, const Stage* stage)
{
    if (!stage) {
        StageState(display, 0, D3DTSS_COLOROP, D3DTOP_MODULATE);
        StageState(display, 0, D3DTSS_ALPHAOP, D3DTOP_MODULATE);
        StageState(display, 1, D3DTSS_COLOROP, D3DTOP_DISABLE);
        return;
    }
    for (auto* command = stage->head; command; command = command->next) {
        if (!Field<bool>(display, 0x4a) && command->state == D3DTSS_COLOROP && command->value != D3DTOP_DISABLE)
            continue;
        StageState(display, command->unit, command->state, command->value);
    }
}

void __cdecl Reset(Display* display, unsigned unit)
{
    if (unit) {
        StageState(display, unit, D3DTSS_COLOROP, D3DTOP_DISABLE);
        StageState(display, unit, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
    } else if (Field<bool>(display, 0x4a)) {
        StageState(display, 0, D3DTSS_COLOROP, D3DTOP_MODULATE);
        StageState(display, 0, D3DTSS_COLORARG1, D3DTA_TEXTURE);
        StageState(display, 0, D3DTSS_COLORARG2, D3DTA_CURRENT);
        StageState(display, 0, D3DTSS_ALPHAOP, D3DTOP_MODULATE);
        StageState(display, 0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
        StageState(display, 0, D3DTSS_ALPHAARG2, D3DTA_CURRENT);
    }
}

void __cdecl Constant(Display* display, unsigned, const Color& color)
{
    RenderState(display, D3DRS_TEXTUREFACTOR, Display::ConvertColor(color));
}

void __cdecl SignedConstant(Display* display, unsigned, const Color& color)
{
    auto channel = [](float value) -> DWORD { return _mm_cvtt_ss2si(_mm_set_ss(value * 127.0f + 128.0f)); };
    // The original adds the truncated channels, without clamping or masking.
    const DWORD factor = (channel(color.a) << 24) + (channel(color.r) << 16) + (channel(color.g) << 8) + channel(color.b);
    RenderState(display, D3DRS_TEXTUREFACTOR, factor);
}

void __cdecl SetRenderTarget(Display* display, DisplayTextureDirectX9* texture, unsigned face)
{
    const bool offscreen = texture && Field<bool>(display, 0x49);
    auto& saved = Field<IDirect3DSurface9*>(display, 0x19d0);
    if (offscreen) {
        RenderState(display, D3DRS_MULTISAMPLEANTIALIAS, FALSE);
        if (!saved) Device(display)->GetDepthStencilSurface(&saved);
        auto* color = texture->GetSurface(0, face);
        auto* depth = texture->GetDepthSurface(0, face);
        Device(display)->SetRenderTarget(0, color);
        color->Release();
        if (depth) {
            // Retail rebinds the device-held color surface before attaching a custom depth buffer.
            Device(display)->SetRenderTarget(0, color);
            Device(display)->SetDepthStencilSurface(depth);
            depth->Release();
        }
    } else {
        if (display->State()[0xa1] & 8) RenderState(display, D3DRS_MULTISAMPLEANTIALIAS, TRUE);
        if (saved) {
            IDirect3DSurface9* back = nullptr;
            Device(display)->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back);
            Device(display)->SetRenderTarget(0, back);
            Device(display)->SetDepthStencilSurface(saved);
            saved->Release();
            saved = nullptr;
            back->Release();
        }
    }
    auto& view = Field<D3DMATRIX>(display, 0x1098);
    view._22 = offscreen ? -1.0f : 1.0f;
    CachedDevice(display)->SetTransform(D3DTS_VIEW, &view);
    auto& flags = Field<unsigned char>(display, 0x1070);
    if (offscreen) flags |= 8;
    else flags &= ~8;
    VCall<void>(display, 0x1d8, *reinterpret_cast<const DCull*>(display->State() + 0x28));
    if (offscreen) Field<unsigned char>(texture, 0x2c) &= ~4;
}

const PString directX9("DirectX9");

void PixelShader(Display* display, IDirect3DPixelShader9* shader)
{
    if (Changed(display, 0x3838, shader)) CachedDevice(display)->SetPixelShader(shader);
}

void BumpMatrixState(Display* display, int stage, const Vector4& matrix)
{
    StageState(display, stage, D3DTSS_BUMPENVMAT00, std::bit_cast<DWORD>(matrix.x));
    StageState(display, stage, D3DTSS_BUMPENVMAT01, std::bit_cast<DWORD>(matrix.y));
    StageState(display, stage, D3DTSS_BUMPENVMAT10, std::bit_cast<DWORD>(matrix.z));
    StageState(display, stage, D3DTSS_BUMPENVMAT11, std::bit_cast<DWORD>(matrix.w));
}

}  // namespace
}  // namespace DX9

// The private table at RVA 0x15324 extends TextureCombiner; its ReferenceCount is at +0x6c.
class TextureCombinerDirectX9 : public TextureCombiner {
public:
    explicit TextureCombinerDirectX9(Display* owner) : TextureCombiner(owner), dxDisplay(owner) {}
    ~TextureCombinerDirectX9() override { if (shader) shader->Release(); }

    bool __cdecl LoadNativeFormat(const PString& name, const char* text) override
    {
        SetProgramName(name);
        return LoadSource(AnsiString(text));
    }
    bool __cdecl CompileProgram() override
    {
        ID3DXBuffer* code;
        ID3DXBuffer* errors = nullptr;
        if (DX9::AssembleShader(source, &code, &errors, 1) != D3D_OK) {
            if (errors) errors->Release();
            return false;
        }
        // This slot reports assembly success, not the result of CreatePixelShader.
        DX9::Device(dxDisplay)->CreatePixelShader(static_cast<const DWORD*>(code->GetBufferPointer()), &shader);
        code->Release();
        return true;
    }
    bool __cdecl Bind() const override
    {
        if (!shader) return false;
        for (unsigned i = 0; i < constants.count; ++i) {
            const auto* c = constants.data[i];
            DX9::CachedDevice(dxDisplay)->SetPixelShaderConstantF(c->index, &c->value.x, 1);
        }
        if (bumpChanged) {
            for (unsigned i = 0; i < bumpEnv.count; ++i) {
                const auto* env = bumpEnv.data[i];
                DX9::StageState(dxDisplay, env->stage, D3DTSS_BUMPENVLSCALE, std::bit_cast<DWORD>(env->scale));
                DX9::StageState(dxDisplay, env->stage, D3DTSS_BUMPENVLOFFSET, std::bit_cast<DWORD>(env->bias));
            }
            for (unsigned i = 0; i < bumpMatrices.count; ++i) {
                const auto* item = bumpMatrices.data[i];
                DX9::BumpMatrixState(dxDisplay, item->stage, item->matrix);
            }
        }
        DX9::PixelShader(dxDisplay, shader);
        return true;
    }
    bool __cdecl End() const override
    {
        DX9::PixelShader(dxDisplay, nullptr);
        return true;
    }
    bool __cdecl Defines(const PString& name) const override { return name == DX9::directX9; }
    bool __cdecl AddInstruction(const Instruction* instruction) override;
    void __cdecl SetBumpEnvScale(int stage, float scale, bool apply) override
    {
        TextureCombiner::SetBumpEnvScale(stage, scale, apply);
        DX9::StageState(dxDisplay, stage, D3DTSS_BUMPENVLSCALE, std::bit_cast<DWORD>(scale));
    }
    void __cdecl SetBumpEnvBias(int stage, float bias, bool apply) override
    {
        TextureCombiner::SetBumpEnvBias(stage, bias, apply);
        DX9::StageState(dxDisplay, stage, D3DTSS_BUMPENVLOFFSET, std::bit_cast<DWORD>(bias));
    }
    void __cdecl SetBumpEnvMatrix(int stage, const Vector4& matrix, bool apply) override
    {
        TextureCombiner::SetBumpEnvMatrix(stage, matrix, apply);
        DX9::BumpMatrixState(dxDisplay, stage, matrix);
    }
    int __cdecl GetApi() const override { return 2; }

private:
    virtual bool __cdecl LoadSource(const AnsiString& text)
    {
        source = text;
        return CompileProgram();
    }
    // The last five private slots share the false and integer-zero bodies at 0x13a0 and 0xfc00.
    virtual bool __cdecl Slot19() { return false; }
    virtual bool __cdecl Slot20() { return false; }
    virtual bool __cdecl Slot21() { return false; }
    virtual int __cdecl Slot22() { return 0; }
    virtual bool __cdecl Slot23() { return false; }

    Display* dxDisplay;
    IDirect3DPixelShader9* shader = nullptr;
};
JET_LAYOUT32(sizeof(TextureCombinerDirectX9) == 0x74);

bool __cdecl TextureCombinerDirectX9::AddInstruction(const Instruction* instruction)
{
    // The program parser's opcode, register and modifier numbers (RVA 0x148d0..0x14aef).
    static constexpr const char* opcodes[]{"def", nullptr, "phase", "add", "bem", "cmp", "cnd", "dp3", "dp4",
        "lrp", "mad", "mov", "mul", "sub", "tex", "texbem", "texbeml", "texcoord", "texcrd", "texdepth",
        "texdp3", "texdp3tex", "texkill", "texld", "texreg2ar", "texreg2gb", "texreg2rgb", "texm3x2depth",
        "texm3x2pad", "texm3x2tex", "texm3x3", "texm3x3pad", "texm3x3tex", "texm3x3spec", "texm3x3vspec"};
    static constexpr const char* registers[]{"c", "r", "v", "t"};
    static constexpr const char* modifiers[]{"", "_x2", "_x4", "_x8", "_d2", "_d4", "_d8", "_dz", "_dw",
        "_sat", "1-", "-", "_bias", "_x2", "_bx2", ".r", ".g", ".b", ".a", ".rg", ".rb", ".ra", ".gb",
        ".ga", ".ba", ".rgb", ".rga", ".gba", ".rba"};
    AnsiString line;
    auto appendModifiers = [&](const ParseList<ModifierItem>* list) {
        if (list) for (auto* m = list->head; m; m = m->next) line += modifiers[m->type];
    };
    if (instruction->flag) line += "+ ";
    if (instruction->opcode == 1) line.Addf("ps.%3.1f", instruction->value);
    else line += opcodes[instruction->opcode];
    appendModifiers(instruction->mods);
    line += " ";
    if (instruction->operands) {
        for (auto* reg = instruction->operands->head; reg; reg = reg->next) {
            appendModifiers(reg->mods1);
            line += registers[reg->type];
            line.Addf("%d", reg->index);
            appendModifiers(reg->mods2);
            if (reg->next) line += ", ";
        }
    }
    if (instruction->opcode == 0) {
        line.Addf(", %f, %f, %f, %f", std::bit_cast<float>(instruction->field18), std::bit_cast<float>(instruction->field1c),
                  std::bit_cast<float>(instruction->field20), std::bit_cast<float>(instruction->field24));
    }
    source += line;
    source += "\n";
    return true;
}

namespace DX9 {
static TextureCombiner* __cdecl CreateCombiner(Display* display) { return new TextureCombinerDirectX9(display); }

void InstallTextures(void** slots)
{
    slots[40] = reinterpret_cast<void*>(BindWhite<0xf0c>);
    slots[41] = reinterpret_cast<void*>(BindWhite<0xf10>);
    slots[46] = reinterpret_cast<void*>(Slot46);
    slots[71] = reinterpret_cast<void*>(Build);
    slots[72] = reinterpret_cast<void*>(Load);
    slots[73] = reinterpret_cast<void*>(Release);
    slots[74] = reinterpret_cast<void*>(Apply);
    slots[75] = reinterpret_cast<void*>(Reset);
    slots[76] = reinterpret_cast<void*>(Constant);
    slots[77] = reinterpret_cast<void*>(SignedConstant);
    slots[79] = reinterpret_cast<void*>(CreateCombiner);
    slots[95] = reinterpret_cast<void*>(Append);
    slots[116] = reinterpret_cast<void*>(SetRenderTarget);
}
}  // namespace DX9
}  // namespace Jet
