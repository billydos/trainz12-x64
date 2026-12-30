#include "VertexPrograms.h"
#include "DisplayObject.h"
#include "OpenGLExtensions.h"
#include "../RenderSystem_7c/GfxParse.h"
#include "../../core/KernelStandard_7c/X87.h"

#include <jet/Geometry.h>
#include <jet/GfxLanguage.h>
#include <jet/Plugin.h>
#include <jet/VCall.h>

#include <cstring>
#include <utility>

namespace Jet {
// Constructed by the renderer, not exported by RenderSystem.
VertexProgramBasic::VPSymbol::VPSymbol() : indexed(false), number(0) {}
VertexProgramBasic::VPSymbol::~VPSymbol() = default;

namespace {
using GL::Field;
constexpr GLenum vertexTarget = 0x8620;
constexpr GLenum colorSum = 0x8458;
using Instructions = Array<VertexInstruction*, 128>;
using Influences = Array<VertexProgram::MatrixMap*, 128>;

// The NV and ARB extensions share the target, but use different object namespaces and upload APIs.
struct ProgramApi {
    void (APIENTRY* generate)(GLsizei, GLuint*);
    void (APIENTRY* destroy)(GLsizei, const GLuint*);
    void (APIENTRY* bind)(GLenum, GLuint);
    void (APIENTRY* parameter)(GLenum, GLuint, const GLfloat*);
    void (APIENTRY* parameters)(GLenum, GLuint, GLsizei, const GLfloat*);
    void (APIENTRY* track)(GLenum, GLuint, GLenum, GLenum);
    void (APIENTRY* load)(GLenum, GLuint, GLsizei, const void*);
    void (APIENTRY* get)(GLenum, GLenum, GLint*);

