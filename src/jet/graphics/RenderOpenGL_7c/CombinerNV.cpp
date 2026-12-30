// NV_register_combiners2 and NV_texture_shader, 61388 RVAs 0x15c50..0x17eef.
#include "CombinerInternal.h"

#include <initializer_list>

namespace Jet {
using namespace GL::Combiner;
namespace {
constexpr GLenum combiner0 = 0x8550, constant0 = 0x852a, texture0 = 0x84c0;
constexpr GLenum shader = 0x86de, combiners = 0x8522, discard = 0x8530, spare0 = 0x852e;
constexpr GLenum identity = 0x8536, inverse = 0x8537, expand = 0x8538, signedIdentity = 0x853c;
constexpr GLenum scales[] = {0, 0x853e, 0x853f, 0, 0x8540};
using Input = TextureCombinerOpenGLNV::Input;
constexpr Input one{0, inverse, 0}, zero{0, identity, 0};

// All WGL procedures used to record the list must be present before glNewList.
struct RegisterCombiners {
    void (APIENTRY* parameter)(GLenum, GLint) = Proc<void, GLenum, GLint>("glCombinerParameteriNV");
    using InputProc = void(APIENTRY*)(GLenum, GLenum, GLenum, GLenum, GLenum, GLenum);
    using OutputProc = void(APIENTRY*)(GLenum, GLenum, GLenum, GLenum, GLenum, GLenum, GLenum, GLboolean, GLboolean, GLboolean);
    using FinalProc = void(APIENTRY*)(GLenum, GLenum, GLenum, GLenum);
    using ConstantProc = void(APIENTRY*)(GLenum, GLenum, const GLfloat*);
    InputProc input = reinterpret_cast<InputProc>(wglGetProcAddress("glCombinerInputNV"));
    OutputProc output = reinterpret_cast<OutputProc>(wglGetProcAddress("glCombinerOutputNV"));
    FinalProc finalInput = reinterpret_cast<FinalProc>(wglGetProcAddress("glFinalCombinerInputNV"));
    ConstantProc constant = reinterpret_cast<ConstantProc>(wglGetProcAddress("glCombinerStageParameterfvNV"));
};
const RegisterCombiners& NV()
{
    static const RegisterCombiners api;
    return api;
}

GLenum Register(const Reg& reg)
{
    const unsigned i = reg.index;
    switch (reg.type) {
    case C: return i < 2 ? constant0 + i : 0;
    case R: return i < 2 ? spare0 + i : 0;
    case V: return i < 2 ? 0x852c + i : i == 2 ? GL_FOG : 0;
    case T: return i < 8 ? texture0 + i : 0;
    default: return 0;
    }
}

void Inputs(GLenum stage, GLenum portion, const Input* args, int count)
{
    for (int i = 0; i < count; ++i) {
        const auto& a = args[i];
        const GLenum channel = portion == GL_RGB ? (a.channel == 2 ? GL_ALPHA : GL_RGB) :
                                                   (a.channel == 1 ? GL_BLUE : GL_ALPHA);
        NV().input(stage, portion, 0x8523 + i, a.reg, a.mapping, channel);
    }
}
}  // namespace

TextureCombinerOpenGLNV::TextureCombinerOpenGLNV()
{
    // The parser indexes literals by Jet register, not by the number of GPU stages.
    literals = static_cast<Vector4*>(Alloc::New(sizeof(Vector4) * 16));
    for (int i = 0; i < 16; ++i) literals[i] = {};
}

TextureCombinerOpenGLNV::~TextureCombinerOpenGLNV()
{
    if (glDisplay && Context() && Current() == this) End();
    if (native) DeleteProgram(nvTarget, id);
    else if (id) glDeleteLists(id, 1);
    for (auto i = stages.First(); i != stages.End(); ++i) {
        delete (*i)->line;
        delete *i;
    }
    for (auto i = fixed.First(); i != fixed.End(); ++i) delete *i;
    for (auto i = tracked.First(); i != tracked.End(); ++i) delete *i;
    Alloc::Delete(literals);
}

bool __cdecl TextureCombinerOpenGLNV::Defines(const PString& name) const { return name == PString("OpenGLNV"); }

bool __cdecl TextureCombinerOpenGLNV::LoadNativeFormat(const PString& name, const char* text)
{
    if (!GL::IsSupported("GL_NV_fragment_program")) return false;
    const GLuint result = UploadNV(NativeText(name, text));
    if (!result) return false;
    if (glDisplay && Current() == this) End();
    if (native) DeleteProgram(nvTarget, id);
    else if (id) glDeleteLists(id, 1);
    id = result;
    native = true;
    return true;
}

bool __cdecl TextureCombinerOpenGLNV::AddInstruction(const Instruction* line)
{
    if (!Valid(*line)) return false;
    const int op = line->opcode;
    if (op == Ps) return true;
    if (op == Phase) return false;
    for (auto* reg = line->operands->head; reg; reg = reg->next)
        if ((reg->type == C && static_cast<unsigned>(reg->index) >= 16) ||
            (reg->type != C && !Register(*reg))) return false;
    if (op == Def) {
        const unsigned index = line->operands->head->index;
        if (index >= 16) return false;
        literals[index] = Literal(*line);
        return true;
    }
    const bool texture = op >= Tex;
    if (texture && op != Tex) textureShader = true;
    if (!texture && !line->flag) ++lastStage;
    auto* copy = new Instruction(line);
    if (!texture) {
        // Two constant inputs per stage, shared by co-issued RGB and alpha operations.
        const GLenum stage = combiner0 + lastStage;
        for (auto* r = copy->operands->head; r; r = r->next) {
            if (r->type != C) continue;
            int existing = -1, used = 0;
            for (auto* list : {&tracked, &fixed}) {
                for (auto it = list->First(); it != list->End(); ++it) {
                    const auto& binding = **it;
                    if (binding.stage != stage) continue;
                    if (binding.index == r->index) existing = binding.slot - constant0;
                    ++used;
                }
            }
            if (existing < 0) {
                existing = used;
                auto& bindings = constantTable[r->index] ? tracked : fixed;
                bindings.Add(new Binding{stage, constant0 + used, r->index});
            }
            r->index = existing;
        }
    }
    stages.Add(new Stage{lastStage, copy});
    if (op == Dp4) ++lastStage;
    return true;
}

void __cdecl TextureCombinerOpenGLNV::DecodeMods(const ParseList<ModifierItem>* mods, bool& sat, int& scale)
{
    scale = 0;
    sat = false;
    for (auto* m = mods ? mods->head : nullptr; m; m = m->next) {
        if (m->type == X2 || m->type == X4 || m->type == D2) scale = m->type;
        if (m->type == Sat) sat = true;
    }
}

void __cdecl TextureCombinerOpenGLNV::DecodeOutput(const Reg* r, GLenum& dst, bool& rgb, bool& alpha)
{
    dst = Register(*r);
    rgb = !Has(r->mods2, Alpha);
    alpha = !Has(r->mods2, Rgb);
}

void __cdecl TextureCombinerOpenGLNV::DecodeInput(const Reg* r, GLenum& input, GLenum& mapping, int& channel, bool negate)
{
    input = Register(*r);
    channel = 0;
    for (auto* m = r->mods2 ? r->mods2->head : nullptr; m; m = m->next) {
        if (m->type == Blue) channel = 1;
        if (m->type == Alpha) channel = 2;
    }
    const bool negative = negate != Has(r->mods1, Negate);
    const bool clamped = r->type == R && static_cast<unsigned>(r->index) < 2 &&
        ((channel != 2 && satRgb[r->index]) || (channel != 1 && satAlpha[r->index]));
    if (Has(r->mods1, Complement)) mapping = inverse;
    else if (Has(r->mods2, Expand)) mapping = expand + negative;
    else if (Has(r->mods2, Bias)) mapping = 0x853a + negative;
    else mapping = clamped && !negative ? identity : signedIdentity + negative;
}

void __cdecl TextureCombinerOpenGLNV::DecodeTexture(const Reg* r, int& index, GLenum& mapping)
{
    index = r->index;
    mapping = Has(r->mods2, Expand) ? expand : identity;
}

void __cdecl TextureCombinerOpenGLNV::Product(int stage, GLenum dst, bool rgb, bool alpha, int scale,
                                            Input a, Input b, Input c, Input d, bool mux)
{
    const Input args[] = {a, b, c, d};
    const auto emit = [&](GLenum portion) {
        Inputs(combiner0 + stage, portion, args, 4);
        NV().output(combiner0 + stage, portion, discard, discard, dst, scales[scale], 0, false, false, mux);
    };
    if (rgb) emit(GL_RGB);
    if (alpha) emit(GL_ALPHA);
}

void __cdecl TextureCombinerOpenGLNV::Dot3(int stage, GLenum dst, int scale, Input a, Input b)
{
    const Input args[] = {a, b};
    Inputs(combiner0 + stage, GL_RGB, args, 2);
    NV().output(combiner0 + stage, GL_RGB, dst, discard, discard, scales[scale], 0, true, false, false);
}

void __cdecl TextureCombinerOpenGLNV::Dot4(int stage, GLenum dst, int scale, GLenum a, GLenum ma, GLenum b, GLenum mb)
{
    // Separate xyz and w products, then broadcast their sum in the following stage.
    Dot3(stage, dst, 0, {a, ma, 0}, {b, mb, 0});
    Product(stage, dst, false, true, 0, zero, zero, {a, ma, 0}, {b, mb, 0}, false);
    Product(stage + 1, dst, true, true, scale, {dst, signedIdentity, 1}, {0, inverse, 1},
            {dst, signedIdentity, 2}, {0, inverse, 2}, false);
}

bool __cdecl TextureCombinerOpenGLNV::Emit(Stage* stage)
{
    const auto& line = *stage->line;
    if (line.opcode >= Tex) {
        if (textureShader) EmitTexture(stage);
        return true;
    }
    const Reg* out = line.operands->head;
    bool sat, rgb, alpha;
    int scale;
    GLenum dst;
    DecodeMods(line.mods, sat, scale);
    DecodeOutput(out, dst, rgb, alpha);
    const int n = stage->index;
    if (n > emittedStage) {
        for (GLenum p : {GL_RGB, GL_ALPHA})
            NV().output(combiner0 + n, p, discard, discard, discard, 0, 0, false, false, false);
        emittedStage = n;
    }
    Input args[3]{};
    int i = 0;
    for (auto* r = out->next; r; r = r->next, ++i) {
        auto& a = args[i];
        DecodeInput(r, a.reg, a.mapping, a.channel, line.opcode == Sub && i == 1);
    }
    const auto& a = args[0];
    const auto& b = args[1];
    const auto& c = args[2];
    switch (line.opcode) {
    case Add: case Sub: Product(n, dst, rgb, alpha, scale, one, a, one, b, false); break;
    case Cnd: Product(n, dst, rgb, alpha, scale, one, c, one, b, true); break;
    case Dp3: Dot3(n, dst, scale, a, b); break;
    case Dp4: Dot4(n, dst, scale, a.reg, a.mapping, b.reg, b.mapping); break;
    case Lrp: Product(n, dst, rgb, alpha, scale, {a.reg, signedIdentity, a.channel}, b,
                      {a.reg, inverse, a.channel}, c, false); break;
    case Mad: Product(n, dst, rgb, alpha, scale, one, c, a, b, false); break;
    case Mov: Product(n, dst, rgb, alpha, scale, one, a, zero, zero, false); break;
    case Mul: Product(n, dst, rgb, alpha, scale, zero, zero, a, b, false); break;
    }
    if (out->type == R && static_cast<unsigned>(out->index) < 2) {
        if (rgb) satRgb[out->index] = sat;
        if (alpha) satAlpha[out->index] = sat;
    }
    return true;
}

void __cdecl TextureCombinerOpenGLNV::EmitTexture(Stage* stage)
{
    const auto& line = *stage->line;
    const Reg* src = line.operands->head->next;
    lastTexture = nextTexture++;
    GL::ext.ActiveTexture(texture0 + lastTexture);
    constexpr GLenum targets[] = {GL_TEXTURE_2D, GL_TEXTURE_1D, GL_TEXTURE_2D, 0x806f, 0x84f5, 0x8513};
    const bool rect = line.address == 4;
    GLenum operation;
    switch (line.opcode) {
    case Tex: operation = targets[line.address]; break;
    case TexBem: operation = rect ? 0x864c : 0x86e8; break;
    case TexBemL: operation = rect ? 0x864d : 0x86e2; break;
    case TexCoord: operation = 0x86e6; break;
    case TexKill: operation = 0x86e7; break;
    case TexDp3: operation = 0x885b; break;
    case TexDp3Tex: operation = 0x885c; break;
    case TexReg2Ar: operation = 0x86e9; break;
    case TexReg2Gb: operation = 0x86ea; break;
    case TexReg2Rgb: operation = !line.address || line.address == 5 ? 0x885a : 0x8859; break;
    case TexM3x2Depth: operation = 0x86ed; break;
    case TexM3x2Pad: case TexM3x3Pad: operation = 0x86ec; break;
    case TexM3x2Tex: operation = 0x86ee; break;
    case TexM3x3Tex: operation = 0x86f0; break;
    case TexM3x3Spec: operation = 0x86f3; break;
    case TexM3x3VSpec: operation = 0x86f2; break;
    default: return;
    }
    int previous;
    if (src) {
        GLenum mapping;
        DecodeTexture(src, previous, mapping);
        glTexEnvi(shader, 0x86d9, mapping);
    }
    glTexEnvi(shader, 0x86df, operation);
    if (src) glTexEnvi(shader, 0x86e4, texture0 + previous);
    if (line.opcode == TexM3x3Spec) {
        const int index = src->next->index;
        if (constantTable[index]) eyeConstant = index;
        else glTexEnvfv(shader, 0x86e5, &literals[index].x);
    }
}

bool __cdecl TextureCombinerOpenGLNV::CompileProgram()
{
    if (!GL::IsSupported("GL_NV_register_combiners2") ||
        (textureShader && (!GL::IsSupported("GL_NV_texture_shader") || !GL::ext.ActiveTexture))) return false;
    const auto& api = NV();
    if (!api.input || !api.output || !api.constant || !api.parameter || !api.finalInput) return false;
    GLint limit = 0;
    glGetIntegerv(0x854d, &limit);
    if (lastStage < 0 || lastStage >= limit) return false;
    if (native) DeleteProgram(nvTarget, id);
    else if (id) glDeleteLists(id, 1);
    native = false;
    id = glGenLists(1);
    if (!id) return false;
    emittedStage = eyeConstant = -1;
    nextTexture = 0;
    satRgb[0] = satRgb[1] = satAlpha[0] = satAlpha[1] = false;
    glNewList(id, GL_COMPILE);
    api.parameter(0x854e, lastStage + 1);
    glEnable(0x8535);
    api.parameter(0x854f, 0);
    for (auto it = fixed.First(); it != fixed.End(); ++it) {
        const auto& b = **it;
        api.constant(b.stage, b.slot, &literals[b.index].x);
    }
    for (auto it = stages.First(); it != stages.End(); ++it) Emit(*it);
    // Final RGB interpolates spare0 against fog; alpha comes from spare0.
    api.finalInput(0x8523, GL_FOG, identity, GL_ALPHA);
    api.finalInput(0x8524, spare0, identity, GL_RGB);
    api.finalInput(0x8525, GL_FOG, identity, GL_RGB);
    for (GLenum i = 0x8526; i <= 0x8528; ++i) api.finalInput(i, 0, identity, GL_RGB);
    api.finalInput(0x8529, spare0, identity, GL_ALPHA);
    glEnable(combiners);
    if (textureShader) glEnable(shader);
    glEndList();
    return true;
}

bool __cdecl TextureCombinerOpenGLNV::Bind() const
{
    if (native) {
        if (!BindProgram(nvTarget, id)) return false;
        glEnable(nvTarget);
        return true;
    }
    if (!id || !glDisplay) return false;
    Current() = this;
    for (auto it = tracked.First(); it != tracked.End(); ++it) {
        const auto& b = **it;
        NV().constant(b.stage, b.slot, &constantTable[b.index]->value.x);
    }
    if (eyeConstant >= 0) glTexEnvfv(shader, 0x86e5, &constantTable[eyeConstant]->value.x);
    glCallList(id);
    if (textureShader) {
        auto& unit = GL::Field<int>(Context(), 0x2b0);
        if (bumpChanged) {
            for (unsigned i = 0; i < bumpEnv.count; ++i) {
                const auto& env = *bumpEnv.data[i];
                unit = env.stage;
                glTexEnvf(shader, 0x86e2, env.scale);
                glTexEnvf(shader, 0x86e3, env.bias);
            }
            for (unsigned i = 0; i < bumpMatrices.count; ++i) {
                const auto& item = *bumpMatrices.data[i];
                unit = item.stage;
                glTexEnvfv(shader, 0x86e1, &item.matrix.x);
            }
        }
        unit = lastTexture;
    }
    return true;
}

bool __cdecl TextureCombinerOpenGLNV::End() const
{
    glDisable(native ? nvTarget : combiners);
    if (!native && textureShader) glDisable(shader);
    Current() = nullptr;
    return true;
}

bool __cdecl TextureCombinerOpenGLNV::SetConstantRegister(int index, const Vector4& v)
{
    if (native) return SetLocal(nvTarget, id, index, v);
    if (!TextureCombiner::SetConstantRegister(index, v)) return false;
    if (glDisplay && Current() == this) {
        for (auto it = tracked.First(); it != tracked.End(); ++it) {
            const auto& b = **it;
            if (b.index == index) {
                NV().constant(b.stage, b.slot, &v.x);
                break;
            }
        }
    }
    return true;
}

void __cdecl TextureCombinerOpenGLNV::SetBumpEnvScale(int stage, float scale, bool apply)
{
    TextureCombiner::SetBumpEnvScale(stage, scale, apply);
    GL::Field<int>(Context(), 0x2b0) = stage;
    glTexEnvf(shader, 0x86e2, scale);
}
void __cdecl TextureCombinerOpenGLNV::SetBumpEnvBias(int stage, float bias, bool apply)
{
    TextureCombiner::SetBumpEnvBias(stage, bias, apply);
    GL::Field<int>(Context(), 0x2b0) = stage;
    glTexEnvf(shader, 0x86e3, bias);
}
void __cdecl TextureCombinerOpenGLNV::SetBumpEnvMatrix(int stage, const Vector4& matrix, bool apply)
{
    TextureCombiner::SetBumpEnvMatrix(stage, matrix, apply);
    GL::Field<int>(Context(), 0x2b0) = stage;
    glTexEnvfv(shader, 0x86e1, &matrix.x);
}
}  // namespace Jet
