// RenderOpenGL_7c: pixel-program plugins. Slot numbers and layouts are for Jet 61388.
#pragma once

#include "DisplayObject.h"
#include "OpenGLExtensions.h"

#include <jet/GfxLanguage.h>
#include <jet/Plugin.h>

namespace Jet {
namespace GL::Combiner {
using Reg = TextureCombiner::RegisterItem;
using Mods = ParseList<TextureCombiner::ModifierItem>;
using Line = TextureCombiner::Instruction;

// TexProgramParser's opcode, register file and modifier numbers.
enum Op {
    Def, Ps, Phase, Add, Bem, Cmp, Cnd, Dp3, Dp4, Lrp, Mad, Mov, Mul, Sub, Tex, TexBem, TexBemL,
    TexCoord, TexCrd, TexDepth, TexDp3, TexDp3Tex, TexKill, TexLd, TexReg2Ar, TexReg2Gb, TexReg2Rgb,
    TexM3x2Depth, TexM3x2Pad, TexM3x2Tex, TexM3x3, TexM3x3Pad, TexM3x3Tex, TexM3x3Spec, TexM3x3VSpec
};
enum File { C, R, V, T };
enum Mod {
    X2 = 1, X4, X8, D2, D4, D8, Dz, Dw, Sat, Complement, Negate, Bias, Twice, Expand,
    Red, Green, Blue, Alpha, Rg, Rb, Ra, Gb, Ga, Ba, Rgb, Rga, Gba, Rba
};
constexpr int arity[] = {1, 0, 0, 3, 3, 4, 4, 3, 3, 4, 4, 2, 3, 3, 1, 2, 2, 1, 2, 1, 2, 2, 1, 2,
                         2, 2, 2, 2, 2, 2, 2, 2, 2, 3, 2};
inline bool Valid(const Line& line)
{
    const unsigned op = line.opcode;
    if (op > TexM3x3VSpec || static_cast<unsigned>(line.address) > 5) return false;
    return !arity[op] || (line.operands && line.operands->count == arity[op]);
}
inline bool Has(const Mods* mods, int type)
{
    for (auto* m = mods ? mods->head : nullptr; m; m = m->next)
        if (m->type == type) return true;
    return false;
}
Vector4 Literal(const Line& line);

template <class Result, class... Args>
auto Proc(const char* name)
{
    return reinterpret_cast<Result(APIENTRY*)(Args...)>(wglGetProcAddress(name));
}
constexpr GLenum arbTarget = 0x8804, nvTarget = 0x8870, atiTarget = 0x8920;

// ATI_fragment_shader represents colour and alpha as two separate operations.
struct AtiInput { GLuint reg, replicate, mods; };
struct AtiOp {
    int op;
    GLuint dst, mask, mods;
    bool color, alpha;
    AtiInput input[3];
};
AtiOp TranslateATI(const Line& line);
}  // namespace GL::Combiner

class TextureCombinerOpenGLPlugin : public TextureCombiner, public PluginInstance {
public:
    TextureCombinerOpenGLPlugin() : TextureCombiner(nullptr) {}
    // Both intermediate slots point to 0x1e6a0, not to exported RenderSystem methods.
    bool __cdecl Defines(const PString&) const override { return false; }
    bool __cdecl AddInstruction(const Instruction*) override { return false; }
    int __cdecl GetApi() const override { return 0; }
    virtual void __cdecl SetDisplay(Display* d) { glDisplay = display = d; }  // 18
    virtual bool __cdecl Init() { return false; }                          // 19
    JET_HEAP_OBJECT

protected:
    void* Context() const { return GL::Field<void*>(glDisplay, 0x54); }
    const TextureCombiner*& Current() const { return GL::Field<const TextureCombiner*>(Context(), 0x2c0); }
    const char* NativeText(const PString& name, const char* text);
    bool BindProgram(GLenum target, GLuint id) const;
    bool SetLocal(GLenum target, GLuint id, int index, const Vector4& value);
    static GLuint UploadNV(const char* text);
    static void DeleteProgram(GLenum target, GLuint id);
    Display* glDisplay = nullptr;  // +6c, after PluginInstance's vbptr and factory
};
JET_LAYOUT32(sizeof(TextureCombinerOpenGLPlugin) == 0x7c);

class TextureCombinerOpenGLARB final : public TextureCombinerOpenGLPlugin {
public:
    ~TextureCombinerOpenGLARB() override;
    bool __cdecl Init() override;
    bool __cdecl Defines(const PString& name) const override;
    bool __cdecl LoadNativeFormat(const PString& name, const char* text) override;
    bool __cdecl AddInstruction(const Instruction* line) override;
    bool __cdecl CompileProgram() override;
    bool __cdecl Bind() const override;
    bool __cdecl End() const override;
    bool __cdecl SetConstantRegister(int index, const Vector4& v) override;
    bool __cdecl TrackConstant(int index, const AnsiString& name, const Vector4& v) override;
    // 0x7730: the bump environment is only programmable on the register-combiner backend.
    void __cdecl SetBumpEnvScale(int, float, bool) override {}
    void __cdecl SetBumpEnvBias(int, float, bool) override {}
    void __cdecl SetBumpEnvMatrix(int, const Vector4&, bool) override {}

private:
    bool Upload(const char* text);
    GLuint id = 0;
    float version = 0;
    AnsiString params, textures, arithmetic;
};
JET_LAYOUT32(sizeof(TextureCombinerOpenGLARB) == 0x90);

class TextureCombinerOpenGLNVfp final : public TextureCombinerOpenGLPlugin {
public:
    ~TextureCombinerOpenGLNVfp() override;
    bool __cdecl Init() override { return true; }
    bool __cdecl Defines(const PString& name) const override;
    bool __cdecl LoadNativeFormat(const PString& name, const char* text) override;
    void __cdecl SetBumpEnvScale(int, float, bool) override {}
    void __cdecl SetBumpEnvBias(int, float, bool) override {}
    void __cdecl SetBumpEnvMatrix(int, const Vector4&, bool) override {}
    bool __cdecl AddInstruction(const Instruction* line) override;
    bool __cdecl CompileProgram() override;
    bool __cdecl Bind() const override;
    bool __cdecl End() const override;
    bool __cdecl SetConstantRegister(int index, const Vector4& v) override;

private:
    struct ProgramId : ReferenceCount {
        explicit ProgramId(GLuint name) : id(name) {}
        ~ProgramId() override { DeleteProgram(GL::Combiner::nvTarget, id); }
        GLuint id;
        JET_HEAP_OBJECT
    };
    bool Upload(const char* text);
    ProgramId* program = nullptr;
    bool ps14 = false;
    bool defined[8]{};
};
JET_LAYOUT32(sizeof(TextureCombinerOpenGLNVfp) == 0x8c);

class TextureCombinerOpenGLATI final : public TextureCombinerOpenGLPlugin {
public:
    ~TextureCombinerOpenGLATI() override;
    bool __cdecl Init() override { return true; }
    bool __cdecl Defines(const PString& name) const override;
    bool __cdecl AddInstruction(const Instruction* line) override;
    bool __cdecl CompileProgram() override;
    bool __cdecl Bind() const override;
    void __cdecl SetBumpEnvScale(int, float, bool) override {}
    void __cdecl SetBumpEnvBias(int, float, bool) override {}
    void __cdecl SetBumpEnvMatrix(int, const Vector4&, bool) override {}
    bool __cdecl End() const override;

private:
    bool CompileLegacy();
    void Emit(const GL::Combiner::AtiOp& op);
    GLuint id = 0;
    bool recording = false, secondPhase = false, passed = false;
    bool written[6]{};
    bool ps14 = false;
    FastDynamicArray<Instruction*> textureOps, colorOps;
};
JET_LAYOUT32(sizeof(TextureCombinerOpenGLATI) == 0x94);

class TextureCombinerOpenGLNV final : public TextureCombinerOpenGLPlugin {
public:
    TextureCombinerOpenGLNV();
    ~TextureCombinerOpenGLNV() override;
    bool __cdecl Init() override { return true; }
    bool __cdecl Defines(const PString& name) const override;
    bool __cdecl LoadNativeFormat(const PString& name, const char* text) override;
    bool __cdecl AddInstruction(const Instruction* line) override;
    bool __cdecl CompileProgram() override;
    bool __cdecl Bind() const override;
    bool __cdecl End() const override;
    bool __cdecl SetConstantRegister(int index, const Vector4& v) override;
    void __cdecl SetBumpEnvScale(int stage, float scale, bool apply) override;
    void __cdecl SetBumpEnvBias(int stage, float bias, bool apply) override;
    void __cdecl SetBumpEnvMatrix(int stage, const Vector4& matrix, bool apply) override;