    template<class T> static void Resolve(T& fn, const char* name)
    {
        fn = reinterpret_cast<T>(wglGetProcAddress(name));
    }
    void Init(bool nv)
    {
        if (generate) return;
        Resolve(generate, nv ? "glGenProgramsNV" : "glGenProgramsARB");
        Resolve(destroy, nv ? "glDeleteProgramsNV" : "glDeleteProgramsARB");
        Resolve(bind, nv ? "glBindProgramNV" : "glBindProgramARB");
        Resolve(parameter, nv ? "glProgramParameter4fvNV" : "glProgramLocalParameter4fvARB");
        Resolve(load, nv ? "glLoadProgramNV" : "glProgramStringARB");
        if (nv) {
            Resolve(parameters, "glProgramParameters4fvNV");
            Resolve(track, "glTrackMatrixNV");
        } else Resolve(get, "glGetProgramivARB");
    }
};
ProgramApi arb{}, nv{};
GLint arbLimits[12];
bool ati, vp11, vp20;
const char* arbVendor = "UNINITIALIZED";
const char* nvVendor = "UNINITIALIZED";

const char* Vendor(bool isNV)
{
    const auto* name = reinterpret_cast<const char*>(glGetString(GL_VENDOR));
    if (name && !std::strcmp(name, "ATI Technologies Inc.")) return isNV ? "OpenGLnvATI" : "OpenGLATI";
    if (name && !std::strcmp(name, "Matrox Graphics Inc.")) return isNV ? "OpenGLnvMTX" : "OpenGLMTX";
    if (name && !std::strcmp(name, "NVIDIA Corporation")) return isNV ? "OpenGLnvNV" : "OpenGLNV";
    return "UNINITIALIZED";
}

// RenderSystem exports writable pointer slots under const-qualified names, as for DirectX9.
template<class T> T& Parameter(const char* name)
{
    return *reinterpret_cast<T*>(GetProcAddress(GetModuleHandleA("RenderSystem_7c.dll"), name));
}
int& Users()
{
    static auto& users = Parameter<int>("?staticParameterInit@VertexProgramBasic@Jet@@1HA");
    return users;
}
Vector4*& Environment()
{
    static auto& env = Parameter<Vector4*>("?envParameters@VertexProgramBasic@Jet@@1PAVVector4@2@A");
    return env;
}

constexpr const char* mnemonics[] = {
    "ERROR ", "ABS ", "ADD ", "ARL ", "DP3 ", "DP4 ", "DPH ", "DST ", "EX2 ", "EXP ", "FLR ", "FRC ",
    "LG2 ", "LIT ", "LOG ", nullptr, "MAD ", "MAX ", "MIN ", "MOV ", "MUL ", nullptr, "POW ", "RCP ",
    "RSQ ", "SGE ", nullptr, "SLT ", "SUB ", "SWZ ", "XPD ", nullptr, nullptr, nullptr, nullptr, nullptr
};

void InitNV(Display* display)
{
    using Basic = VertexProgramBasic;
    static Basic::OpcodeMap opcodes[36];
    static constexpr Basic::VertexMap inputs[] = {
        {0,false,0}, {1,false,1}, {2,false,2}, {3,false,3}, {4,false,4}, {5,false,5}, {8,true,6}, {6,false,7}, {0,true,8}
    };
    static constexpr Basic::ResultMap outputs[] = {
        {"o[HPOS]",false,0}, {"o[COL0]",false,1}, {"o[COL1]",false,2}, {"o[FOGC]",false,3},
        {"o[PSIZ]",false,4}, {"o[CLP",true,5}, {"o[TEX",true,6}
    };
    vp11 = VCall<bool>(display, 0x268, "GL_NV_vertex_program1_1");
    for (int i = 0; i < 36; ++i) {
        bool macro = i == 8 || i == 10 || i == 11 || i == 12 || i == 22 || i == 29 || i == 30;
        if (!vp11 && (i == 1 || i == 6 || i == 28)) macro = true;
        opcodes[i] = {macro ? nullptr : mnemonics[i], i};
    }
    vp20 = VCall<bool>(display, 0x268, "GL_NV_vertex_program2");
    vp11 |= vp20;
    const int limit = vp20 ? 256 : 96;
    Parameter<int>("?numTmpRegisters@VertexProgramBasic@Jet@@1HA") = vp20 ? 16 : 12;
    Parameter<int>("?numEnvParameters@VertexProgramBasic@Jet@@1HA") = limit;
    Parameter<int>("?numLocalParameters@VertexProgramBasic@Jet@@1HA") = limit;
    Parameter<int>("?numTotalParameters@VertexProgramBasic@Jet@@1HA") = limit;
    Environment() = static_cast<Vector4*>(Alloc::New(limit * sizeof(Vector4)));
    Parameter<const Basic::OpcodeMap*>("?opcodeMap@VertexProgramBasic@Jet@@1PBUOpcodeMap@12@B") = opcodes;
    Parameter<const Basic::VertexMap*>("?vertexMap@VertexProgramBasic@Jet@@1PBUVertexMap@12@B") = inputs;
    Parameter<const Basic::ResultMap*>("?resultMap@VertexProgramBasic@Jet@@1PBUResultMap@12@B") = outputs;
    Parameter<const char*>("?vertexSymbol@VertexProgramBasic@Jet@@1PBDB") = "v[%d]";
    Parameter<const char*>("?resultSymbol@VertexProgramBasic@Jet@@1PBDB") = "%s%d]";
    Parameter<const char*>("?addressSymbol@VertexProgramBasic@Jet@@1PBDB") = "A0";
    Parameter<const char*>("?tempSymbol@VertexProgramBasic@Jet@@1PBDB") = "R%d";
    Parameter<const char*>("?instSeperator@VertexProgramBasic@Jet@@1PBDB") = ";";
    Parameter<const char*>("?logInstr@VertexProgramBasic@Jet@@1PBDB") = "LOG ";
    Parameter<const char*>("?expInstr@VertexProgramBasic@Jet@@1PBDB") = "EXP ";
    Parameter<const char*>("?apiName@VertexProgramBasic@Jet@@1PBDB") = "NV_vertex_program";
    Parameter<bool>("?needsAlignedMatrix@VertexProgramBasic@Jet@@1_NA") = true;
    Parameter<bool>("?supportsProgramMatrix@VertexProgramBasic@Jet@@1_NA") = true;
    nvVendor = Vendor(true);
    nv.Init(true);
}

Vector4 Value(const SymbolEntry& symbol)
{
    Vector4 value;
    std::memcpy(&value, &symbol.field24, sizeof value);
    return value;
}

template<class F> void OptionsText(const GfxNameList& names, AnsiString& declarations, F emit)
{
    if (!names.head) return;
    AnsiString text;
    auto* chunk = names.head;
    do {
        for (int i = 0; i < chunk->count; ++i) emit(text, chunk->names[i]->text);
        chunk = chunk->next;
    } while (chunk != names.head);
    text += declarations;
    declarations = text;
}

void SetColorSum(void* state, bool enable)
{
    auto& current = Field<bool>(state, 0x2c4);
    if (current == enable) return;
    if (enable) glEnable(colorSum);
    else glDisable(colorSum);
    current = enable;
}
}  // namespace

// Primary plugin vptr, shared vbptr and factory. The display caches this address, not the VertexProgram subobject.
class VertexProgramOpenGLPlugin : public PluginInstance, public virtual VertexProgram {
public:
    JET_HEAP_OBJECT
    VertexProgramOpenGLPlugin() : VertexProgram(nullptr, nullptr) {}
    virtual void __cdecl Initialize(Display* d, VertexType* type)
    {
        display = d;
        vertexType = type;
        if (type) type->AddReference();
    }
    virtual bool __cdecl Ready() const { return false; }
    bool __cdecl Defines(const PString&) const override { return false; } // 0x1e6a0
    bool __cdecl LoadNativeFormat(const PString& name, const char* text) override
    {
        const char* start = std::strchr(text, '!');
        return start && VertexProgram::LoadNativeFormat(name, start);
    }
    bool __cdecl SetVertexType(VertexType* type) override
    {
        if (!VertexProgram::SetVertexType(type)) return false;
        Attach();
        return true;
    }
    int __cdecl GetApi() const override { return 0; }
    bool __cdecl SetSymbol(const GfxSymbolId& id, const Vector4* v) const override
    {
        return id.extra == 1 && SetSymbols(id, v);
    }
    bool __cdecl SetSymbolDirect(const GfxSymbolId& id, const Vector4* v) const override
    {
        return SetSymbol(id, v);
    }
    bool __cdecl SetLocalConstant(int reg, const Vector4& v) const override { return SetLocalRange(reg, &v, 1); }
    VertexProgram* __cdecl CreateShared() override = 0;
    bool __cdecl LoadOptions(const GfxNameList&) override = 0;
    bool __cdecl LoadSymbolTable(const VertexSymbolTable&, bool) override = 0;
    bool __cdecl LoadInstructions(const Instructions&) override = 0;
    bool __cdecl Activate(bool) override = 0;
    bool __cdecl SetSymbols(const GfxSymbolId&, const Vector4*) const override = 0;
    bool __cdecl SetLocalConstantDirect(int, const Vector4&) const override = 0;
    bool __cdecl SetLocalRange(int, const Vector4*, int) const override = 0;
    bool __cdecl SetLocalConstants(int, const Vector4*, int) const override = 0;
    bool __cdecl SetEnvConstant(int, const Vector4&) const override = 0;
    int __cdecl GetMaxLocalRegisters() const override = 0;
    int __cdecl GetMaxEnvRegisters() const override = 0;
    int __cdecl GetMaxTotalRegisters() const override = 0;
    bool __cdecl LoadNativeProgram(AnsiString&) override = 0;

protected:
    void Attach()
    {
        if (vertexType) VCall<void>(display, 0x38, vertexType, this, programName.Text());
    }
    void* State() const { return Field<void*>(display, 0x54); }
    const VertexProgramOpenGLPlugin*& Active() const { return Field<const VertexProgramOpenGLPlugin*>(State(), 0x2bc); }
    void UploadInfluences(const Influences& matrices) const
    {
        if (influenceBase < 0) return;
        for (unsigned i = 0; i < matrices.count; ++i) {
            const float* m = matrices.data[i]->matrix->m;
            const Vector4 rows[] = {{m[0],m[4],m[8],m[12]}, {m[1],m[5],m[9],m[13]}, {m[2],m[6],m[10],m[14]}};
            SetLocalConstants(influenceBase + 3 * i, rows, 3);
        }
    }
};

class VertexProgramOpenGLARB final : public VertexProgramOpenGLPlugin {
public:
    VertexProgramOpenGLARB() : VertexProgram(nullptr, nullptr) {}
    bool __cdecl Ready() const override { return true; }
    ~VertexProgramOpenGLARB() override
    {
        if (id) {
            arb.destroy(1, &id);
            if (Active() == this) End();
        }
        for (unsigned i = 0; i < states.count; ++i) Alloc::Delete(states.data[i]);
    }
    void __cdecl Initialize(Display* d, VertexType* type) override
    {
        VertexProgramOpenGLPlugin::Initialize(d, type);
        owner = d;
        arb.Init(false);
        if (!arbLimits[0]) {
            arbVendor = Vendor(false);
            ati = !std::strcmp(arbVendor, "OpenGLATI");
            if (!arb.get || !GL::IsSupported("GL_ARB_vertex_program")) return;
            constexpr GLenum limits[] = {0x88b4, 0x88b5, 0x88a7, 0x88a3, 0x88ab, 0x88af,
                                         0x88b3, 0x88a5, 0x88a1, 0x88a9, 0x88ad, 0x88b1};
            for (unsigned i = 0; i < 12; ++i) arb.get(vertexTarget, limits[i], arbLimits + i);
        }
    }
    VertexProgram* __cdecl CreateShared() override
    {
        auto* copy = new VertexProgramOpenGLARB;
        VertexProgram::InitInstance(*copy);
        copy->owner = owner;
        copy->native = native;
        copy->declarations = declarations;
        copy->pending = pending;
        copy->CompileProgram();
        return copy;
    }
    bool __cdecl Defines(const PString& key) const override
    {
        return key == PString("OpenGL") || key == PString("OpenGLARB") || key == PString(arbVendor);
    }
    int __cdecl GetMaxLocalRegisters() const override { return arbLimits[0]; }
    int __cdecl GetMaxEnvRegisters() const override { return arbLimits[1]; }
    int __cdecl GetMaxTotalRegisters() const override { return arbLimits[4]; }
    bool __cdecl LoadOptions(const GfxNameList& names) override
    {
        OptionsText(names, declarations, [](AnsiString& text, const char* name) { text.Addf("OPTION %s;", name); });
        return true;
    }
    bool __cdecl LoadSymbolTable(const VertexSymbolTable& table, bool nativeFormat) override;
    bool __cdecl LoadInstructions(const Instructions& list) override
    {
        source.Setf("!!ARBvp%.1f", generation);
        source += declarations;
        declarations.SetLength(1);
        for (unsigned i = 0; i < list.count; ++i) if (!AddInstruction(list.data[i])) return false;
        source += "END";
        return true;
    }
    virtual bool __cdecl AddInstruction(const VertexInstruction* instruction);
    bool __cdecl CompileProgram() override { return LoadNativeProgram(source); }
    bool __cdecl LoadNativeProgram(AnsiString& text) override
    {
        if (!arbLimits[0] || !arb.generate || !arb.load || !arb.bind || !arb.destroy || !arb.parameter) return false;
        glGetError();
        if (id) arb.destroy(1, &id);
        arb.generate(1, &id);
        arb.bind(vertexTarget, id);
        Active() = nullptr;
        arb.load(vertexTarget, 0x8875, text.Length(), static_cast<const char*>(text));
        GLint position = -1;
        glGetIntegerv(0x864b, &position);
        if (position >= 0 || !id) {
            arb.destroy(1, &id);
            id = 0;
            return false;
        }
        GLint supported = 1;
        arb.get(vertexTarget, 0x88b6, &supported);
        native = supported != 0;
        if (!native && field40) return false;
        Attach();
        return true;
    }
    bool __cdecl Activate(bool) override
    {
        if (!id) return false;
        BindObject();
        for (unsigned i = 0; i < pending.count; ++i) SetLocalConstantDirect(pending.data[i].reg, pending.data[i].value);
        pending.RemoveAll();
        glEnable(vertexTarget);
        if (secondary) {
            previous = Field<bool>(State(), 0x2c4);
            SetColorSum(State(), true);
        }
        return true;
    }
    bool __cdecl End() const override
    {
        if (!arb.bind) return false;
        glDisable(vertexTarget);
        arb.bind(vertexTarget, 0);
        Active() = nullptr;
        if (secondary) SetColorSum(State(), previous);
        return true;
    }
    void __cdecl SetProgramState(const DisplayLightList& lights, Color ambient, const DisplayMaterial& material,
                                 const Matrix4& view) const override
    {
        BindObject();
        VCall<void>(owner, 0xcc, &material);
        LoadCommonStates(states, lights, ambient, material, view);
        VertexProgram::SetProgramState(lights, ambient, material, view);
    }
    void __cdecl LoadInfluences(const Influences& matrices) const override
    {
        BindObject();
        UploadInfluences(matrices);
    }
    bool __cdecl SetSymbols(const GfxSymbolId& symbol, const Vector4* values) const override
    {
        return symbol.local ? SetLocalConstants(symbol.number, values, symbol.extra)
                            : SetLocalRange(symbol.number, values, symbol.extra);
    }
    bool __cdecl SetLocalRange(int reg, const Vector4* values, int count) const override
    {
        if (Active() == this) return SetLocalConstants(reg, values, count);
        for (int i = 0; i < count; ++i) pending.Add({reg + i, values[i]});
        return true;
    }
    bool __cdecl SetLocalConstantDirect(int reg, const Vector4& v) const override
    {
        if (!arb.parameter) return false;
        arb.parameter(vertexTarget, reg, &v.x);
        return true;
    }
    bool __cdecl SetLocalConstants(int reg, const Vector4* values, int count) const override
    {
        for (int i = 0; i < count; ++i) if (!SetLocalConstantDirect(reg + i, values[i])) return false;
        return true;
    }
    bool __cdecl SetEnvConstant(int reg, const Vector4& v) const override { return SetLocalConstantDirect(reg, v); }

private:
    void BindObject() const
    {
        if (Active() == this) return;
        arb.bind(vertexTarget, id);
        Active() = this;
    }
    bool EmitSymbol(AnsiString& text, const VertexSymbolEntry& s, bool declaration);
    bool EmitRegister(AnsiString& text, const RegisterItem& item, bool swizzle = false, int row = -1, bool mask = true);
    int FreeLocal() const;
    struct Pending { int reg; Vector4 value; };
    GLuint id = 0;
    bool native = false;
    Display* owner = nullptr;
    AnsiString declarations;
    Array<ConstantData*, 3> states;
    bool secondary = false, previous = false;
    mutable Array<Pending, 3> pending;
};
JET_LAYOUT32(sizeof(VertexProgramOpenGLARB) == 0x90);

int VertexProgramOpenGLARB::FreeLocal() const
{
    for (int reg = 0; reg < GetMaxLocalRegisters(); ++reg) {
        unsigned i = 0;
        for (; i < symbolNames.count; ++i) {
            const auto& sym = symbolNames.data[i].id;
            if (!sym.local && sym.number <= reg && reg - sym.number < sym.extra) break;
        }
        if (i == symbolNames.count) return reg;
    }
    return -1;
}

bool __cdecl VertexProgramOpenGLARB::LoadSymbolTable(const VertexSymbolTable& table, bool nativeFormat)
{
    static constexpr const char* keywords[] = {"ERROR ", "PARAM ", "PARAM ", "PARAM ", "PARAM ", "ADDRESS ",
                                                "ATTRIB ", "OUTPUT ", "ALIAS ", "TEMP ", "PARAM "};
    // Reserve all explicit ranges before assigning the first free locals to light states.
    for (unsigned i = 0; i < table.count; ++i) {
        const auto* s = table.data[i];
        bool named = s->refs && !(s->flags & 1);
        if (!named && !nativeFormat && !(s->flags & 1)) continue;
        for (; s; s = static_cast<const VertexSymbolEntry*>(s->next)) {
            const int cls = s->symbolClass;
            if (named && (cls < 1 || cls > 10)) return false;
            if (cls == 1 || cls == 2 || (named && cls == 10 && s->type == 43)) {
                AddSymbolName(s->name, s->field10, cls == 2, s->field14 - s->field10 + 1);
                if (cls == 1) for (int r = s->field10; r <= s->field14; ++r) pending.Add({r, Value(*s)});
            }
            if (!named) break;
        }
    }
    for (unsigned i = 0; i < table.count; ++i) {
        const auto* s = table.data[i];
        if (!s->refs || (s->flags & 1)) continue;
        declarations += keywords[s->symbolClass];
        declarations += s->name;
        if (s->symbolClass == 5 || s->symbolClass == 9) {
            declarations += ";\n";
            continue;
        }
        const int size = s->field08;
        if (size == -1) declarations += " = ";
        else if (!size) declarations += "[] = { ";
        else declarations.Addf("[%d] = { ", size);
        for (; s; s = static_cast<const VertexSymbolEntry*>(s->next)) {
            if (!EmitSymbol(declarations, *s, true)) return false;
            if (s->next) declarations += ",";
        }
        declarations += size == -1 ? ";\n" : "};\n";
    }
    return true;
}

bool VertexProgramOpenGLARB::EmitSymbol(AnsiString& text, const VertexSymbolEntry& s, bool declaration)
{
    const int type = s.type;
    const int first = s.field10, last = s.field14;
    const char* face = s.flags & 2 ? "front" : "back";
    switch (s.symbolClass) {
    case 1: case 2: {
        const char* scope = s.symbolClass == 1 ? "local" : "env";
        if (declaration && first != last) text.Addf("program.%s[%d..%d]", scope, first, last);
        else text.Addf("program.%s[%d]", scope, first);
        return true;
    }
    case 3: {
        Vector4 v = Value(s);
        if (type == 1 && (declaration || !ati)) text.Addf("%f", v.x);
        else {
            if (type == 1) v.y = v.z = v.w = v.x;
            text.Addf("{ %f, %f, %f, %f }", v.x, v.y, v.z, v.w);
        }
        return true;
    }
    case 4:
        if ((type >= 23 && type <= 29) || (type >= 33 && type <= 35)) {
            for (unsigned i = 0; i < states.count; ++i) {
                const auto* c = states.data[i];
                if (c->state == type && c->lightIndex == s.field0c && c->lightType == s.field1c) {
                    text.Addf("program.local[%d]", c->reg);
                    return true;
                }
            }
            const int reg = FreeLocal();
            if (reg < 0) return false;
            auto* c = static_cast<ConstantData*>(Alloc::New(sizeof(ConstantData)));
            *c = {reg, 4, type, 0, s.field0c, reg, reg, s.field1c};
            states.Add(c);
            AddSymbolName(s.name, reg, false, 1);
            text.Addf("program.local[%d]", reg);
            return true;
        }
        text += "state.";
        if (type >= 12 && type <= 17) {
            static constexpr const char* matrix[] = {"mvp", "modelview", "projection", "texture", "palette", "program"};
            static constexpr const char* transforms[] = {"", ".inverse", ".transpose", ".invtrans"};
            text.Addf("matrix.%s", matrix[type - 12]);
            if (type != 12 && type != 14) text.Addf("[%d]", s.field0c);
            if (unsigned(s.field34) >= 4) return false;
            text += transforms[s.field34];
            if (first == last) text.Addf(".row[%d]", first);
            else if (first > 0 || last < 3) text.Addf(".row[%d..%d]", first, last);
        } else if (type >= 18 && type <= 22) {
            static constexpr const char* material[] = {"ambient", "diffuse", "specular", "emission", "shininess"};
            text.Addf("material.%s.%s", face, material[type - 18]);
        } else if (type >= 30 && type <= 32) {
            static constexpr const char* light[] = {"ambient", "front.scenecolor", "back.scenecolor"};
            text.Addf("lightmodel.%s", light[type - 30]);
        } else if (type == 36 || type == 37) {
            if (s.field20 >= 4) return false;
            text.Addf("texgen[%d].%s.%c", s.field0c, type == 36 ? "eye" : "object", "strq"[s.field20]);
        } else if (type == 40) text.Addf("clip[%d].plane", s.field0c);
        else if (type == 38 || type == 39) text += type == 38 ? "fog.color" : "fog.params";
        else if (type == 41 || type == 42) text += type == 41 ? "point.size" : "point.attenuation";
        else return false;
        return true;
    case 6: {
        static constexpr const char* inputs[] = {"position", "weight", "normal", "color.primary", "color.secondary",
                                                 "fogcoord", "texcoord", "matrixindex", "attrib"};
        if (type < 3 || type > 11) return false;
        text.Addf("vertex.%s", inputs[type - 3]);
        if (type == 4 || type >= 9) text.Addf("[%d]", s.field0c);
        return true;
    }
    case 7: {
        static constexpr const char* outputs[] = {"position", "color", "color", "fogcoord", "pointsize", "clipNotSupported", "texcoord"};
        if (type < 44 || type > 50) return false;
        text.Addf("result.%s", outputs[type - 44]);
        if (type >= 49) text.Addf("[%d]", s.field0c);
        if (type == 45 || type == 46) text.Addf(".%s.%s", face, type == 45 ? "primary" : "secondary");
        if (type == 46) secondary = true;
        return true;
    }
    case 8:
        if (!s.alias) return false;
        text += s.alias->name;
        return true;
    case 10:
        if (type == 43) {
            text.Addf("program.local[%d .. %d]", first, last);
            influenceBase = first;
            influenceMax = last;
        }
        return true;
    default: return false;
    }
}

bool VertexProgramOpenGLARB::EmitRegister(AnsiString& text, const RegisterItem& item, bool swizzle, int row, bool mask)
{
    if (item.flag) text += "-";
    if (item.symbol->name.Length()) text += item.symbol->name;
    else if (!EmitSymbol(text, *static_cast<const VertexSymbolEntry*>(item.symbol), false)) return false;
    if (item.offset || row >= 0) {
        int offset = item.offset ? item.offset->offset : 0;
        if (row >= 0) offset += row;
        if (item.offset && item.offset->item) {
            text += "[";
            if (!EmitRegister(text, *item.offset->item)) return false;
            if (offset > 0) text.Addf(" + %d]", offset);
            else if (offset < 0) text.Addf("%d]", offset);
            else text += "]";
        } else text.Addf("[%d]", offset);
    }
    if (mask && item.swizzle) {
        text += swizzle ? "," : ".";
        text += item.swizzle;
    }
    return true;
}

bool __cdecl VertexProgramOpenGLARB::AddInstruction(const VertexInstruction* in)
{
    const int op = in->opcode;
    const unsigned count = in->operands->count;
    auto** args = in->operands->data;
    if (unsigned(op) >= 36) return false;
    if (mnemonics[op]) {
        source += mnemonics[op];
        for (unsigned i = 0; i < count; ++i) {
            if (i) source += ", ";
            if (!EmitRegister(source, *args[i], op == 29 && i == 1)) return false;
        }
        source += ";\n";
        return true;
    }
    if (op >= 31) {
        if (count != 3) return false;
        constexpr int rows[] = {2,3,4,3,4};
        AnsiString dst, vec;
        if (!EmitRegister(dst, *args[0], false, -1, false) || !EmitRegister(vec, *args[1])) return false;
        for (int i = 0; i < rows[op - 31]; ++i) {
            const char component = "xyzw"[i];
            if (args[0]->swizzle && !std::strchr(args[0]->swizzle, component)) continue;
            source.Addf("%s  %s.%c,  %s,  ", op < 34 ? "DP3  " : "DP4  ", static_cast<const char*>(dst), component,
                        static_cast<const char*>(vec));
            if (!EmitRegister(source, *args[2], false, i)) return false;
            source += ";";
        }
        return true;
    }
    if (count != (op == 15 ? 4u : 2u)) return false;
    AnsiString operands[4];
    const char* values[4];
    for (unsigned i = 0; i < count; ++i) {
        if (!EmitRegister(operands[i], *args[i])) return false;
        values[i] = operands[i];
    }
    static int nextTemp;
    if (op == 26) source.Addf("SGE %s, %s,0;MAD %s, %s, 2, 1;", values[0], values[1], values[0], values[0]);
    else {
        int t = nextTemp++;
        if (op == 15) source.Addf("TEMP  tempVar_%d;SUB tempVar_%d,%s, %s;MAD  %s, %s, tempVar_%d, %s;",
                                  t, t, values[2], values[3], values[0], values[1], t, values[3]);
        else source.Addf("TEMP  tempVar_%d;DP3 tempVar_%d.w,%s, %s;RSQ  tempVar_%d.w, tempVar_%d.w;MUL  %s,  tempVar_%d.w, %s;",
                         t, t, values[1], values[1], t, t, values[0], t, values[1]);
    }
    return true;
}

class VertexProgramOpenGLNV final : public VertexProgramOpenGLPlugin, public VertexProgramBasic {
public:
    VertexProgramOpenGLNV() : VertexProgram(nullptr, nullptr), VertexProgramBasic(nullptr, nullptr) {}
    ~VertexProgramOpenGLNV() override
    {
        // VertexProgramBasic releases a user even for an uninitialized factory instance.
        if (!owner) ++Users();
        if (uploaded) {
            uploaded->ReleaseReference();
            if (Active() == this) End();
        }
    }
    bool __cdecl Ready() const override { return true; }
    void __cdecl Initialize(Display* d, VertexType* type) override
    {
        VertexProgramOpenGLPlugin::Initialize(d, type);
        owner = d;
        if (!Users()++) InitNV(d);
    }
    VertexProgram* __cdecl CreateShared() override
    {
        auto* copy = new VertexProgramOpenGLNV;
        VertexProgramBasic::InitInstance(*copy);
        copy->uploaded = uploaded;
        copy->owner = owner;
        if (uploaded) uploaded->AddReference();
        ++Users();
        return copy;
    }
    bool __cdecl Defines(const PString& key) const override
    {
        return key == PString("OpenGL") || key == PString("OpenGL_NV") || key == PString(nvVendor) ||
               (vp20 && key == PString("OpenGL_NV20"));
    }
    bool __cdecl LoadOptions(const GfxNameList& names) override
    {
        OptionsText(names, declarations, [this](AnsiString& text, const char* name) {
            if (vp11 && !std::strcmp(name, "ARB_position_invariant")) text += "OPTION NV_position_invariant;";
            else if (!std::strcmp(name, "JET_index_offset_64")) field4c = -64;
        });
        return true;
    }
    int __cdecl GetMaxLocalRegisters() const override { return VertexProgramBasic::GetMaxLocalRegisters(); }
    int __cdecl GetMaxEnvRegisters() const override { return VertexProgramBasic::GetMaxEnvRegisters(); }
    int __cdecl GetMaxTotalRegisters() const override { return VertexProgramBasic::GetMaxTotalRegisters(); }
    bool __cdecl LoadSymbolTable(const VertexSymbolTable& table, bool nativeFormat) override
    {
        return VertexProgramBasic::LoadSymbolTable(table, nativeFormat);
    }
    bool __cdecl LoadInstructions(const Instructions& list) override
    {
        GetProgramHeader(source);
        source += declarations;
        declarations.SetLength(1);
        for (unsigned i = 0; i < list.count; ++i) if (!AddSingleInstruction(list.data[i])) return false;
        source += "END";
        return true;
    }
    bool __cdecl LoadNativeProgram(AnsiString& text) override
    {
        if (used) Alloc::Delete(used);
        used = nullptr;
        if (!nv.generate || !nv.bind || !nv.destroy || !nv.load || !nv.parameter || !nv.parameters || !nv.track ||
            !GL::IsSupported("GL_NV_vertex_program")) return false;
        glGetError();
        GLuint id = 0;
        nv.generate(1, &id);
        nv.load(vertexTarget, id, text.Length(), static_cast<const char*>(text));
        if (glGetError() != GL_NO_ERROR || !id) {
            nv.destroy(1, &id);
            return false;
        }
        if (uploaded) uploaded->ReleaseReference();
        uploaded = new ProgramId(id);
        Attach();
        return true;
    }
    bool __cdecl CompileProgram() override
    {
        if (!LoadNativeProgram(source)) return false;
        nv.bind(vertexTarget, uploaded->id);
        return true;
    }
    bool __cdecl Activate(bool loadConstants) override
    {
        if (!uploaded) return false;
        Active() = this;
        if (loadConstants) LoadConstantRegisters();
        LoadProgramMatrices();
        nv.bind(vertexTarget, uploaded->id);
        glEnable(vertexTarget);
        return true;
    }
    bool __cdecl End() const override
    {
        if (!nv.track) return false;
        glDisable(vertexTarget);
        Active() = nullptr;
        for (unsigned i = 0; i < matrixConstants.count; ++i) {
            const auto* c = matrixConstants.data[i];
            if (c->field18 - c->field14 == 3) nv.track(vertexTarget, c->reg, GL_NONE, 0x862a);
        }
        return true;
    }
    void __cdecl LoadInfluences(const Influences& matrices) const override { UploadInfluences(matrices); }
    void __cdecl LoadConstantRegisters() const override
    {
        for (unsigned i = 0; i < constants.count; ++i) {
            const auto* c = constants.data[i];
            if (c->kind == 1 || c->kind == 3) nv.parameter(vertexTarget, c->reg, reinterpret_cast<const float*>(&c->state));
            else if (c->kind == 2) nv.parameter(vertexTarget, c->reg, reinterpret_cast<const float*>(c->state));
        }
    }
    bool __cdecl SetSymbols(const GfxSymbolId& symbol, const Vector4* values) const override
    {
        return symbol.local ? SetEnvironment(symbol.number, values, symbol.extra)
                            : SetLocalRange(symbol.number, values, symbol.extra);
    }
    bool __cdecl SetLocalRange(int reg, const Vector4* values, int count) const override
    {
        if (reg < localMin || reg > localMax || count < 0 || count > localMax - reg + 1) return false;
        for (int i = 0; i < count; ++i) {
            if (auto* entry = localRegMap[reg + i - localMin])
                Copy(*reinterpret_cast<Vector4*>(&entry->state), values[i]);
        }
        if (Active() == this) return SetLocalConstants(reg, values, count);
        return true;
    }
    bool __cdecl SetLocalConstantDirect(int reg, const Vector4& v) const override
    {
        if (!nv.parameter) return false;
        nv.parameter(vertexTarget, reg, &v.x);
        return true;
    }
    bool __cdecl SetLocalConstants(int reg, const Vector4* values, int count) const override
    {
        if (!nv.parameters) return false;
        nv.parameters(vertexTarget, reg, count, reinterpret_cast<const float*>(values));
        return true;
    }
    bool __cdecl SetEnvConstant(int reg, const Vector4& v) const override { return SetEnvironment(reg, &v, 1); }

private:
    struct ProgramId : ReferenceCount {
        JET_HEAP_OBJECT
        explicit ProgramId(GLuint name) : id(name) {}
        ~ProgramId() override { nv.destroy(1, &id); }
        GLuint id;
    };
    ProgramId* uploaded = nullptr;
    Display* owner = nullptr;

