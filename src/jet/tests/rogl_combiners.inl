#include "CombinerInternal.h"

static bool CheckTextureGeneration(Jet::Display* display)
{
    const unsigned unit = GL::Field<int>(display, 0x214) > 1 ? 1 : 0;
    auto* context = GL::Field<void*>(display, 0x54);
    const auto generate = [&](unsigned mode, unsigned count, unsigned enabled, GLint expected) {
        VCall<void>(display, 0x240, unit, mode, count);
        GLint active = 0;
        glGetIntegerv(0x84e0, &active);
        if (active != 0x84c0 + unit || GL::Field<unsigned*>(context, 0x2a4)[unit] != mode) return false;
        for (unsigned i = 0; i < 4; ++i) {
            if (glIsEnabled(GL_TEXTURE_GEN_S + i) != (i < enabled)) return false;
            if (i < count && i < enabled) {
                GLint generator = 0;
                glGetTexGeniv(GL_S + i, GL_TEXTURE_GEN_MODE, &generator);
                if (generator != expected) return false;
            }
        }
        return true;
    };
    constexpr Matrix4 identity{{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}};
    if (!generate(2, 4, 4, GL_OBJECT_LINEAR)) return false;
    for (unsigned i = 0; i < 4; ++i) {
        GLfloat plane[4];
        glGetTexGenfv(GL_S + i, GL_OBJECT_PLANE, plane);
        if (std::memcmp(plane, identity.m + 4 * i, sizeof plane)) return false;
    }
    if (!generate(2, 0, 4, GL_OBJECT_LINEAR) || !generate(4, 3, 3, 0x8511) || !generate(5, 3, 3, 0x8512) ||
        !generate(2, 1, 1, GL_OBJECT_LINEAR) || !generate(0, 2, 0, 0)) return false;

    Matrix4 matrix = identity;
    for (int i = 4; i < 8; ++i) matrix.m[i] = static_cast<float>(i);
    VCall<void>(display, 0x74, unit, &matrix);
    const auto matches = [&](const Matrix4& expected) {
        Matrix4 cached, actual;
        VCall<void>(display, 0x7c, unit, &cached);
        glGetFloatv(GL_TEXTURE_MATRIX, actual.m);
        return !std::memcmp(expected.m, actual.m, sizeof actual.m) &&
               !std::memcmp(expected.m, cached.m, sizeof cached.m);
    };
    if (!generate(1, 2, 0, 0) || !matches(matrix)) return false;
    for (int i = 4; i < 8; ++i) matrix.m[i] = -matrix.m[i];
    if (!generate(3, 2, 2, GL_SPHERE_MAP) || !matches(matrix) ||
        !generate(0, 2, 0, 0) || !matches(identity)) return false;
    VCall<void>(display, 0x78, 0);
    return glGetError() == GL_NO_ERROR;
}