    struct Input { GLenum reg, mapping; int channel; };
    struct Stage { int index; Instruction* line; JET_HEAP_OBJECT };
    struct Binding { GLenum stage, slot; int index; JET_HEAP_OBJECT };
    virtual bool __cdecl Emit(Stage* stage);  // 20
    virtual void __cdecl Product(int stage, GLenum dst, bool rgb, bool alpha, int scale,
                                 Input a, Input b, Input c, Input d, bool mux);
    virtual void __cdecl Dot3(int stage, GLenum dst, int scale, Input a, Input b);
    virtual void __cdecl Dot4(int stage, GLenum dst, int scale, GLenum a, GLenum ma, GLenum b, GLenum mb);
    virtual void __cdecl DecodeMods(const ParseList<ModifierItem>* mods, bool& sat, int& scale);
    virtual void __cdecl DecodeInput(const RegisterItem* reg, GLenum& input, GLenum& mapping, int& channel, bool negate);
    virtual void __cdecl DecodeOutput(const RegisterItem* reg, GLenum& dst, bool& rgb, bool& alpha);
    virtual void __cdecl DecodeTexture(const RegisterItem* reg, int& index, GLenum& mapping);
    virtual void __cdecl EmitTexture(Stage* stage);  // 28

private:
    GLuint id = 0;
    int lastStage = -1, emittedStage = -1, nextTexture = 0, lastTexture = 0, eyeConstant = -1;
    bool textureShader = false, satRgb[2]{}, satAlpha[2]{};
    Vector4* literals = nullptr;
    FastDynamicArray<Binding*> fixed, tracked;
    FastDynamicArray<Stage*> stages;
    bool native = false;
};
JET_LAYOUT32(sizeof(TextureCombinerOpenGLNV) == 0xb0);
}  // namespace Jet