    static void Copy(Vector4& dst, const Vector4& src)
    {
        X87Copy(dst.x, src.x);
        X87Copy(dst.y, src.y);
        X87Copy(dst.z, src.z);
        X87Copy(dst.w, src.w);
    }
    bool SetEnvironment(int reg, const Vector4* values, int count) const
    {
        if (reg < 0 || count < 0 || count > GetMaxEnvRegisters() - reg) return false;
        auto* env = Environment();
        for (int i = 0; i < count; ++i) Copy(env[reg + i], values[i]);
        const auto* active = static_cast<const VertexProgramOpenGLNV*>(Active());
        if (active) {
            for (int i = 0; i < count; ++i) {
                if (reg + i < active->envMin || reg + i > active->envMax) continue;
                if (auto* c = active->envRegMap[reg + i - active->envMin])
                    nv.parameter(vertexTarget, c->reg, &values[i].x);
            }
        }
        return true;
    }
    void __cdecl GetProgramHeader(AnsiString& header) const override
    {
        if (vp20) header = "!!VP2.0";
        else header.Setf("!!VP1.%d", int(vp11));
    }
    void __cdecl FinishLine(AnsiString& line) const override
    {
        // Uppercase the instruction and registers, preserving swizzles and v[], o[], c[].
        for (char* p = const_cast<char*>(static_cast<const char*>(line)); *p; ++p) {
            if (*p == '.') {
                while (p[1] >= 'w' && p[1] <= 'z') ++p;
            } else if (*p >= 'a' && *p <= 'z') {
                if (p[1] == '[' && (*p == 'v' || *p == 'o' || *p == 'c')) ++p;
                else *p -= 'a' - 'A';
            }
        }
    }
    void AddLiteral(int reg, const Vector4& v)
    {
        auto* c = static_cast<ConstantData*>(Alloc::New(sizeof(ConstantData)));
        c->reg = reg;
        c->kind = 3;
        std::memcpy(&c->state, &v, sizeof v);
        constants.Add(c);
    }
    int __cdecl GetSwizzleConstant() override
    {
        if (field48 < 0) {
            field48 = GetFreeRegisters(1, PString("__swizConst"), used, false);
            if (field48 >= 0) AddLiteral(field48, {0, 1, -1, 2});
        }
        return field48;
    }
    bool __cdecl ProcessLocalConstSymbol(const VertexSymbolEntry* s, bool* taken) override
    {
        const int reg = GetFreeRegisters(1, s->name, taken, false);
        if (reg < 0) return false;
        auto* api = new VPSymbol;
        api->indexed = true;
        api->number = reg;
        s->api = api;
        if (!(s->hint & 1)) AddLiteral(reg, Value(*s));
        return true;
    }
    void __cdecl LoadProgramMatrices() const override;
};
JET_LAYOUT32(sizeof(VertexProgramOpenGLNV) == 0xcc);

void __cdecl VertexProgramOpenGLNV::LoadProgramMatrices() const
{
    constexpr GLenum targets[] = {0x8629, GL_MODELVIEW, GL_PROJECTION, GL_TEXTURE, GL_NONE, 0x8630};
    for (unsigned i = 0; i < matrixConstants.count; ++i) {
        const auto& c = *matrixConstants.data[i];
        if (c.field18 - c.field14 == 3) {
            GLenum target = targets[c.state - 12];
            if (c.state == 17) target += c.lightIndex;
            nv.track(vertexTarget, c.reg, target, 0x862a + c.field0c);
            continue;
        }
        Matrix4 m;
        if (c.state == 12 || c.state == 14) {
            Matrix4 model;
            if (c.state == 12) VCall<void>(owner, 0x68, 0, &model);
            VCall<void>(owner, 0x70, &m);
            VCall<void>(owner, 0x64, &m);
            if (c.state == 12) GL::MultiplyMatrix(m, model);
        } else if (c.state == 13 || c.state == 15) {
            VCall<void>(owner, c.state == 13 ? 0x68 : 0x7c, c.lightIndex, &m);
        } else continue;
        if (c.field0c == 0 || c.field0c == 1)
            for (int row = 1; row < 4; ++row)
                for (int col = 0; col < row; ++col) std::swap(m.m[row*4+col], m.m[col*4+row]);
        if (c.field0c == 1 || c.field0c == 3) m.Invert();
        nv.parameters(vertexTarget, c.reg, c.field18 - c.field14 + 1, m.m + 4*c.field14);
    }
}

namespace GL {
namespace {
const UId vertexPrograms("03070509-B0BA-40a6-9200-184C5008C16B");
struct ProgramFactory : PluginBase {
    static VertexProgramOpenGLPlugin* Find(const PString& name)
    {
        PluginType* type = nullptr;
        if (LookupPluginType(&type, vertexPrograms, name).code != 0 || !type) return nullptr;
        auto* instance = static_cast<PluginFactoryBase<VertexProgramOpenGLPlugin>*>(type)->CreateInstance();
        type->ReleaseReference();
        return instance;
    }
};

bool __cdecl SelectVertexProgram(Display* display, const Options* options)
{
    auto& name = Field<PString>(display, 0xf60);
    if ((!options || !options->Get("noNvVP")) && VCall<bool>(display, 0x268, "GL_NV_vertex_program"))
        name = PString("NVidia");
    else if (VCall<bool>(display, 0x268, "GL_ARB_vertex_program"))
        name = PString("ARB");
    else return false;
    return true;
}
}  // namespace

void RegisterVertexPrograms()
{
    new PluginFactoryOf<VertexProgramOpenGLARB, VertexProgramOpenGLPlugin>(
        PString("ARB"), UId("8D1C8160-0BEF-49d5-A8C7-62969190BB49"), vertexPrograms);
    new PluginFactoryOf<VertexProgramOpenGLNV, VertexProgramOpenGLPlugin>(
        PString("NVidia"), UId("5408788C-CDFD-492f-AE14-6470365F9686"), vertexPrograms);
}

VertexProgram* __cdecl CreateVertexProgram(Display* display, VertexType* type)
{
    if (!Field<bool>(display, 0x211)) return nullptr;
    auto* program = ProgramFactory::Find(Field<PString>(display, 0xf60));
    if (!program) return nullptr;
    if (!program->Ready()) {
        program->ReleaseReference();
        return nullptr;
    }
    program->Initialize(display, type);
    return program;
}

void InstallVertexProgramSlots(void** table)
{
    table[81] = reinterpret_cast<void*>(&CreateVertexProgram);
    table[159] = reinterpret_cast<void*>(&SelectVertexProgram);
}
}  // namespace GL
}  // namespace Jet
