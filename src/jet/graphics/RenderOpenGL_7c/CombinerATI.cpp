// ATI_fragment_shader, 61388 RVAs 0x12480..0x15c1f.
#include "CombinerInternal.h"

namespace Jet {
using namespace GL::Combiner;
namespace {
constexpr GLuint reg0 = 0x8921, con0 = 0x8941, tex0 = 0x84c0, str = 0x8976;
constexpr GLenum operators[] = {
    0x8963, 0, 0x896b, 0x896a, 0x8966, 0x8967, 0x8969, 0x8968, 0x8961, 0x8964, 0x8965
};
constexpr GLuint modifiers[] = {
    0, 1, 2, 4, 8, 16, 32, 0, 0, 64, 2, 4, 8, 1, 9, 1, 2, 4, 0, 3, 5, 1, 6, 2, 4, 7, 3, 6, 5
};

// The extension has six entry points, one per output portion and source count.
struct FragmentShader {
    GLuint (APIENTRY* gen)(GLuint) = Proc<GLuint, GLuint>("glGenFragmentShadersATI");
    void (APIENTRY* remove)(GLuint) = Proc<void, GLuint>("glDeleteFragmentShaderATI");
    void (APIENTRY* bind)(GLuint) = Proc<void, GLuint>("glBindFragmentShaderATI");
    void (APIENTRY* begin)() = Proc<void>("glBeginFragmentShaderATI");
    void (APIENTRY* end)() = Proc<void>("glEndFragmentShaderATI");
    void (APIENTRY* set)(GLuint, const GLfloat*) = Proc<void, GLuint, const GLfloat*>("glSetFragmentShaderConstantATI");
    using U = GLuint;
    using Tex = void(APIENTRY*)(U, U, GLenum);
    using Alpha1 = void(APIENTRY*)(GLenum, U, U, U, U, U);
    using Alpha2 = void(APIENTRY*)(GLenum, U, U, U, U, U, U, U, U);
    using Alpha3 = void(APIENTRY*)(GLenum, U, U, U, U, U, U, U, U, U, U, U);
    using Color1 = void(APIENTRY*)(GLenum, U, U, U, U, U, U);
    using Color2 = void(APIENTRY*)(GLenum, U, U, U, U, U, U, U, U, U);
    using Color3 = void(APIENTRY*)(GLenum, U, U, U, U, U, U, U, U, U, U, U, U);
    Tex pass = reinterpret_cast<Tex>(wglGetProcAddress("glPassTexCoordATI"));
    Tex sample = reinterpret_cast<Tex>(wglGetProcAddress("glSampleMapATI"));
    Alpha1 alpha1 = reinterpret_cast<Alpha1>(wglGetProcAddress("glAlphaFragmentOp1ATI"));
    Alpha2 alpha2 = reinterpret_cast<Alpha2>(wglGetProcAddress("glAlphaFragmentOp2ATI"));
    Alpha3 alpha3 = reinterpret_cast<Alpha3>(wglGetProcAddress("glAlphaFragmentOp3ATI"));
    Color1 color1 = reinterpret_cast<Color1>(wglGetProcAddress("glColorFragmentOp1ATI"));
    Color2 color2 = reinterpret_cast<Color2>(wglGetProcAddress("glColorFragmentOp2ATI"));
    Color3 color3 = reinterpret_cast<Color3>(wglGetProcAddress("glColorFragmentOp3ATI"));
};
const FragmentShader& ATI()
{
    static const FragmentShader api;
    return api;
}

GLuint Register(const Reg& r)
{
    switch (r.type) {
    case C: return con0 + r.index;
    case R: return reg0 + r.index;
    case V: return r.index ? 0x896d : 0x8577;
    case T: return tex0 + r.index;
    default: return 0;
    }
}

GLuint ModifierBits(const Mods* mods)
{
    GLuint bits = 0;
    for (auto* m = mods ? mods->head : nullptr; m; m = m->next)
        if (static_cast<unsigned>(m->type) <= Rba) bits |= modifiers[m->type];
    return bits;
}

AtiInput DecodeInput(const Reg& r)
{
    AtiInput input{Register(r), 0, ModifierBits(r.mods1)};
    for (auto* m = r.mods2 ? r.mods2->head : nullptr; m; m = m->next) {
        if (m->type >= Red && m->type <= Alpha) input.replicate = GL_RED + (m->type - Red);
        else if (static_cast<unsigned>(m->type) <= Rba) input.mods |= modifiers[m->type];
    }
    return input;
}

GLuint Swizzle(const Reg& r)
{
    return str + Has(r.mods2, Rga) + 2 * (Has(r.mods2, Dz) || Has(r.mods2, Dw));
}

void Clear(FastDynamicArray<Line*>& lines)
{
    for (auto it = lines.First(); it != lines.End(); ++it) delete *it;
    lines.RemoveAll();
}
}  // namespace

GL::Combiner::AtiOp GL::Combiner::TranslateATI(const Line& line)
{
    AtiOp result{};
    result.op = line.opcode;
    if (line.opcode == Phase) return result;
    const auto& dst = *line.operands->head;
    result.dst = Register(dst);
    result.mods = ModifierBits(line.mods);
    for (auto* m = dst.mods2 ? dst.mods2->head : nullptr; m; m = m->next) {
        if (m->type < Red || m->type > Rba) continue;
        if (m->type != Rgb) result.mask |= modifiers[m->type];
        if (m->type != Alpha) result.color = true;
        if (m->type == Alpha || m->type == Ra || m->type == Ga || m->type == Ba || m->type >= Rga)
            result.alpha = true;
    }
    if (!result.color && !result.alpha) result.color = result.alpha = true;
    int i = 0;
    for (auto* r = dst.next; r; r = r->next) result.input[i++] = DecodeInput(*r);
    if (line.opcode == TexLd || line.opcode == TexCrd) result.mods = Swizzle(*dst.next);
    return result;
}

TextureCombinerOpenGLATI::~TextureCombinerOpenGLATI()
{
    Clear(textureOps);
    Clear(colorOps);
    if (recording) ATI().end();
    if (id) ATI().remove(id);
}

bool __cdecl TextureCombinerOpenGLATI::Defines(const PString& name) const { return name == PString("OpenGLATI"); }

bool __cdecl TextureCombinerOpenGLATI::AddInstruction(const Instruction* line)
{
    if (!Valid(*line)) return false;
    if (!recording) {
        if (!GL::IsSupported("GL_ATI_fragment_shader")) return false;
        const auto& api = ATI();
        if (!api.gen || !api.remove || !api.bind || !api.begin || !api.end || !api.set || !api.sample || !api.pass ||
            !api.color1 || !api.color2 || !api.color3 || !api.alpha1 || !api.alpha2 || !api.alpha3) return false;
        if (id) api.remove(id);
        glGetError();
        id = api.gen(1);
        if (!id) return false;
        api.bind(id);
        api.begin();
        recording = true;
        secondPhase = passed = false;
        for (auto& b : written) b = false;
    }
    const int op = line->opcode;
    if (op == Ps) ps14 = line->value == 1.4f;
    else if (op == Def) {
        const Vector4 v = Literal(*line);
        ATI().set(con0 + line->operands->head->index, &v.x);
    } else {
        if (op == Bem || op == TexBem || op == TexBemL || op == TexDepth || op == TexKill ||
            op == TexM3x2Depth || op == TexM3x3VSpec) return false;
        if (ps14) Emit(TranslateATI(*line));
        else if (op != Phase && op != TexCrd && op != TexLd) {
            // Parser records are destroyed after CompileProgram and must not be modified in place.
            (op >= Tex ? textureOps : colorOps).Add(new Instruction(line));
        }
    }
    return true;
}

void TextureCombinerOpenGLATI::Emit(const AtiOp& instruction)
{
    const auto& api = ATI();
    const auto& [op, dst, mask, mods, color, alpha, args] = instruction;
    const auto& [a, b, c] = args;
    if (op == TexCrd || op == TexLd) {
        (op == TexLd ? api.sample : api.pass)(dst, a.reg, mods);
        if (secondPhase && dst - reg0 < 6) written[dst - reg0] = true;
        return;
    }
    if (secondPhase && !passed) {
        for (GLuint i = 0; i < 6; ++i)
            if (!written[i]) {
                api.pass(reg0 + i, reg0 + i, str);
                written[i] = true;
            }
        passed = true;
    }
    if (op == Phase) {
        secondPhase = true;
        return;
    }
    if (op < Add || op > Sub) return;
    const GLenum fn = operators[op - Add];
    switch (arity[op]) {
    case 2:
        if (color) api.color1(fn, dst, mask, mods, a.reg, a.replicate, a.mods);
        if (alpha) api.alpha1(fn, dst, mods, a.reg, a.replicate, a.mods);
        break;
    case 3:
        if (color) api.color2(fn, dst, mask, mods, a.reg, a.replicate, a.mods, b.reg, b.replicate, b.mods);
        if (alpha) {
            const bool dot = color && op == Dp3;
            api.alpha2(fn, dst, mods, a.reg, dot ? GL_RED : a.replicate, a.mods,
                       b.reg, dot ? GL_RED : b.replicate, b.mods);
        }
        break;
    case 4:
        if (color) api.color3(fn, dst, mask, mods, a.reg, a.replicate, a.mods, b.reg, b.replicate, b.mods,
                              c.reg, c.replicate, c.mods);
        if (alpha) api.alpha3(fn, dst, mods, a.reg, a.replicate, a.mods, b.reg, b.replicate, b.mods,
                              c.reg, c.replicate, c.mods);
        break;
    }
}

// PS 1.1..1.3: texture temporaries occupy r0..r3, arithmetic temporaries r4..r5.
// A dependent read needs a first coordinate pass and a phase boundary (0x12e70).
bool TextureCombinerOpenGLATI::CompileLegacy()
{
    bool dependent = false;
    for (auto it = textureOps.First(); it != textureOps.End(); ++it) {
        const auto op = (*it)->opcode;
        if (op != Tex && op != TexCoord && op != TexM3x2Pad && op != TexM3x3Pad) dependent = true;
    }
    const auto coordinates = [&](bool first) {
        for (auto it = textureOps.First(); it != textureOps.End(); ++it) {
            const auto& line = **it;
            const auto& dst = *line.operands->head;
            const GLuint reg = reg0 + dst.index;
            if (line.opcode == Tex || line.opcode == TexCoord)
                Emit({line.opcode == Tex ? TexLd : TexCrd, reg, 0, Swizzle(dst), false, false, {{tex0 + dst.index}}});
            else if (first) {
                if (line.opcode < TexReg2Ar || line.opcode > TexReg2Rgb)
                    Emit({TexCrd, reg, 0, Swizzle(dst), false, false, {{tex0 + dst.index}}});
            } else if (line.opcode == TexDp3Tex || (line.opcode >= TexReg2Ar && line.opcode <= TexReg2Rgb) ||
                       line.opcode == TexM3x2Tex || line.opcode == TexM3x3Tex || line.opcode == TexM3x3Spec)
                Emit({TexLd, reg, 0, str, false, false, {{reg}}});
        }
    };
    if (dependent) {
        coordinates(true);
        for (auto it = textureOps.First(); it != textureOps.End(); ++it) {
            const auto& line = **it;
            const auto op = line.opcode;
            if (op == Tex || op == TexCoord || op == TexM3x2Pad || op == TexM3x3Pad) continue;
            const auto& dst = *line.operands->head;
            const GLuint reg = reg0 + dst.index;
            auto src = DecodeInput(*dst.next);
            src.reg = reg0 + dst.next->index;
            if (op >= TexReg2Ar && op <= TexReg2Rgb) {
                if (op == TexReg2Rgb) Emit({Mov, reg, 0, 0, true, false, {src}});
                else {
                    src.replicate = op == TexReg2Ar ? GL_ALPHA : GL_GREEN;
                    Emit({Mov, reg, 1, 0, true, false, {src}});
                    src.replicate = op == TexReg2Ar ? GL_RED : GL_BLUE;
                    Emit({Mov, reg, 6, 0, true, false, {src}});
                }
                continue;
            }
            Emit({Dp3, reg, 0, 0, true, true, {{reg}, src}});
            if (op == TexDp3 || op == TexDp3Tex) continue;
            if (op != TexM3x2Tex) Emit({Dp3, reg, 2, 0, true, false, {{reg - 1}, src}});
            Emit({Dp3, reg, 1, 0, true, false, {{reg - (op == TexM3x2Tex ? 1u : 2u)}, src}});
            if (op == TexM3x3Spec) {
                const auto eye = DecodeInput(*dst.next->next);
                Emit({Dp3, reg - 2, 0, 0, true, true, {{reg}, {reg}}});
                Emit({Mul, reg - 2, 0, 0, true, true, {{reg - 2}, eye}});
                Emit({Dp3, reg - 1, 0, 1, true, true, {{reg}, eye}});
                Emit({Mad, reg, 0, 0, true, true, {{reg}, {reg - 1}, {reg - 2, 0, 4}}});
            }
        }
        Emit({Phase});
    }
    coordinates(false);
    Reg* rgb = nullptr;
    Reg* alpha = nullptr;
    for (auto it = colorOps.First(); it != colorOps.End(); ++it) {
        auto* dst = (*it)->operands->head;
        if (dst->type == R && !dst->index) {
            if (!dst->mods2 || Has(dst->mods2, Rgb)) rgb = dst;
            if (!dst->mods2 || Has(dst->mods2, Alpha)) alpha = dst;
        }
        for (auto* r = dst; r; r = r->next) {
            if (r->type == R) r->index += 4;
            else if (r->type == T) r->type = static_cast<RegType>(R);
        }
    }
    // Only the last writers of the two output portions target hardware r0.
    if (rgb) rgb->index = 0;
    if (alpha) alpha->index = 0;
    for (auto it = colorOps.First(); it != colorOps.End(); ++it) Emit(TranslateATI(**it));
    Clear(textureOps);
    Clear(colorOps);
    return true;
}

bool __cdecl TextureCombinerOpenGLATI::CompileProgram()
{
    if (!recording) return false;
    const bool ok = ps14 || CompileLegacy();
    ATI().end();
    recording = false;
    if (!ok) {
        ATI().remove(id);
        id = 0;
    }
    return ok;
}

bool __cdecl TextureCombinerOpenGLATI::Bind() const
{
    if (!id || recording) return false;
    for (unsigned i = 0; i < constants.count; ++i)
        ATI().set(con0 + constants.data[i]->index, &constants.data[i]->value.x);
    ATI().bind(id);
    glEnable(atiTarget);
    return true;
}

bool __cdecl TextureCombinerOpenGLATI::End() const
{
    glDisable(atiTarget);
    return true;
}
}  // namespace Jet
