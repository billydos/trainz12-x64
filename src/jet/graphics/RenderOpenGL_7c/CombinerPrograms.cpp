// RenderOpenGL_7c: text backends for Jet's pixel-program parser (0x10140..0x12099, 0x18090..0x18c0f).
#include "CombinerInternal.h"

#include <cstring>

namespace Jet {
using namespace GL::Combiner;
namespace {
constexpr const char* operations[] = {
    "ADD", "BEM", "CMP", "CND", "DP3", "DP4", "LRP", "MAD", "MOV", "MUL", "SUB"
};
constexpr const char* components[] = {
    ".r", ".g", ".b", ".a", ".rg", ".rb", ".ra", ".gb", ".ga", ".ba", ".rgb", ".rga", ".gba", ".rba"
};
constexpr const char* nvComponents[] = {
    ".x", ".y", ".z", ".w", ".xy", ".xz", ".xw", ".yz", ".yw", ".zw", ".xyz", ".xyw", ".yzw", ".xzw"
};

const char* Mask(const Reg& reg)
{
    for (auto* m = reg.mods2 ? reg.mods2->head : nullptr; m; m = m->next)
        if (m->type >= Red && m->type <= Rba) return components[m->type - Red];
    return "";
}

const char* Scale(const Line& line)
{
    constexpr const char* factors[] = {"2.0", "4.0", "8.0", "0.5", "0.25", "0.125"};
    for (auto* m = line.mods ? line.mods->head : nullptr; m; m = m->next)
        if (m->type >= X2 && m->type <= D8) return factors[m->type - X2];
    return nullptr;
}

const char* Target(const Line& line)
{
    constexpr const char* targets[] = {"2D", "1D", "2D", "3D", "RECT", "CUBE"};
    if (!line.address && line.opcode >= TexM3x3Tex) return "CUBE";
    return targets[line.address];
}

AnsiString ArbReg(const Reg& reg)
{
    AnsiString name;
    switch (reg.type) {
    case C: name.Setf("const%d", reg.index); break;
    case R: name.Setf("reg%d", reg.index); break;
    case V: name = reg.index ? "fragment.color.secondary" : "fragment.color"; break;
    case T: name.Setf("tex%d", reg.index); break;
    }
    return name;
}

void ArbSource(AnsiString& code, AnsiString& value, const Reg& reg, int temp)
{
    const char* mask = Mask(reg);
    if (mask[0] && mask[2]) mask = "";  // ARB sources take a scalar or four components
    value = ArbReg(reg);
    value += mask;
    const char* transform = nullptr;
    if (Has(reg.mods1, Complement)) transform = "  ADD  tmp%d%s, 1, -%s;\n";
    else if (Has(reg.mods2, Bias)) transform = "  ADD  tmp%d%s, -0.5, %s;\n";
    else if (Has(reg.mods2, Twice)) transform = "  MUL  tmp%d%s, 2, %s;\n";
    else if (Has(reg.mods2, Expand)) transform = "  MAD  tmp%d%s, 2, %s, -1;\n";
    if (transform) {
        code.Addf(transform, temp, mask, static_cast<const char*>(value));
        value.Setf("tmp%d%s", temp, mask);
    }
    if (Has(reg.mods1, Negate)) value.Ins("-", 0);
}

void ArbArithmetic(AnsiString& code, const Line& line)
{
    const auto& dst = *line.operands->head;
    const auto name = ArbReg(dst);
    const char* reg = name;
    const char* mask = Mask(dst);
    const char* scale = Scale(line);
    const bool saturate = Has(line.mods, Sat);
    AnsiString args[3];
    int i = 0;
    for (auto* r = dst.next; r; r = r->next, ++i) ArbSource(code, args[i], *r, i);
    const char* a = args[0];
    const char* op = operations[line.opcode - Add];
    if (line.opcode == Cnd) {
        code.Addf("  ADD  tmp0, %s, -0.50001;\n", a);
        a = "tmp0";
        op = "CMP";
    }
    code.Addf("  %s%s  %s%s, %s", op, saturate && !scale ? "_SAT" : "", reg, mask, a);
    if (line.opcode == Cmp || line.opcode == Cnd)
        code.Addf(", %s, %s", static_cast<const char*>(args[2]), static_cast<const char*>(args[1]));
    else for (int j = 1; j < i; ++j) code.Addf(", %s", static_cast<const char*>(args[j]));
    code += ";\n";
    if (scale) code.Addf("  MUL%s  %s%s, %s, %s;\n", saturate ? "_SAT" : "", reg, mask, reg, scale);
}

bool ArbTexture(AnsiString& code, const Line& line)
{
    const int op = line.opcode;
    const auto& dst = *line.operands->head;
    const int n = dst.index;
    const char* target = Target(line);
    switch (op) {
    case Tex: code.Addf("  TXP  tex%d, fragment.texcoord[%d], texture[%d], %s;\n", n, n, n, target); return true;
    case TexCoord: code.Addf("  MOV_SAT tex%d, fragment.texcoord[%d];\n", n, n); return true;
    case TexKill: code.Addf("  KIL  fragment.texcoord[%d].xyzz;\n", n); return true;
    case TexM3x2Pad: case TexM3x3Pad: return true;  // folded into the last row
    case TexDp3: case TexDp3Tex: case TexReg2Ar: case TexReg2Gb: case TexReg2Rgb:
    case TexM3x2Depth: case TexM3x2Tex: case TexM3x3: case TexM3x3Tex: case TexM3x3Spec: case TexM3x3VSpec: break;
    default: return false;
    }
    const auto& src = *dst.next;
    AnsiString operand;
    if (Has(src.mods2, Expand)) {
        code.Addf("  MAD  tmp0, 2, tex%d, -1;\n", src.index);
        operand = "tmp0";
    } else operand.Setf("tex%d", src.index);
    const char* value = operand;
    if (op == TexDp3 || op == TexDp3Tex) {
        code.Addf("  DP3  tex%d, fragment.texcoord[%d], %s;\n", n, n, value);
        if (op == TexDp3Tex) code.Addf("  TEX  tex%d, tex%d.x, texture[%d], %s;\n", n, n, n, target);
    } else if (op >= TexReg2Ar && op <= TexReg2Rgb) {
        const char* swizzle = op == TexReg2Ar ? "arrr" : op == TexReg2Gb ? "gbbb" : "rgba";
        code.Addf("  TEX  tex%d, %s.%s, texture[%d], %s;\n", n, value, swizzle, n, target);
    } else if (op == TexM3x2Tex) {
        code.Addf("  DP3  tex%d, fragment.texcoord[%d], %s;\n", n, n - 1, value);
        code.Addf("  DP3  tex%d.y, fragment.texcoord[%d], %s;\n", n, n, value);
        code.Addf("  TEX  tex%d, tex%d.xyyy, texture[%d], %s;\n", n, n, n, target);
    } else if (op != TexM3x2Depth) {
        for (int i = 0; i < 3; ++i)
            code.Addf("  DP3  tex%d.%c, fragment.texcoord[%d], %s;\n", n, 'x' + i, n - 2 + i, value);
        if (op == TexM3x3Tex) code.Addf("  TEX  tex%d, tex%d, texture[%d], %s;\n", n, n, n, target);
        if (op == TexM3x3Spec || op == TexM3x3VSpec) {
            AnsiString eye("tmp0");
            if (op == TexM3x3Spec) eye.Setf("const%d", src.next->index);
            else for (int i = 0; i < 3; ++i)
                code.Addf("  MOV  tmp0.%c, fragment.texcoord[%d].w;\n", 'x' + i, n - 2 + i);
            code.Addf("  DP3  tmp1, tex%d, tex%d;\n", n, n);
            code.Addf("  MUL  tmp1, tmp1, %s;\n", static_cast<const char*>(eye));
            code.Addf("  DP3  tmp2, tex%d, %s;\n", n, static_cast<const char*>(eye));
            code += "  ADD  tmp2, tmp2, tmp2;\n";
            code.Addf("  MAD  tmp2, tmp2, tex%d, -tmp1;\n", n);
            code.Addf("  TEX  tex%d, tmp2, texture[%d], %s;\n", n, n, target);
        }
    }
    return true;
}

bool ArbTexture14(AnsiString& code, const Line& line)
{
    const auto& dst = *line.operands->head;
    const int n = dst.index;
    if (line.opcode == TexDepth) {
        code.Addf("  RCP  tmp0.x, reg%d.y;\n  MUL  result.depth,  reg%d.x, tmp0.x;\n", n, n);
    } else if (line.opcode == TexKill) {
        code.Addf(dst.type == R ? "  KILL reg%d.xyzz;\n" : "  KILL fragment.texcoord[%d].xyzz;\n", n);
    } else if (line.opcode == TexLd || line.opcode == TexCrd) {
        const auto& src = *dst.next;
        const bool load = line.opcode == TexLd;
        const bool dz = Has(src.mods2, Dz), dw = Has(src.mods2, Dw);
        const char* suffix = (Has(src.mods2, Rgb) || (load && dz)) ? ".xyzz" :
                             (Has(src.mods2, Rga) || (load && dw)) ? ".xyww" : "";
        AnsiString coord;
        coord.Setf(load && src.type == R ? "reg%d%s" : "fragment.texcoord[%d]%s", src.index, suffix);
        const char* value = coord;
        if (load) {
            code.Addf("  %s  reg%d%s, %s, texture[%d], %s;\n", dz || dw ? "TXP" : "TEX", n, Mask(dst), value, n,
                      Target(line));
        } else if (dz || dw) {
            code.Addf("  RCP  tmp0.x, fragment.texcoord[%d].%c;\n", src.index, dz ? 'z' : 'w');
            code.Addf("  MUL  reg%d%s,  %s, tmp0.x;\n", n, Mask(dst), value);
        } else code.Addf("  MOV  reg%d%s, %s;\n", n, Mask(dst), value);
    } else return false;
    return true;
}
}  // namespace

TextureCombinerOpenGLARB::~TextureCombinerOpenGLARB()
{
    if (glDisplay && Context() && Current() == this) End();
    DeleteProgram(arbTarget, id);
}

bool __cdecl TextureCombinerOpenGLARB::Init()
{
    // The factory can be queried on any driver. Upload requires the extension.
    if (!GL::IsSupported("GL_ARB_fragment_program")) return true;
    static const auto get = Proc<void, GLenum, GLenum, GLint*>("glGetProgramivARB");
    if (!get) return false;
    static GLint limits[16];
    static bool queried = false;
    if (!queried) {
        constexpr GLenum names[] = {0x88b4, 0x88b5, 0x88a7, 0x88a3, 0x88ab, 0x88af, 0x880e, 0x880f,
                                    0x8810, 0x88a5, 0x88a1, 0x88a9, 0x88ad, 0x880b, 0x880c, 0x880d};
        for (int i = 0; i < 16; ++i) get(arbTarget, names[i], limits + i);
        queried = true;
    }
    return true;
}

bool __cdecl TextureCombinerOpenGLARB::Defines(const PString& name) const
{
    return name == PString("OpenGLARB") || name == PString("OpenGL");
}

bool __cdecl TextureCombinerOpenGLARB::TrackConstant(int index, const AnsiString& name, const Vector4& v)
{
    if (!TextureCombiner::TrackConstant(index, name, v)) return false;
    params.Addf("  PARAM const%d = program.local[%d];\n", index, index);
    return true;
}

bool __cdecl TextureCombinerOpenGLARB::AddInstruction(const Instruction* line)
{
    if (!Valid(*line)) return false;
    const auto op = line->opcode;
    if (op == Def) {
        const auto v = Literal(*line);
        params.Addf("  PARAM const%d = { %g, %g, %g, %g };\n", line->operands->head->index, v.x, v.y, v.z, v.w);
    } else if (!version) {
        if (op == Ps) version = line->value;
    } else if (op >= Add && op <= Sub && op != Bem) {
        ArbArithmetic(version < 1.4f ? arithmetic : textures, *line);
    } else if (version < 1.4f) return ArbTexture(textures, *line);
    else if (op != Phase) return ArbTexture14(textures, *line);
    return true;
}

bool __cdecl TextureCombinerOpenGLARB::CompileProgram()
{
    source = "!!ARBfp1.0\nOPTION ARB_precision_hint_fastest;\nOPTION ARB_fog_exp2;\n";
    source += version < 1.4f ? "TEMP  reg0,reg1;\nTEMP  tex0,tex1,tex2,tex3;\n" :
                               "TEMP  reg0,reg1,reg2,reg3,reg4,reg5;\n";
    source += "TEMP  tmp0,tmp1,tmp2;\n";
    source += params;
    source += textures;
    source += arithmetic;
    source += "MOV result.color, reg0;\nEND";
    params = "";
    textures = "";
    arithmetic = "";
    return Upload(source);
}

bool __cdecl TextureCombinerOpenGLARB::LoadNativeFormat(const PString& name, const char* text)
{
    return Upload(NativeText(name, text));
}

bool TextureCombinerOpenGLARB::Upload(const char* text)
{
    if (!text || !glDisplay || !GL::IsSupported("GL_ARB_fragment_program")) return false;
    static const auto gen = Proc<void, GLsizei, GLuint*>("glGenProgramsARB");
    static const auto bind = Proc<void, GLenum, GLuint>("glBindProgramARB");
    static const auto load = Proc<void, GLenum, GLenum, GLsizei, const void*>("glProgramStringARB");
    static const auto set = Proc<void, GLenum, GLuint, const GLfloat*>("glProgramLocalParameter4fvARB");
    static const auto get = Proc<void, GLenum, GLenum, GLint*>("glGetProgramivARB");
    if (!gen || !bind || !load || !set || !get) return false;
    glGetError();
    if (Current()) Current()->End();
    DeleteProgram(arbTarget, id);
    gen(1, &id);
    bind(arbTarget, id);
    load(arbTarget, 0x8875, static_cast<GLsizei>(std::strlen(text)), text);
    GLint position = -1;
    glGetIntegerv(0x864b, &position);
    if (!id || position >= 0) {
        DeleteProgram(arbTarget, id);
        id = 0;
        return false;
    }
    for (unsigned i = 0; i < constants.count; ++i)
        set(arbTarget, constants.data[i]->index, &constants.data[i]->value.x);
    GLint native;
    get(arbTarget, 0x88b6, &native);
    return true;
}

bool __cdecl TextureCombinerOpenGLARB::Bind() const
{
    if (!id) return false;
    if (Current() && Current() != this) Current()->End();
    if (!BindProgram(arbTarget, id)) return false;
    glEnable(arbTarget);
    return true;
}

bool __cdecl TextureCombinerOpenGLARB::End() const
{
    glDisable(arbTarget);
    Current() = nullptr;
    return true;
}

bool __cdecl TextureCombinerOpenGLARB::SetConstantRegister(int index, const Vector4& v)
{
    return SetLocal(arbTarget, id, index, v);
}

TextureCombinerOpenGLNVfp::~TextureCombinerOpenGLNVfp()
{
    if (glDisplay && Context() && Current() == this) End();
    if (program) program->ReleaseReference();
}

bool __cdecl TextureCombinerOpenGLNVfp::Defines(const PString& name) const { return name == PString("OpenGLNVfp"); }

bool __cdecl TextureCombinerOpenGLNVfp::AddInstruction(const Instruction* line)
{
    if (!Valid(*line)) return false;
    const int op = line->opcode;
    if (op == Ps) {
        ps14 = line->value == 1.4f;
        return true;
    }
    const auto* first = line->operands ? line->operands->head : nullptr;
    if (op == Def) {
        const int n = first->index;
        if (static_cast<unsigned>(n) >= 8) return false;
        const Vector4 v = Literal(*line);
        source.Addf("  DEFINE const%d = { %g, %g, %g, %g }", n, v.x, v.y, v.z, v.w);
        defined[n] = true;
    } else if (op == Tex) {
        constexpr const char* targets[] = {"2D", "1D", "2D", "RECT", "CUBE"};
        if (line->address >= 5) return false;
        source.Addf("  TEX R%d, f[TEX%d], TEX%d,  %s", first->index + 10, first->index, first->index,
                    targets[line->address]);
    } else if (op >= Add && op <= Sub) {
        AnsiString code(operations[op - Add]);
        for (auto* m = line->mods ? line->mods->head : nullptr; m; m = m->next)
            if (m->type == Sat) code += "_SAT";
        code += " ";
        int temp = 20;
        for (auto* r = first; r; r = r->next) {
            AnsiString value;
            switch (r->type) {
            case C: value.Setf(static_cast<unsigned>(r->index) < 8 && defined[r->index] ? "const%d" : "p[%d]", r->index); break;
            case V: value.Setf("f[COL%d]", r->index); break;
            case T: value.Setf("R%d", r->index + 10); break;
            case R: value.Setf("H%d", r->index); break;
            default: return false;
            }
            const char file = r->type == T ? 'R' : 'H';
            if (Has(r->mods1, Negate)) code += "-";
            if (Has(r->mods1, Complement)) {
                source.Addf("  SUB %c%d, 1, %s;\n", file, temp, static_cast<const char*>(value));
                value.Setf("%c%d", file, temp++);
            }
            for (auto* m = r->mods2 ? r->mods2->head : nullptr; m; m = m->next) {
                if (m->type >= Red && m->type <= Rba) value += nvComponents[m->type - Red];
                else if (m->type == Bias || m->type == Twice || m->type == Expand) {
                    const char* fmt = m->type == Bias ? "  MUL %c%d, 0.5, %s;\n" :
                                      m->type == Twice ? "  MUL %c%d, 2, %s;\n" : "  MAD %c%d, %s, 2, -1;\n";
                    source.Addf(fmt, file, temp, static_cast<const char*>(value));
                    value.Setf("%c%d", file, temp++);
                }
            }
            code += value;
            if (r->next) code += ", ";
        }
        source += code;
    }
    source += ";\n";
    return true;
}

bool __cdecl TextureCombinerOpenGLNVfp::CompileProgram()
{
    source.Ins("!!FP1.0", 0);
    source += "MOVX o[COLH], H0;\nEND";
    return Upload(source);
}

bool TextureCombinerOpenGLNVfp::Upload(const char* text)
{
    const GLuint id = UploadNV(text);
    if (!id) return false;
    if (glDisplay && Current() == this) End();
    if (program) program->ReleaseReference();
    program = new ProgramId(id);
    return true;
}

bool __cdecl TextureCombinerOpenGLNVfp::LoadNativeFormat(const PString& name, const char* text)
{
    return Upload(NativeText(name, text));
}

bool __cdecl TextureCombinerOpenGLNVfp::Bind() const
{
    if (!program || !BindProgram(nvTarget, program->id)) return false;
    glEnable(nvTarget);
    return true;
}

bool __cdecl TextureCombinerOpenGLNVfp::End() const
{
    glDisable(nvTarget);
    Current() = nullptr;
    return true;
}

bool __cdecl TextureCombinerOpenGLNVfp::SetConstantRegister(int index, const Vector4& v)
{
    return program && SetLocal(nvTarget, program->id, index, v);
}
}  // namespace Jet
