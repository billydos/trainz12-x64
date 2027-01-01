#include "OpenGLExtensions.h"
#include "../graphics/RenderSystem_7c/GfxParse.h"

static bool CheckVertexPrograms(Jet::Display* display)
{
    auto& enabled = GL::Field<bool>(display, 0x211);
    auto& selected = GL::Field<PString>(display, 0xf60);
    const bool savedEnabled = enabled;
    const PString savedSelection = selected;
    auto create = [display] { return VCall<VertexProgram*>(display, 0x144, static_cast<VertexType*>(nullptr)); };
    enabled = false;
    bool ok = !create();
    enabled = true;
    const bool hasNV = GL::IsSupported("GL_NV_vertex_program");
    const bool hasARB = GL::IsSupported("GL_ARB_vertex_program");
    std::printf("Native vertex activation: NV=%s ARB=%s\n", hasNV ? "available" : "skipped",
                hasARB ? "available" : "skipped");
    Options options;
    ok &= VCall<bool>(display, 0x27c, &options) == (hasNV || hasARB);
    if (hasNV || hasARB) ok &= selected == PString(hasNV ? "NVidia" : "ARB");
    auto check = [&](bool nv) {
        selected = PString(nv ? "NVidia" : "ARB");
        auto release = +[](VertexProgram* p) { p->ReleaseReference(); };
        using Program = std::unique_ptr<VertexProgram, decltype(release)>;
        Program program(create(), release);
        if (!program || program->GetDisplay() != display || program->GetApi() != 0 || !program->Defines(PString("OpenGL")) ||
            !program->Defines(PString(nv ? "OpenGL_NV" : "OpenGLARB")) || program->Defines(PString("DirectX")) ||
            program->LoadNativeFormat(PString("invalid"), "not assembly")) return false;
        auto* root = static_cast<unsigned char*>(dynamic_cast<void*>(program.get()));
        if (reinterpret_cast<unsigned char*>(program.get()) != root + (nv ? 0x84 : 0x48) ||
            static_cast<void*>(static_cast<ReferenceCount*>(program.get())) != root + (nv ? 0x78 : 0x3c)) return false;
        const bool vp2 = GL::IsSupported("GL_NV_vertex_program2");
        const bool vp11 = vp2 || GL::IsSupported("GL_NV_vertex_program1_1");
        if (nv && (program->GetMaxLocalRegisters() != (vp2 ? 256 : 96) ||
                   program->GetMaxEnvRegisters() != program->GetMaxTotalRegisters() ||
                   program->Defines(PString("OpenGL_NV20")) != vp2)) return false;

        PString option("ARB_position_invariant");
        GfxNameList::Chunk chunk{};
        chunk.next = chunk.prev = &chunk;
        chunk.names[0] = option.node;
        chunk.count = 1;
        GfxNameList names{&chunk};
        if (!program->LoadOptions(names)) return false;
        VertexSymbolTable symbols;
        auto add = [&](int cls, int type) {
            auto* s = new VertexSymbolEntry(static_cast<VertexSymbolClass>(cls), static_cast<SymbolType>(type), true);
            symbols.AddSymbol(s);
            return s;
        };
        auto* output = add(7, 44);
        auto* position = add(6, 3);
        auto* local = add(1, 0);
        local->SetName("offsets");
        local->field10 = 2;
        local->field14 = 3;
        local->field08 = 2;
        local->field24 = local->field28 = local->field2c = local->field30 = 0;
        if (!program->LoadSymbolTable(symbols, false)) return false;
        GfxSymbolId id{};
        if (!program->GetSymbolId(PString("offsets"), id) || id.local || id.number != 2 || id.extra != 2) return false;
        auto* operands = ::new (Alloc::New(sizeof(RegisterList))) RegisterList;
        operands->Add(new RegisterItem(output, nullptr, false, nullptr, nullptr));
        operands->Add(new RegisterItem(position, nullptr, false, nullptr, nullptr));
        VertexInstruction move(static_cast<VertexOpcode>(19), operands);
        Array<VertexInstruction*, 128> instructions;
        instructions.Add(&move);
        if (!program->LoadInstructions(instructions)) return false;
        const char* text = program->GetProgramString();
        if (nv) {
            const char* header = vp2 ? "!!VP2.0" : vp11 ? "!!VP1.1" : "!!VP1.0";
            if (std::strncmp(text, header, 7) || !std::strstr(text, "MOV o[HPOS], v[0];END") ||
                (std::strstr(text, "OPTION NV_position_invariant;") != nullptr) != vp11) return false;
        } else if (std::strcmp(text, "!!ARBvp1.0OPTION ARB_position_invariant;PARAM offsets[2] = { program.local[2..3]};\n"
                                    "MOV result.position, vertex.position;\nEND")) return false;
        const Vector4 values[] = {{1,2,3,4}, {5,6,7,8}};
        if (program->SetSymbol(id, values) || !program->SetSymbols(id, values)) return false;
        id.extra = 1;
        if (!program->SetSymbolDirect(id, values) || !program->SetLocalConstant(3, values[1])) return false;
        if (nv) {
            Program shared(program->CreateShared(), release);
            if (!shared || shared->GetProgramString() != program->GetProgramString()) return false;
            program.reset();
            if (!shared->SetLocalRange(2, values, 2) || !shared->SetEnvConstant(8, values[1])) return false;
            program.swap(shared);
        }
        if (!(nv ? hasNV : hasARB)) return true;
        const char* assembly = nv ? "prefix !!VP1.0\nMOV o[HPOS], v[0];\nEND"
                                  : "prefix !!ARBvp1.0\nMOV result.position, vertex.position;\nEND";
        if (!program->LoadNativeFormat(PString("pass"), assembly) || !program->Activate(true) ||
            !glIsEnabled(0x8620)) return false;
        if (!nv) {
            using Get = void(APIENTRY*)(GLenum, GLuint, GLfloat*);
            auto get = reinterpret_cast<Get>(wglGetProcAddress("glGetProgramLocalParameterfvARB"));
            Vector4 v{};
            if (!get) return false;
            get(0x8620, 3, &v.x);
            if (std::memcmp(&v, values + 1, sizeof v)) return false;
        }
        if (!program->End() || glIsEnabled(0x8620) || !program->Activate(false)) return false;
        program.reset();
        return !glIsEnabled(0x8620) && !GL::Field<void*>(GL::Field<void*>(display, 0x54), 0x2bc);
    };
    ok &= check(false);
    ok &= check(true);
    selected = savedSelection;
    enabled = savedEnabled;
    return ok;
}