static bool CheckTextureCombiners(Jet::Display* display)
{
    if (!CheckTextureGeneration(display)) return false;
    using namespace Jet::GL::Combiner;
    using TC = Jet::TextureCombiner;
    using Plugin = Jet::TextureCombinerOpenGLPlugin;
    auto& selected = GL::Field<PString>(display, 0xf64);
    if (!VCall<bool>(display, 0x278, static_cast<const Options*>(nullptr))) return false;
    const bool arbSupported = GL::IsSupported("GL_ARB_fragment_program");
    const bool atiSupported = GL::IsSupported("GL_ATI_fragment_shader");
    if (selected != PString(arbSupported ? "ARB" : atiSupported ? "ATI" : "NVidia")) return false;
    const PString original(selected);
    const auto release = [](TC* p) { p->ReleaseReference(); };
    const auto create = [&](const char* name) {
        selected = PString(name);
        std::unique_ptr<TC, decltype(release)> result(VCall<TC*>(display, 0x13c), release);
        selected = original;
        return result;
    };
    auto arb = create("ARB"), nv = create("NVidia"), fp = create("NVfp"), ati = create("ATI");
    const auto check = [display](TC* p, const char* name, const char* define, int base) {
        if (!p || p->GetDisplay() != display || p->GetApi() != 0 || p->GetReferenceCount() != 1) return false;
        auto* plugin = static_cast<Plugin*>(p);
        auto* bytes = reinterpret_cast<char*>(p);
        return reinterpret_cast<char*>(static_cast<PluginInstance*>(plugin)) == bytes + 0x64 &&
               reinterpret_cast<char*>(static_cast<ReferenceCount*>(p)) == bytes + base &&
               plugin->GetName() == PString(name) && p->Defines(PString(define)) && !p->Defines(PString("DirectX"));
    };
    if (!check(arb.get(), "ARB", "OpenGLARB", 0x88) || !check(nv.get(), "NVidia", "OpenGLNV", 0xa8) ||
        !check(fp.get(), "NVfp", "OpenGLNVfp", 0x84) || !check(ati.get(), "ATI", "OpenGLATI", 0x8c) ||
        !arb->Defines(PString("OpenGL"))) return false;

    const auto mod = [](int type) {
        auto* m = new TC::ModifierItem(static_cast<TC::ModifierType>(type));
        return new Mods{m, m, 1};
    };
    const auto opcode = [](int op) { return static_cast<TC::TextureOpcode>(op); };
    TC::Instruction version(opcode(Ps), nullptr, nullptr, {}, 1.1f, false);
    auto* out = new Reg(static_cast<TC::RegType>(R), 0);
    auto* input = new Reg(static_cast<TC::RegType>(V), 0);
    out->next = input;
    TC::Instruction move(opcode(Mov), new ParseList<Reg>{out, input, 2}, nullptr, {}, 0, false);
    const Vector4 initial{0.25f, 0.5f, 0.75f, 1};
    const AnsiString uniform("tint");
    if (!arb->TrackConstant(2, uniform, initial) || arb->TrackConstant(2, uniform, initial) ||
        !arb->AddInstruction(&version) || !arb->AddInstruction(&move) ||
        !nv->AddInstruction(&version) || !nv->AddInstruction(&move) ||
        !fp->AddInstruction(&version) || !fp->AddInstruction(&move) ||
        fp->GetProgramString() != "MOV H0, f[COL0];\n") return false;

    // Exercise ATI and NV operand lowering even on drivers exposing neither extension.
    out->mods2 = mod(Ga);
    input->mods1 = mod(Negate);
    input->mods2 = mod(Alpha);
    move.mods = mod(X2);
    auto translated = TranslateATI(move);
    if (!translated.color || !translated.alpha || translated.mask != 2 || translated.mods != 1 ||
        translated.dst != 0x8921 || translated.input[0].reg != 0x8577 ||
        translated.input[0].replicate != GL_ALPHA || translated.input[0].mods != 4) return false;
    GLenum reg = 0, mapping = 0;
    int channel = 0;
    VCall<void>(nv.get(), 0x64, input, &reg, &mapping, &channel, false);
    if (reg != 0x852c || mapping != 0x853d || channel != 2) return false;
    VCall<void>(nv.get(), 0x64, input, &reg, &mapping, &channel, true);
    if (mapping != 0x853c) return false;
    if (!arb->AddInstruction(&move)) return false;
    const bool compiled = arb->CompileProgram();
    const char* text = arb->GetProgramString();
    if (compiled != arbSupported || !std::strstr(text, "PARAM const2 = program.local[2];") ||
        !std::strstr(text, "MOV  reg0.ga, -fragment.color.a;") || !std::strstr(text, "MUL  reg0.ga, reg0, 2.0;"))
        return false;
    auto* context = GL::Field<void*>(display, 0x54);
    auto& current = GL::Field<const TC*>(context, 0x2c0);
    if (arbSupported) {
        const auto get = Proc<void, GLenum, GLuint, GLfloat*>("glGetProgramLocalParameterfvARB");
        if (!get || !arb->Bind() || current != arb.get() || !glIsEnabled(arbTarget)) return false;
        Vector4 value{};
        get(arbTarget, 2, &value.x);
        if (std::memcmp(&value, &initial, sizeof value) || !arb->SetConstantRegister(2, Vector4{1, 0, 0, 0})) return false;
        get(arbTarget, 2, &value.x);
        if (value.x != 1 || value.y || value.z || value.w || !arb->End() || current || glIsEnabled(arbTarget)) return false;
        const PString name("native");
        if (arb->LoadNativeFormat(name, "no header") ||
            !arb->LoadNativeFormat(name, "prefix !!ARBfp1.0\nMOV result.color, fragment.color;\nEND") ||
            arb->GetProgramName() != name || !arb->Bind()) return false;
        arb.reset();
        if (current || glIsEnabled(arbTarget)) return false;
    }
    if (GL::IsSupported("GL_NV_register_combiners2")) {
        if (!nv->CompileProgram() || !nv->Bind() || current != nv.get() || !glIsEnabled(0x8522) ||
            !nv->End() || current || glIsEnabled(0x8522)) return false;
    }
    if (GL::IsSupported("GL_NV_fragment_program")) {
        if (!fp->LoadNativeFormat(PString("native"), "!!FP1.0\nMOV o[COLR], f[COL0];\nEND") ||
            !fp->Bind() || current != fp.get() || !glIsEnabled(nvTarget) || !fp->End() || current ||
            glIsEnabled(nvTarget)) return false;
    }
    if (atiSupported) {
        if (!ati->AddInstruction(&version) || !ati->AddInstruction(&move) || !ati->CompileProgram() ||
            !ati->Bind() || !glIsEnabled(atiTarget) || !ati->End() || glIsEnabled(atiTarget)) return false;
    }
    return glGetError() == GL_NO_ERROR;
}
