// WaterSystem_7c material factories, chunk ABI and draw passes against build 61388.
// Loads the original and our module into one process, constructs one material of each class against the same fake
// manager/rendering-cache manager, and compares object state, virtual calls, vertex types and chunk creation.
//
// usage: diff_ws_u8a.exe <dir with WaterSystem_7c.dll, WaterSystem_7c_orig.dll and the Jet modules>
#include <windows.h>

#include <algorithm>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

static HMODULE mod[2];
static unsigned long long checks, bad;
static int cur = -1;
static std::map<const void*, std::string> names[2];
static int allocCount[2];
static std::vector<void*>* registering;

using NewFn = void*(__cdecl*)(unsigned);
using DeleteFn = void(__cdecl*)(void*);
static NewFn RealNew;
static DeleteFn RealDelete;

static void* __cdecl HookNew(unsigned n)
{
    void* p = RealNew(n);
    std::memset(p, 0xcd, n);
    if (registering && (n == 0x20 || n == 0x50)) registering->push_back(p);
    if (cur < 0) return p;
    char b[32];
    std::snprintf(b, sizeof b, "A%d", allocCount[cur]++);
    names[cur][p] = b;
    return p;
}

static void __cdecl HookDelete(void* p)
{
    if (cur >= 0 && p) names[cur].erase(p);
    RealDelete(p);
}

static int PatchImport(HMODULE m, const char* name, void* fn)
{
    int count = 0;
    auto* base = reinterpret_cast<unsigned char*>(m);
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
    const auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    for (auto* d = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + dir.VirtualAddress); d->Name; ++d) {
        auto* thunk = reinterpret_cast<IMAGE_THUNK_DATA*>(base + (d->OriginalFirstThunk ? d->OriginalFirstThunk
                                                                                          : d->FirstThunk));
        auto* iat = reinterpret_cast<IMAGE_THUNK_DATA*>(base + d->FirstThunk);
        for (; thunk->u1.AddressOfData; ++thunk, ++iat) {
            if (IMAGE_SNAP_BY_ORDINAL(thunk->u1.Ordinal)) continue;
            if (std::strcmp(reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + thunk->u1.AddressOfData)->Name, name))
                continue;
            DWORD old;
            VirtualProtect(&iat->u1.Function, sizeof(void*), PAGE_READWRITE, &old);
            iat->u1.Function = reinterpret_cast<uintptr_t>(fn);
            VirtualProtect(&iat->u1.Function, sizeof(void*), old, &old);
            ++count;
        }
    }
    return count;
}

static void Check(bool ok, const char* what)
{
    ++checks;
    if (!ok && ++bad <= 40) std::printf("MISMATCH %s\n", what);
}

template <class T>
static T& At(void* p, unsigned off)
{
    return *reinterpret_cast<T*>(static_cast<unsigned char*>(p) + off);
}

template <class T>
static T Func(int side, const char* name)
{
    return reinterpret_cast<T>(GetProcAddress(mod[side], name));
}

struct FakeEnvironment {
    unsigned char kernel[0x400];
    unsigned char manager[0x20];
};

static void InitEnvironment(FakeEnvironment& env)
{
    std::memset(&env, 0, sizeof env);
    *reinterpret_cast<void**>(env.manager + 8) = env.kernel;
    HMODULE rs = GetModuleHandleA("RenderSystem_7c.dll");
    using Ctor = void(__thiscall*)(void*);
    auto ctor = reinterpret_cast<Ctor>(GetProcAddress(rs, "??0RenderingCacheManager@Jet@@QAE@XZ"));
    if (ctor) ctor(env.kernel + 0x6c);
}

static void DiffBytes(const char* what, const void* a, const void* b, unsigned size, unsigned skip0 = 0,
                      unsigned skip1 = 0)
{
    const auto* pa = static_cast<const unsigned char*>(a);
    const auto* pb = static_cast<const unsigned char*>(b);
    bool ok = true;
    int badDiffs = 0;
    for (unsigned i = 0; i < size; ++i) {
        if (i >= skip0 && i < skip1) continue;
        if (pa[i] != pb[i]) {
            ok = false;
            if (++badDiffs <= 12) std::printf("  %s +0x%x: %02x != %02x\n", what, i, pa[i], pb[i]);
        }
    }
    Check(ok, what);
}

static void* Construct(int side, const char* ctorName, unsigned size, FakeEnvironment& env)
{
    using Ctor = void(__thiscall*)(void*, void*, int);
    auto ctor = Func<Ctor>(side, ctorName);
    if (!ctor) return nullptr;
    void* p = HookNew(size);
    ctor(p, env.manager, 1);  // the hidden virtual-base flag
    return p;
}

static void* VirtualChunk(void* object, unsigned slot, unsigned nv, unsigned np, unsigned ni)
{
    using Fn = void*(__cdecl*)(const void*, unsigned, unsigned, unsigned, unsigned, int, void*, int);
    auto* table = *reinterpret_cast<void* const* const*>(object);
    return reinterpret_cast<Fn>(table[slot / 4])(object, nv, np, ni, 0, 0, nullptr, 1);
}

// the {stride,pointer} pair the chunk's array slots return
struct ItemArray {
    int stride;
    void* data;
};

static ItemArray ChunkyArray(void* chunk, unsigned slot, int type)
{
    using Fn = void(__cdecl*)(const void*, ItemArray*, int, int);
    ItemArray out{0, nullptr};
    auto* table = *reinterpret_cast<void* const* const*>(chunk);
    reinterpret_cast<Fn>(table[slot / 4])(chunk, &out, type, 0);
    return out;
}

static bool OwnedBy(int side, const void* address)
{
    HMODULE owner = nullptr;
    return address && GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                         static_cast<const char*>(address), &owner) && owner == mod[side];
}

static bool MatchesImport(int side, void* entry, const char* module, const char* name)
{
    auto* target = reinterpret_cast<void*>(GetProcAddress(GetModuleHandleA(module), name));
    if (!entry || !target) return false;
    if (entry == target) return true;
    return OwnedBy(side, entry) && At<unsigned short>(entry, 0) == 0x25ff && *At<void**>(entry, 2) == target;
}

static bool MaterialTables(int side, void* object, const std::string& type, unsigned size)
{
    struct TypeDescriptor {
        void* vptr;
        void* spare;
        char name[1];
    };
    struct Locator {
        unsigned signature, offset, constructorDisplacement;
        const TypeDescriptor* descriptor;
        const void* hierarchy;
    };
    const unsigned reference = size - 8;
    const std::string vbName = "??_8" + type + "@Jet@@7B@";
    const auto* vbtable = At<const unsigned*>(object, 4);
    const bool validBase = vbtable && vbtable == Func<const unsigned*>(side, vbName.c_str()) &&
                           vbtable[0] == 0 && vbtable[1] == reference - 4 && At<int>(object, reference - 4) == 0;
    Check(validBase, vbName.c_str());
    auto locator = [&](const char* base, unsigned offset) -> const Locator* {
        const std::string symbol = "??_7" + type + "@Jet@@6B" + base + "@1@@";
        auto** table = At<void**>(object, offset);
        const bool bound = OwnedBy(side, table) && table == Func<void**>(side, symbol.c_str());
        Check(bound, symbol.c_str());
        if (!bound) return nullptr;
        const auto* info = static_cast<const Locator*>(table[-1]);
        const bool valid = OwnedBy(side, info) && info->signature == 0 && info->offset == offset &&
                           info->constructorDisplacement == (offset ? 4u : 0u) && OwnedBy(side, info->descriptor) &&
                           info->descriptor->name == ".?AV" + type + "@Jet@@" && OwnedBy(side, info->hierarchy);
        Check(valid, (symbol + " RTTI locator").c_str());
        return valid ? info : nullptr;
    };
    const auto* primary = locator("Material", 0);
    const auto* secondary = locator("PluginInstance", reference);
    if (!primary || !secondary) return false;
    const bool shared = primary->descriptor == secondary->descriptor && primary->hierarchy == secondary->hierarchy;
    Check(shared, (type + " shared RTTI").c_str());
    return validBase && shared;
}

static const char* PText(const void* pstring)
{
    if (!pstring) return "(null)";
    const void* node = *static_cast<void* const*>(pstring);
    if (!node) return "(empty)";
    return reinterpret_cast<const char*>(static_cast<const unsigned char*>(node) + 0x18);
}

static bool MaterialSlots(int side, void* object, const std::string& type, unsigned size)
{
    if (!MaterialTables(side, object, type, size)) return false;
    auto** table = At<void**>(object, 0);
    bool valid = true;
    auto expect = [&](unsigned slot, const std::string& owner, const char* method, const char* signature) {
        const std::string name = "?" + std::string(method) + "@" + owner + "@Jet@@" + signature;
        const bool ok = owner == "Material" ? MatchesImport(side, table[slot], "RenderSystem_7c.dll", name.c_str())
                                            : table[slot] && table[slot] == Func<void*>(side, name.c_str());
        if (!ok) std::printf("  %s side %d slot %u\n", type.c_str(), side, slot);
        Check(ok, name.c_str());
        valid &= ok;
    };
    const std::string base = "WaterMaterial";
    const bool wave = type == "WaterMaterialFresWave";
    const bool one = type == "WaterMaterialOneTex";
    const auto& detail = wave ? type : base;
    expect(0, type, "CreateInstance", "UBAPAVMaterial@2@XZ");
    expect(3, type, "GetType", "UBAABVPString@2@XZ");
    if (valid) {
        const auto* name = reinterpret_cast<const void*(__cdecl*)(const void*)>(table[3])(object);
        const std::string symbol = "?UNDECORATED_TYPE@" + type + "@Jet@@2VPString@2@B";
        Check(name == Func<void*>(side, symbol.c_str()) && PText(name) == type, symbol.c_str());
    }
    expect(5, base, "CreateGeometryChunk", "UBAPAVGeometryChunk@2@IIIIW4GeometryType@Material@2@PAVGeometryChunkCreateHint@2@@Z");
    expect(22, one ? "Material" : type, "IsLoaded", "UBA?AV?$ResultClass@$1?results@Material@Jet@@2QBUResultTable@2@BW4Results@Material@Jet@@@2@XZ");
    expect(23, type, "Initialize", "UAE_NPBVResourceDatabase@2@PBVWaterManagerConfig@2@PAVFrameAnimation@2@PAVWaterTextureAnimation@2@H@Z");
    expect(24, type, "SetReflectionType", "UAE_NH@Z");
    expect(25, type, "GetReflectionType", "UBEHXZ");
    expect(26, detail, "SetDetailAnim", "UAEX_N@Z");
    expect(27, detail, "GetDetailAnim", "UBE_NXZ");
    expect(28, type, "SetScaleNormXY", "UAEXM@Z");
    expect(29, type, "GetScaleNormXY", "UBEMXZ");
    expect(30, wave || type == "WaterOceanMaterial" ? type : base, "Update", "UAEXM@Z");
    expect(31, one ? base : type, "SetRefractiveIndex", "UAEXM@Z");
    expect(32, detail, "SetWaterColor", "UAEXABVColor@2@@Z");
    expect(33, base, "GetWaterColor", "UBEABVColor@2@XZ");
    expect(34, base, "SetAmbientColor", "UAEXABVColor@2@@Z");
    expect(35, base, "GetAmbientColor", "UBEABVColor@2@XZ");
    expect(36, base, "SetLightDir", "UAEXABVVector3@2@@Z");
    expect(37, base, "GetLightDir", "UBEABVVector3@2@XZ");
    expect(38, base, "SetLightColor", "UAEXABVColor@2@@Z");
    expect(39, base, "GetLightColor", "UBEABVColor@2@XZ");
    expect(40, detail, "SetUVScrollVelocity", "UAEXVVector2@2@@Z");
    expect(41, detail, "GetUVScrollVelocity", "UBE?AVVector2@2@XZ");
    expect(42, detail, "EnableDetailAnimInterpolation", "UAEX_N@Z");
    expect(43, base, "SetReflectEyeVector", "UAEX_N@Z");
    expect(44, base, "IsReflectEyeVector", "UBE_NXZ");
    expect(45, base, "GetUseVertexProgram", "UAE_NXZ");
    expect(46, type, "CreateGeometryChunk", "UBAPAVGeometryChunk@2@IIIIW4GeometryType@Material@2@PAVGeometryChunkCreateHint@2@_N@Z");
    expect(47, base, "InitInstance", "UBEXAAV12@@Z");
    return valid;
}

// Observe the objects registered by the module entry, not copies constructed by this test.
static std::map<void**, void*> factories[2];
static std::vector<const char*> programs[2];

static void RecordProgram(const void* name, const char* text, bool vertex)
{
    const char* expected[]{"vsWaterMat", "vsWaterTexInterp", "psWaterMatWaveAnim", "psWaterMatWaveAnimRefl",
                           "psWaterMatWaveRefl", "psWaterMatInterp"};
    const auto index = programs[cur].size();
    Check(index < 6 && vertex == (index < 2), "water program manager and order");
    if (index >= 6) return;
    const std::string symbol = "?" + std::string(expected[index]) + "@WaterMaterial@Jet@@2VPString@2@B";
    auto* registered = Func<void**>(cur, symbol.c_str());
    Check(registered && *registered == *static_cast<void* const*>(name), symbol.c_str());
    programs[cur].push_back(text);
}

static void CheckPlugin(int side, void* factory, const std::string& type, bool animation)
{
    const std::string symbol = (animation ? "?ANIM_NAME@" : "?MANAGER_NAME@") + type + "@Jet@@2VPString@2@B";
    auto* name = Func<void**>(side, symbol.c_str());
    Check(name && *name == At<void*>(factory, 0x14), symbol.c_str());
    auto** table = At<void**>(factory, 0);
    Check(OwnedBy(side, table) && OwnedBy(side, table[3]), "local plugin factory");
    void* library = HookNew(0xc);
    At<int>(library, 8) = 1;
    At<void*>(factory, 0x18) = library;
    void* plugin = reinterpret_cast<void*(__cdecl*)(void*)>(table[3])(factory);
    Check(plugin && At<void*>(plugin, 8) == factory && At<int>(library, 8) == 2, "plugin assignment");
    if (!plugin) return;
    auto** slots = At<void**>(plugin, 0);
    const std::string primary = "??_7" + type + "@Jet@@6B" + (animation ? "WaterAnimation" : "WaterManager") + "@1@@";
    Check(slots == Func<void**>(side, primary.c_str()), primary.c_str());
    if (animation) {
        Check(!reinterpret_cast<void*(__cdecl*)(void*, unsigned)>(slots[2])(plugin, 0), "PN has no XY frame");
    } else {
        Check(!reinterpret_cast<void*(__thiscall*)(void*)>(slots[7])(plugin), "no material before Initialize");
        reinterpret_cast<void(__thiscall*)(void*, float)>(slots[4])(plugin, 2.5f);
        Check(reinterpret_cast<float(__thiscall*)(void*)>(slots[5])(plugin) == 2.5f, "manager scale dispatch");
        Check(reinterpret_cast<int(__thiscall*)(void*)>(slots[3])(plugin) == 1, "manager reflection without material");
    }
    const auto offset = At<unsigned*>(plugin, 4)[1] + 4;
    auto* reference = static_cast<unsigned char*>(plugin) + offset;
    const std::string secondary = "??_7" + type + "@Jet@@6BPluginInstance@1@@";
    Check(At<void**>(reference, 0) == Func<void**>(side, secondary.c_str()), secondary.c_str());
    reinterpret_cast<void(__cdecl*)(void*)>(At<void**>(reference, 0)[0])(reference);
    Check(At<int>(library, 8) == 1, "plugin destruction releases library");
}

static void RegisterFactories()
{
    for (int side : {1, 0}) {
        cur = side;
        PatchImport(mod[side], "?RegisterBuiltInPrograms@VertexProgramManager@Jet@@SAXABVPString@2@PBD@Z",
                    reinterpret_cast<void*>(+[](const void* n, const char* p) { RecordProgram(n, p, true); }));
        PatchImport(mod[side], "?RegisterBuiltInPrograms@TextureCombinerManager@Jet@@SAXABVPString@2@PBD@Z",
                    reinterpret_cast<void*>(+[](const void* n, const char* p) { RecordProgram(n, p, false); }));
        auto entry = Func<void(__cdecl*)()>(side, "JetGetPluginsWaterSystem");
        Check(OwnedBy(side, reinterpret_cast<void*>(entry)), "local JetGetPluginsWaterSystem");
        if (!entry) continue;
        std::vector<void*> objects;
        registering = &objects;
        entry();
        registering = nullptr;
        Check(objects.size() == 7, "four materials, animation and two managers");
        if (objects.size() == 7) {
            for (int i = 0; i < 4; ++i) factories[side][At<void**>(objects[i], 0)] = objects[i];
            CheckPlugin(side, objects[4], "WaterAnimationPN", true);
            CheckPlugin(side, objects[5], "WaterManagerOceanSim", false);
            CheckPlugin(side, objects[6], "WaterManagerGeneric", false);
        }
        Check(programs[side].size() == 6, "six built-in water programs");
    }
    cur = -1;
    if (programs[0].size() == 6 && programs[1].size() == 6)
        for (int i = 0; i < 6; ++i)
            Check(programs[0][i] && programs[1][i] && std::strcmp(programs[0][i], programs[1][i]) == 0,
                  "water program text");
}

static void* FactoryMaterial(int side, const std::string& type, FakeEnvironment& env)
{
    const std::string plugin = type + "Plugin";
    const std::string createName = "?CreateInstance@" + plugin + "@Jet@@UBAPAVMaterial@2@PAVMaterialManager@2@PAVRenderKernel@2@@Z";
    auto* create = Func<void*>(side, createName.c_str());
    auto** table = Func<void**>(side, ("??_7" + plugin + "@Jet@@6B@").c_str());
    Check(table && create && table[5] == create, createName.c_str());
    void* factory = factories[side][table];
    Check(factory != nullptr, plugin.c_str());
    if (!factory || !table || !create) return nullptr;
    auto** live = At<void**>(factory, 0);
    Check(live == table && live[5] == create, "factory CreateInstance slot");
    if (live != table || live[5] != create) return nullptr;
    auto* uid = Func<void*>(side, ("?uid@" + type + "@Jet@@2VUId@2@B").c_str());
    Check(uid && !std::memcmp(&At<unsigned>(factory, 4), uid, 16), "factory UID");
    Check(live[4] == Func<void*>(side, ("?IsSupported@" + plugin + "@Jet@@UAA_NPAVDisplay@2@AAVPString@2@@Z").c_str()),
          "factory IsSupported slot");
    alignas(void*) unsigned char display[0x220]{};
    void* fallback = nullptr;
    auto supported = reinterpret_cast<bool(__cdecl*)(void*, void*, void*)>(live[4]);
    Check(supported(factory, display, &fallback) == (type == "WaterMaterialFresWave" || type == "WaterMaterialOneTex"),
          "factory without program support");
    display[0x211] = display[0x212] = 1;
    Check(supported(factory, display, &fallback), "factory with program support");
    const bool add = MatchesImport(side, live[0], "Kernel_7c.dll", "?AddReference@PluginType@Jet@@UBAXXZ");
    Check(add, "factory AddReference slot");
    Check(MatchesImport(side, live[1], "Kernel_7c.dll", "?ReleaseReference@PluginType@Jet@@UBAXXZ"),
          "factory ReleaseReference slot");
    Check(MatchesImport(side, live[3], "RenderSystem_7c.dll", "?CreateInstance@MaterialPlugin@Jet@@MBAPAVMaterial@2@XZ"),
          "factory bare CreateInstance slot");
    if (!add) return nullptr;
    void* library = HookNew(0xc);
    At<int>(library, 8) = 1;
    At<void*>(factory, 0x18) = library;
    reinterpret_cast<void(__cdecl*)(void*)>(live[0])(factory);
    Check(At<int>(library, 8) == 2, "factory retains library");
    reinterpret_cast<void(__cdecl*)(void*)>(live[1])(factory);
    Check(At<int>(library, 8) == 1, "factory releases library");
    Check(!reinterpret_cast<void*(__cdecl*)(void*)>(live[3])(factory), "bare factory produces no material");
    struct FactoryDisplay {
        void** table;
        void* registered;
        int stages;
    };
    static void* displaySlots[0x120 / 4]{};
    static FactoryDisplay displays[2]{{displaySlots}, {displaySlots}};
    displaySlots[0x38 / 4] = reinterpret_cast<void*>(+[](FactoryDisplay* d, void* vertexType, int a, int b) {
        Check(vertexType && !a && !b, "factory vertex registration");
        d->registered = vertexType;
    });
    displaySlots[0x11c / 4] = reinterpret_cast<void*>(+[](FactoryDisplay* d, int index, void* color, void* alpha) -> void* {
        Check(!index && color && alpha, "stage zero attempted before stage one");
        ++d->stages;
        return nullptr;
    });
    auto& active = At<void*>(env.kernel, 0x7c);
    void* previous = active;
    active = &displays[side];
    using Create = void*(__cdecl*)(const void*, void*, void*);
    void* material = reinterpret_cast<Create>(live[5])(factory, env.manager, env.kernel);
    active = previous;
    Check(material && At<void*>(material, 8) == factory && At<int>(library, 8) == 2, "factory assignment");
    if (material) {
        using Type = const void*(__cdecl*)(void*);
        auto* typeName = reinterpret_cast<Type>(At<void**>(material, 0)[3])(material);
        Check(typeName && *static_cast<void* const*>(typeName) == At<void*>(factory, 0x14),
              "factory and material type agree");
        if (type == "WaterMaterialFresWave") {
            Check(At<void*>(material, 0x180) == &At<void*>(factory, 0x28), "factory owns FresWave stages");
            Check(displays[side].registered == At<void*>(factory, 0x24) && displays[side].stages == 5,
                  "independent FresWave stage groups after stage zero failures");
            void* chunk = VirtualChunk(material, 0xb8, 5, 2, 6);
            Check(chunk != nullptr, "FresWave program chunk");
            if (chunk) {
                using VertexType = void*(__cdecl*)(void*, int);
                void* stream = reinterpret_cast<VertexType>(At<void**>(chunk, 0)[41])(chunk, 0);
                Check(stream && stream == At<void*>(material, 0x19c), "FresWave program stream dispatch");
            }
        }
    }
    return material;
}

static void CheckFresWaveStages(FakeEnvironment& env)
{
    struct StageDisplay {
        void** table;
        int live;
        std::vector<unsigned> operands;
    };
    void* slots[0x128 / 4]{};
    slots[0x38 / 4] = reinterpret_cast<void*>(+[](StageDisplay*, void* type, int, int) {
        Check(type != nullptr, "FresWave stage vertex registration");
    });
    slots[0x11c / 4] = reinterpret_cast<void*>(+[](StageDisplay* d, int index, void* color, void* alpha) {
        ++d->live;
        d->operands.push_back(index);
        for (void* args : {color, alpha}) {
            // TextureArgs: compare the operation and sources, not TexArg's three padding bytes.
            for (unsigned offset : {0, 4, 8, 0x3c, 0x40}) d->operands.push_back(At<unsigned>(args, offset));
            for (unsigned offset = 0xc; offset < 0x3c; offset += 12) {
                d->operands.push_back(At<unsigned char>(args, offset));
                d->operands.push_back(At<unsigned>(args, offset + 4));
                d->operands.push_back(At<unsigned>(args, offset + 8));
            }
        }
        return color;
    });
    slots[0x124 / 4] = reinterpret_cast<void*>(+[](StageDisplay* d, void*) { --d->live; });
    StageDisplay displays[2]{{slots}, {slots}};
    auto& active = At<void*>(env.kernel, 0x7c);
    void* saved = active;
    for (int side : {1, 0}) {
        active = &displays[side];
        alignas(void*) unsigned char factory[0x50];
        using Lifetime = void(__thiscall*)(void*);
        using Create = void(__thiscall*)(void*, void*);
        Func<Lifetime>(side, "??0WaterMaterialFresWavePlugin@Jet@@QAE@XZ")(factory);
        Func<Create>(side, "?CreatePluginResources@WaterMaterialFresWavePlugin@Jet@@IBEXPAVRenderKernel@2@@Z")(
            factory, env.kernel);
        Check(displays[side].live == 10, "FresWave stage pairs");
        Func<Lifetime>(side, "??1WaterMaterialFresWavePlugin@Jet@@UAE@XZ")(factory);
        Check(displays[side].live == 0, "FresWave releases all stages");
    }
    active = saved;
    Check(displays[0].operands == displays[1].operands, "FresWave color and alpha texture operands");
}

struct MaterialDisplay {
    void** table;
    int detailQueries;
};

static bool __cdecl NoCapability(MaterialDisplay* display, int feature)
{
    if (feature == 0x1c) ++display->detailQueries;
    return false;
}

static void CheckLoaded(void* object, bool wave)
{
    using Loaded = int*(__cdecl*)(const void*, int*);
    auto loaded = reinterpret_cast<Loaded>(At<void**>(object, 0)[22]);
    auto expect = [&](int expected) {
        int result = -1;
        Check(loaded(object, &result) == &result && result == expected, "material IsLoaded");
    };
    void* missingSlots[4]{};
    void* readySlots[4]{};
    missingSlots[3] = reinterpret_cast<void*>(+[](const void*) { return false; });
    readySlots[3] = reinterpret_cast<void*>(+[](const void*) { return true; });
    void** missing = missingSlots;
    void** ready = readySlots;
    auto& detail = At<void*>(object, wave ? 0x184 : 0xe4);
    expect(wave ? 4 : 0);
    detail = &missing;
    expect(wave ? 4 : 0);
    if (wave) {
        detail = &ready;
        expect(0);
        auto& reflection = At<void*>(object, 0x188);
        reflection = &missing;
        expect(4);
        reflection = &ready;
        expect(0);
        reflection = nullptr;
    }
    detail = nullptr;
}

static void CheckChunkPipe(void* material)
{
    struct Pipe {
        void** table;
        int flushed;
        int pipe;
        void* display;
        void* view;
        int flushedSize;
        unsigned char reserved[8];
        void* chunks[256];
        void* lights[256];
        void* matrices[256];
        void* materials[32];
        int count;
        int sizes[32];
    };
    static_assert(offsetof(Pipe, count) == 0xca0);
    void* slots[10]{};
    slots[9] = reinterpret_cast<void*>(+[](Pipe* cache, int index, void* display, void* view) {
        ++cache->flushed;
        cache->pipe = index;
        cache->display = display;
        cache->view = view;
        if (index == 1) cache->flushedSize = cache->sizes[index];
    });
    Pipe cache{slots};
    // Keep an unrelated pipe live so a hard-coded flush of pipe zero cannot pass.
    cache.count = 1;
    cache.materials[0] = &cache;
    cache.sizes[0] = 1;
    auto& owner = At<void*>(material, 0x9c);
    void* saved = owner;
    owner = &cache;
    using CacheChunk = void(__cdecl*)(void*, void*, void*, void*, void*, void*);
    auto add = reinterpret_cast<CacheChunk>(At<void**>(material, 0)[14]);
    int displayToken, viewToken, chunks[9], lights[9], matrices[9];
    for (int index = 0; index < 9; ++index) {
        add(material, &displayToken, &viewToken, chunks + index, lights + index, matrices + index);
        const int offset = 8 + index % 8;
        Check(cache.count == 2 && cache.materials[1] == material && cache.sizes[1] == index % 8 + 1,
              "CacheChunk pipe owner and length");
        Check(cache.chunks[offset] == chunks + index && cache.lights[offset] == lights + index &&
              cache.matrices[offset] == matrices + index, "CacheChunk pipe payload");
        Check(cache.flushed == index / 8, "CacheChunk flush only on overflow");
    }
    Check(cache.pipe == 1 && cache.flushedSize == 8 && cache.display == &displayToken && cache.view == &viewToken,
          "FlushPipe arguments and size before reuse");
    Check(cache.materials[0] == &cache && cache.sizes[0] == 1 && !cache.chunks[0], "CacheChunk preserves other pipes");
    owner = saved;
}

static void CheckWaterDraws(void* objects[2], bool wave);

static void CheckFresWaveClone(int side, void* material, void* destination, FakeEnvironment& env)
{
    static void* target;
    static void* added;
    target = destination;
    added = nullptr;
    void* manager[5]{};
    manager[4] = reinterpret_cast<void*>(+[](void*, void* p) { added = p; });
    At<void**>(env.manager, 0) = manager;
    PatchImport(mod[side], "?CreateInstance@Material@Jet@@SAPAV12@ABVUId@2@PAVMaterialManager@2@@Z",
                reinterpret_cast<void*>(+[](const void* id, void* owner) {
                    Check(id == Func<const void*>(cur, "?uid@WaterMaterialFresWave@Jet@@2VUId@2@B") &&
                              owner == At<void*>(target, 0x98), "FresWave clone factory request");
                    return target;
                }));
    int vb[]{0, 4};
    struct {
        void* primary;
        int* offsets;
        void* secondary;
        int refs;
    } combiner{nullptr, vb, nullptr, 1};
    At<void*>(material, 0x174) = &combiner;
    At<int>(material, 0x1ac) = 101;
    auto create = reinterpret_cast<void*(__cdecl*)(void*)>(At<void**>(material, 0)[0]);
    Check(create(material) == destination && added == destination, "FresWave clone registration");
    Check(At<void*>(destination, 0x174) == &combiner && combiner.refs == 2, "clone retains texture combiner");
    Check(At<int>(destination, 0x1ac) == 101, "clone preserves target frame");
    At<void*>(material, 0x174) = At<void*>(destination, 0x174) = At<void*>(destination, 0x100) = nullptr;
    At<void**>(env.manager, 0) = nullptr;
}

static void MaterialScenario(FakeEnvironment& env, bool wave)
{
    const std::string type = wave ? "WaterMaterialFresWave" : "WaterMaterialOneTex";
    const unsigned size = wave ? 0x21c : 0xf4;
    void* stages[10]{};
    void* objects[2]{};
    for (int side : {1, 0}) {
        cur = side;
        void* direct;
        if (wave) {
            using Ctor = void(__thiscall*)(void*, void*, void**, int);
            auto ctor = Func<Ctor>(side, "??0WaterMaterialFresWave@Jet@@QAE@PAVMaterialManager@1@PAPAX@Z");
            direct = ctor ? HookNew(size) : nullptr;
            if (direct) ctor(direct, env.manager, stages, 1);
        } else {
            direct = Construct(side, "??0WaterMaterialOneTex@Jet@@QAE@PAVMaterialManager@1@@Z", size, env);
        }
        Check(direct != nullptr, "material constructor");
        if (direct) MaterialSlots(side, direct, type, size);
        void* object = FactoryMaterial(side, type, env);
        Check(object != nullptr, type.c_str());
        if (!object || !MaterialSlots(side, object, type, size)) continue;
        auto** table = At<void**>(object, 0);
        alignas(void*) unsigned char config[0x160]{};
        alignas(void*) unsigned char frame[0x18]{}, textures[0x18]{};
        At<float>(textures, 0xc) = 1.0f;
        void* displaySlots[8]{};
        displaySlots[7] = reinterpret_cast<void*>(&NoCapability);
        MaterialDisplay display{displaySlots, 0};
        auto& activeDisplay = At<void*>(env.kernel, 0x7c);
        void* savedDisplay = activeDisplay;
        activeDisplay = &display;
        using Lifetime = void(__thiscall*)(void*);
        Func<Lifetime>(side, "??0WaterManagerConfig@Jet@@QAE@XZ")(config);
        using Init = bool(__thiscall*)(void*, const void*, const void*, void*, void*, int);
        bool initialized = reinterpret_cast<Init>(table[23])(object, nullptr, config, frame, textures, 0);
        Func<Lifetime>(side, "??1WaterManagerConfig@Jet@@QAE@XZ")(config);
        activeDisplay = savedDisplay;
        Check(display.detailQueries == (wave ? 1 : 0), "material detail capability");
        Check(initialized && table == At<void**>(object, 0), "material Initialize");
        if (!initialized || !MaterialSlots(side, object, type, size)) continue;
        objects[side] = object;
        if (wave && direct) CheckFresWaveClone(side, object, direct, env);
        CheckLoaded(object, wave);
        CheckChunkPipe(object);

        alignas(void*) unsigned char manager[0x190]{};
        At<void*>(manager, 0x16c) = object;
        using SetFloat = void(__thiscall*)(void*, float);
        using GetFloat = float(__thiscall*)(const void*);
        Func<SetFloat>(side, "?SetScaleNormXY@WaterManagerGeneric@Jet@@UAEXM@Z")(manager, 2.75f);
        Check(reinterpret_cast<GetFloat>(table[29])(object) == (wave ? 2.75f : 1.0f), "manager scale dispatch");
        Func<SetFloat>(side, "?Update@WaterManagerGeneric@Jet@@UAEXM@Z")(manager, 0.25f);
        if (wave) Check(At<float>(object, 0x1b4) == 0.75f, "manager update dispatch");
        using SetBool = void(__thiscall*)(void*, bool);
        using GetBool = bool(__thiscall*)(const void*);
        reinterpret_cast<SetBool>(table[43])(object, true);
        Check(reinterpret_cast<GetBool>(table[44])(object) && reinterpret_cast<GetBool>(table[45])(object),
              "inherited material flags");

        using Create = void*(__cdecl*)(const void*, unsigned, unsigned, unsigned, unsigned, int, void*);
        for (void* chunk : {VirtualChunk(object, 0xb8, 5, 2, 6),
                            reinterpret_cast<Create>(table[5])(object, 5, 2, 6, 0, 0, nullptr)}) {
            Check(chunk != nullptr, "material chunk");
            if (!chunk) continue;
            const ItemArray positions = ChunkyArray(chunk, 0xc4, 1);
            Check(positions.data && positions.stride == (wave ? 0x28 : 0x20), "material chunk positions");
        }
        if (wave) {
            Check(At<unsigned>(object, 0x1bc) == 0x3ca727ae, "FresWave initial refractive term");
            At<unsigned char>(object, 0x1b0) = 0x10;
            reinterpret_cast<SetBool>(table[42])(object, true);
            Check(At<unsigned char>(object, 0x1b0) == 0x10, "FresWave interpolation requires stage zero");
            const unsigned color[] = {0x7f800123, 0, 0, 0x7f800456};
            using SetColor = void(__thiscall*)(void*, const void*);
            reinterpret_cast<SetColor>(table[32])(object, color);
            Check(At<unsigned>(object, 0xa4) == 0x7fc00123 && At<unsigned>(object, 0x80) == 0x7fc00456,
                  "FresWave color and opacity");
        }
    }
    cur = -1;
    if (objects[0] && objects[1]) CheckWaterDraws(objects, wave);
    if (objects[0] && objects[1])
        DiffBytes("material colors and lighting", &At<float>(objects[0], 0xa4), &At<float>(objects[1], 0xa4), 0x3c);
}

static void BumpScenario(FakeEnvironment& env)
{
    using Ctor = void(__thiscall*)(void*, void*, int);
    using SetF = void(__thiscall*)(void*, float);
    using GetF = float(__thiscall*)(const void*);
    using SetB = void(__thiscall*)(void*, bool);
    using SetRefl = char(__thiscall*)(void*, int);
    using GetRefl = int(__thiscall*)(const void*);
    using EqualsF = bool(__cdecl*)(const void*, const void*);

    void* object[2] = {nullptr, nullptr};
    for (int s = 0; s < 2; ++s) {
        cur = s;
        std::printf("  bump ctor %d\n", s);
        object[s] = Construct(s, "??0WaterBumpMaterial@Jet@@QAE@PAVMaterialManager@1@@Z", 0x138, env);
        void* made = FactoryMaterial(s, "WaterBumpMaterial", env);
        Check(made && MaterialSlots(s, made, "WaterBumpMaterial", 0x138), "Bump factory material");
        Check(object[s] != nullptr, "Bump ctor");
    }
    cur = -1;
    if (!object[0] || !object[1]) return;
    for (int side : {0, 1})
        if (!MaterialSlots(side, object[side], "WaterBumpMaterial", 0x138)) return;
    std::printf("  bump diff\n");
    for (int s = 0; s < 2; ++s) {
        using InitFn = char(__thiscall*)(void*, const void*, const void*, void*, void*, int);
        Check(Func<InitFn>(s, "?Initialize@WaterBumpMaterial@Jet@@UAE_NPBVResourceDatabase@2@PBVWaterManagerConfig@2@PAVFrameAnimation@2@PAVWaterTextureAnimation@2@H@Z")(
                  object[s], nullptr, nullptr, nullptr, nullptr, 0) == 0,
              "Bump Initialize false");
    }
    DiffBytes("Bump object", object[0], object[1], 0x130, 0, 8);
    std::printf("  bump setters\n");

    for (int s = 0; s < 2; ++s) {
        cur = s;
        std::printf("  s%d scale\n", s);
        Func<SetF>(s, "?SetScaleNormXY@WaterBumpMaterial@Jet@@UAEXM@Z")(object[s], 2.75f);
        std::printf("  s%d refr\n", s);
        Func<SetF>(s, "?SetRefractiveIndex@WaterBumpMaterial@Jet@@UAEXM@Z")(object[s], 1.5f);
        std::printf("  s%d interp\n", s);
        Func<SetB>(s, "?EnableTextureInterpolation@WaterBumpMaterial@Jet@@QAEX_N@Z")(object[s], true);
        std::printf("  s%d refl\n", s);
        Func<SetRefl>(s, "?SetReflectionType@WaterBumpMaterial@Jet@@UAE_NH@Z")(object[s], 3);
    }
    DiffBytes("Bump after setters", object[0], object[1], 0x130, 0, 8);
    for (int s = 0; s < 2; ++s) {
        Check(Func<GetF>(s, "?GetScaleNormXY@WaterBumpMaterial@Jet@@UBEMXZ")(object[s]) == 2.75f, "Bump scale read");
        Check(Func<GetRefl>(s, "?GetReflectionType@WaterBumpMaterial@Jet@@UBEHXZ")(object[s]) == 1, "Bump reflection");
        Check(Func<EqualsF>(s, "?Equals@WaterBumpMaterial@Jet@@QBA_NABV12@@Z")(object[s], object[s]) != false,
              "Bump self equals");
    }
    // slot 48 CreateVertexType; compare the vertex type object it makes
    void* vtype[2] = {nullptr, nullptr};
    for (int s = 0; s < 2; ++s) {
        cur = s;
        using CreateFn = void(__thiscall*)(void*);
        auto* table = *reinterpret_cast<void* const* const*>(object[s]);
        reinterpret_cast<CreateFn>(table[0xc0 / 4])(object[s]);
        vtype[s] = At<void*>(object[s], 0x110);
        Check(vtype[s] != nullptr, "Bump vertex type");
    }
    cur = -1;
    for (int s = 0; s < 2; ++s) {
        Check(vtype[s] && At<int>(vtype[s], 8) == 99, "Bump vertex type id");
        Check(vtype[s] && At<unsigned>(vtype[s], 0xc) == 1, "Bump vertex stream count");
        void* streams = vtype[s] ? At<void*>(vtype[s], 0x10) : nullptr;
        Check(streams && *reinterpret_cast<unsigned*>(streams) == 0x18, "Bump vertex stride");
        Check(streams && *reinterpret_cast<unsigned*>(static_cast<unsigned char*>(streams) + 8) == 3,
              "Bump vertex items");
    }

    // slot 46 CreateGeometryChunk, then the position/normal/texcoord array views
    void* chunk[2] = {nullptr, nullptr};
    for (int s = 0; s < 2; ++s) {
        cur = s;
        std::printf("chunk %d...\n", s); std::fflush(stdout);
        chunk[s] = VirtualChunk(object[s], 0xb8, 5, 2, 6);
        Check(chunk[s] != nullptr, "Bump chunk");
    }
    cur = -1;
    if (chunk[0] && chunk[1]) {
        for (int type : {1, 2, 15}) {
            std::printf("  bump array %d\n", type);
            const ItemArray a = ChunkyArray(chunk[0], 0xc4, type);
            const ItemArray b = ChunkyArray(chunk[1], 0xc4, type);
            Check(a.stride == b.stride && a.stride == 0x18, "Bump chunk stride");
            Check((a.data != nullptr) == (b.data != nullptr), "Bump chunk array");
        }
        for (int off : {0x1c, 0x20, 0x24, 0x28, 0x38, 0x3c})
            Check(At<unsigned>(chunk[0], off) == At<unsigned>(chunk[1], off), "Bump chunk counts");
    }
}

static void OceanScenario(FakeEnvironment& env)
{
    using SetF = void(__thiscall*)(void*, float);
    using GetF = float(__thiscall*)(const void*);
    using SetB = void(__thiscall*)(void*, bool);
    using WaveF = void(__thiscall*)(void*, float, float, float);
    using UpdateF = void(__thiscall*)(void*, float);
    using SetRefl = char(__thiscall*)(void*, int);
    using GetRefl = int(__thiscall*)(const void*);
    using EqualsF = bool(__cdecl*)(const void*, const void*);

    void* object[2] = {nullptr, nullptr};
    for (int s = 0; s < 2; ++s) {
        cur = s;
        std::printf("  ocean ctor %d\n", s);
        object[s] = Construct(s, "??0WaterOceanMaterial@Jet@@QAE@PAVMaterialManager@1@@Z", 0x174, env);
        void* made = FactoryMaterial(s, "WaterOceanMaterial", env);
        Check(made && MaterialSlots(s, made, "WaterOceanMaterial", 0x174), "Ocean factory material");
        Check(object[s] != nullptr, "Ocean ctor");
    }
    cur = -1;
    if (!object[0] || !object[1]) return;
    for (int side : {0, 1})
        if (!MaterialSlots(side, object[side], "WaterOceanMaterial", 0x174)) return;
    std::printf("  ocean diff\n");
    for (int s = 0; s < 2; ++s) {
        using InitFn = char(__thiscall*)(void*, const void*, const void*, void*, void*, int);
        Check(Func<InitFn>(s, "?Initialize@WaterOceanMaterial@Jet@@UAE_NPBVResourceDatabase@2@PBVWaterManagerConfig@2@PAVFrameAnimation@2@PAVWaterTextureAnimation@2@H@Z")(
                  object[s], nullptr, nullptr, nullptr, nullptr, 0) == 0,
              "Ocean Initialize false");
    }
    DiffBytes("Ocean object", object[0], object[1], 0x16c, 0, 8);
    std::printf("  ocean setters\n");

    for (int s = 0; s < 2; ++s) {
        cur = s;
        Func<SetF>(s, "?SetScaleNormXY@WaterOceanMaterial@Jet@@UAEXM@Z")(object[s], 1.25f);
        Func<SetF>(s, "?SetRefractiveIndex@WaterOceanMaterial@Jet@@UAEXM@Z")(object[s], 1.1f);
        Func<SetB>(s, "?EnableTextureInterpolation@WaterOceanMaterial@Jet@@QAEX_N@Z")(object[s], false);
        Func<WaveF>(s, "?SetWaveAttributes@WaterOceanMaterial@Jet@@QAEXMMM@Z")(object[s], 1.0f, 2.0f, 3.0f);
        Func<UpdateF>(s, "?Update@WaterOceanMaterial@Jet@@UAEXM@Z")(object[s], 0.5f);
        Func<SetRefl>(s, "?SetReflectionType@WaterOceanMaterial@Jet@@UAE_NH@Z")(object[s], 2);
    }
    DiffBytes("Ocean after setters", object[0], object[1], 0x16c, 0, 8);
    for (int s = 0; s < 2; ++s) {
        Check(Func<GetF>(s, "?GetScaleNormXY@WaterOceanMaterial@Jet@@UBEMXZ")(object[s]) == 1.25f, "Ocean scale read");
        Check(Func<GetRefl>(s, "?GetReflectionType@WaterOceanMaterial@Jet@@UBEHXZ")(object[s]) == 1, "Ocean reflection");
        Check(Func<EqualsF>(s, "?Equals@WaterOceanMaterial@Jet@@QBA_NABV12@@Z")(object[s], object[s]) != false,
              "Ocean self equals");
    }
    void* vtype[2] = {nullptr, nullptr};
    for (int s = 0; s < 2; ++s) {
        cur = s;
        using CreateFn = void(__thiscall*)(void*);
        auto* table = *reinterpret_cast<void* const* const*>(object[s]);
        reinterpret_cast<CreateFn>(table[0xc0 / 4])(object[s]);
        vtype[s] = At<void*>(object[s], 0xf8);
        Check(vtype[s] != nullptr, "Ocean vertex type");
    }
    cur = -1;
    for (int s = 0; s < 2; ++s) {
        Check(vtype[s] && At<int>(vtype[s], 8) == 99, "Ocean vertex type id");
        Check(vtype[s] && At<unsigned>(vtype[s], 0xc) == 1, "Ocean vertex stream count");
        void* streams = vtype[s] ? At<void*>(vtype[s], 0x10) : nullptr;
        Check(streams && *reinterpret_cast<unsigned*>(streams) == 0x34, "Ocean vertex stride");
        Check(streams && *reinterpret_cast<unsigned*>(static_cast<unsigned char*>(streams) + 8) == 4,
              "Ocean vertex items");
    }

    void* chunk[2] = {nullptr, nullptr};
    for (int s = 0; s < 2; ++s) {
        cur = s;
        std::printf("chunk %d...\n", s); std::fflush(stdout);
        chunk[s] = VirtualChunk(object[s], 0xb8, 5, 2, 6);
        Check(chunk[s] != nullptr, "Ocean chunk");
    }
    cur = -1;
    if (chunk[0] && chunk[1]) {
        for (int type : {1, 24, 25, 15}) {
            std::printf("  ocean array %d\n", type);
            const ItemArray a = ChunkyArray(chunk[0], 0xc4, type);
            const ItemArray b = ChunkyArray(chunk[1], 0xc4, type);
            Check(a.stride == b.stride, "Ocean chunk stride");
            Check((a.data != nullptr) == (b.data != nullptr), "Ocean chunk array");
        }
        for (int off : {0x1c, 0x20, 0x24, 0x28, 0x38, 0x3c})
            Check(At<unsigned>(chunk[0], off) == At<unsigned>(chunk[1], off), "Ocean chunk counts");
    }
}

// ---------------------------------------------------------------------------------------------------------------
// U8a rendering paths: stand-in Display/ViewPort/Camera/VertexProgram/TextureCombiner/Texture objects whose virtual
// slots and imported methods record every call, plus a fake water animation and frame clock. The two modules run the
// same scenario and the call logs are compared line by line (float and pointer arguments are logged by role/hex).
static std::vector<std::string> g_log[2];
static int g_logSide = -1;
static int g_definesResult = 1;
static std::map<const void*, std::string> g_role;

static void Log(const char* fmt, ...)
{
    if (g_logSide < 0) return;
    char b[1024];
    va_list ap;
    va_start(ap, fmt);
    std::vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    g_log[g_logSide].push_back(b);
}

static std::string Role(const void* p)
{
    if (!p) return "null";
    auto i = g_role.find(p);
    return i == g_role.end() ? std::string("?") : i->second;
}

static std::string HexVec(const void* v, int count)
{
    const unsigned* u = static_cast<const unsigned*>(v);
    std::string out;
    char b[16];
    for (int i = 0; i < count; ++i) {
        std::snprintf(b, sizeof b, i ? " %08x" : "%08x", u[i]);
        out += b;
    }
    return out;
}

static void VtUnexpected(void* self) { Log("unexpected %s", Role(self).c_str()); }
static void VtEnd(void* self) { Log("end %s", Role(self).c_str()); }
static void VtBindOne(void* self) { Log("bind %s", Role(self).c_str()); }
static void VtNoArg(void* self) { Log("call %s", Role(self).c_str()); }
static void VtStage(void* self, int stage) { Log("stage %s %d", Role(self).c_str(), stage); }
static void VtActivate(void* self, int on) { Log("activate %s %d", Role(self).c_str(), on); }
static void VtCull(void* self, int mode) { Log("cull %s %d", Role(self).c_str(), mode); }
static void VtDrawPrim(void* self, int decl, int primitive, int primitives, const void* vertices, int count)
{
    const bool valid = decl == 77 && primitive == 5 && primitives == 2 && count == 4 && vertices;
    Check(valid, "PT triangle fan draw arguments");
    if (valid) Log("draw %s %d %s", Role(self).c_str(), decl, HexVec(vertices, 20).c_str());
}
static void VtDisplayAC(void* self, int on) { Log("ac %s %d", Role(self).c_str(), on); }
static int VtDefines(void* self, const void* name)
{
    Log("defines %s %s", Role(self).c_str(), PText(name));
    return g_definesResult;
}
static int VtSetLocal(void* self, int reg, const void* v)
{
    Log("setlocal %s %d %s", Role(self).c_str(), reg, HexVec(v, 4).c_str());
    return 1;
}
static int VtSetLocals(void* self, int reg, const void* v, int count)
{
    Log("setlocals %s %d %d %s", Role(self).c_str(), reg, count, HexVec(v, count * 4).c_str());
    return 1;
}
static int VtSetConst(void* self, int index, const void* v)
{
    Log("setconst %s %d %s", Role(self).c_str(), index, HexVec(v, 4).c_str());
    return 1;
}
static int VtVpBind(void* self, int one) { Log("bind %s %d", Role(self).c_str(), one); return 1; }
static void VtViewMatrix(void* self, const void* matrix)
{
    Check(matrix != nullptr, "model-view load with no vertex program");
    if (!matrix) return;
    Log("viewmat %s %s", Role(self).c_str(), HexVec(matrix, 16).c_str());
}
static void VtDisplayDraw(void* self, void* view, void* buffer, const void* matrix)
{
    Log("draw %s %s %s %s", Role(self).c_str(), Role(view).c_str(), Role(buffer).c_str(),
        HexVec(matrix, 4).c_str());
}
static int VtDisplayDecl(void* self, int format)
{
    Log("decl %s %d", Role(self).c_str(), format);
    Check(format == 4, "PT vertex type lookup");
    return 77;
}
static void* VtChunkProgram(void* self, int index)
{
    Log("program %s %d", Role(self).c_str(), index);
    return nullptr;
}
static void VtChunkRender(void* self, void* display, void* view, void* program, int a, int b)
{
    Log("render %s %s %s %s %d %d", Role(self).c_str(), Role(display).c_str(), Role(view).c_str(),
        Role(program).c_str(), a, b);
}

static void* g_vtable[0x140 / 4];

static void InitVtables()
{
    for (auto& slot : g_vtable) slot = reinterpret_cast<void*>(&VtUnexpected);
    g_vtable[0x14 / 4] = reinterpret_cast<void*>(&VtBindOne);
    g_vtable[0x18 / 4] = reinterpret_cast<void*>(&VtEnd);
    g_vtable[0x1c / 4] = reinterpret_cast<void*>(&VtDefines);
    g_vtable[0x20 / 4] = reinterpret_cast<void*>(&VtActivate);
    g_vtable[0x30 / 4] = reinterpret_cast<void*>(&VtSetConst);
    g_vtable[0x38 / 4] = reinterpret_cast<void*>(&VtChunkRender);
    g_vtable[0x3c / 4] = reinterpret_cast<void*>(&VtVpBind);
    g_vtable[0x44 / 4] = reinterpret_cast<void*>(&VtStage);
    g_vtable[0x4c / 4] = reinterpret_cast<void*>(&VtNoArg);
    g_vtable[0x54 / 4] = reinterpret_cast<void*>(&VtViewMatrix);
    g_vtable[0x5c / 4] = reinterpret_cast<void*>(&VtSetLocal);
    g_vtable[0x64 / 4] = reinterpret_cast<void*>(&VtSetLocals);
    g_vtable[0xac / 4] = reinterpret_cast<void*>(&VtDisplayAC);
    g_vtable[0xc4 / 4] = reinterpret_cast<void*>(&VtDisplayDraw);
    g_vtable[0xe4 / 4] = reinterpret_cast<void*>(&VtDrawPrim);
    g_vtable[0xf0 / 4] = reinterpret_cast<void*>(&VtChunkProgram);
    g_vtable[0x100 / 4] = reinterpret_cast<void*>(&VtCull);
    g_vtable[0x10c / 4] = reinterpret_cast<void*>(&VtDisplayDecl);
    g_vtable[0x12c / 4] = reinterpret_cast<void*>(&VtStage);
}

// the imported Display/VertexProgram/TextureCombiner/ExtendedGfxLanguage methods, patched in both modules
static void __cdecl HookSetRenderTarget(void* self, void* texture, unsigned index)
{
    Log("rt %s %s %u", Role(self).c_str(), Role(texture).c_str(), index);
}
static void __cdecl HookSetDepthTestMode(void* self, bool on) { Log("depth %s %d", Role(self).c_str(), on); }
static void __cdecl HookBlend(void* self, bool on) { Log("blend %s %d", Role(self).c_str(), on); }
static void __cdecl HookLighting(const void*, void*, const void* view, const void* chunk, const void* program,
                                 const void* lights, const void* modelView, float alpha, bool flag)
{
    Log("lighting %s %s %s %s %s %.3f %d", Role(view).c_str(), Role(chunk).c_str(), Role(program).c_str(),
        Role(lights).c_str(), Role(modelView).c_str(), alpha, flag);
}
static void __cdecl HookSetCullMode(void* self, int mode) { Log("cull %s %d", Role(self).c_str(), mode); }
static unsigned char __cdecl HookSetLocalConstantColor(void* self, int reg, const void* color)
{
    Log("vlocal %s %d %s", Role(self).c_str(), reg, HexVec(color, 4).c_str());
    return 1;
}
static unsigned char __cdecl HookSetConstantRegisterColor(void* self, int index, const void* color)
{
    Log("setconst %s %d %s", Role(self).c_str(), index, HexVec(color, 4).c_str());
    return 1;
}
static int __cdecl HookGetLocalConstantNumber(const void* self, const void* name)
{
    Log("localnumber %s %s", Role(self).c_str(), PText(name));
    return 12;
}

struct FakeSet {
    alignas(16) unsigned char display[0x100];
    alignas(16) unsigned char view[0x40];
    alignas(16) unsigned char chunk[0x80];
    alignas(16) unsigned char vertexProgram[0x10];
    alignas(16) unsigned char interpProgram[0x10];
    alignas(16) unsigned char combiner[0x10];
    alignas(16) unsigned char lerpCombiner[0x10];
    alignas(16) unsigned char texture0[0x10];
    alignas(16) unsigned char texture1[0x10];
    alignas(16) unsigned char reflection[0x10];
    alignas(16) unsigned char renderTarget[0x10];
    alignas(16) unsigned char buffer[0x10];
};

struct FakeArrayChunk {
    void* next;
    void* prev;
    unsigned int count;
    void* data[13];
};

struct FakeWaterAnimation {
    void* vtable;
    FakeArrayChunk* head;
};

struct FakeFrameAnimation {
    int numFrames;
    int currentFrame;
    float time;
    int sampleRate;
    int period;
    float deltaFrame;
};

static void InitFakeSet(FakeSet& f, unsigned frame, FakeWaterAnimation& animation, FakeFrameAnimation& clock)
{
    std::memset(&f, 0, sizeof f);
    *reinterpret_cast<void**>(f.display) = g_vtable;
    *reinterpret_cast<void**>(f.view) = g_vtable;
    *reinterpret_cast<void**>(f.chunk) = g_vtable;
    *reinterpret_cast<void**>(f.vertexProgram) = g_vtable;
    *reinterpret_cast<void**>(f.interpProgram) = g_vtable;
    *reinterpret_cast<void**>(f.combiner) = g_vtable;
    *reinterpret_cast<void**>(f.lerpCombiner) = g_vtable;
    *reinterpret_cast<void**>(f.texture0) = g_vtable;
    *reinterpret_cast<void**>(f.texture1) = g_vtable;
    *reinterpret_cast<void**>(f.reflection) = g_vtable;
    *reinterpret_cast<void**>(f.renderTarget) = g_vtable;
    *reinterpret_cast<void**>(f.buffer) = g_vtable;
    *reinterpret_cast<unsigned*>(f.display + 0x3c) = frame;
    *reinterpret_cast<void**>(f.chunk + 0x20) = f.buffer;

    g_role.clear();
    g_role[f.display] = "disp";
    g_role[f.view] = "view";
    g_role[f.chunk] = "chunk";
    g_role[f.vertexProgram] = "vp";
    g_role[f.interpProgram] = "interp";
    g_role[f.combiner] = "comb";
    g_role[f.lerpCombiner] = "lerp";
    g_role[f.texture0] = "tex0";
    g_role[f.texture1] = "tex1";
    g_role[f.reflection] = "refl";
    g_role[f.renderTarget] = "rt";
    g_role[f.buffer] = "buf";

    static FakeArrayChunk chunk;
    std::memset(&chunk, 0, sizeof chunk);
    chunk.next = &chunk;
    chunk.prev = &chunk;
    chunk.count = 2;
    chunk.data[0] = f.texture0;
    chunk.data[1] = f.texture1;
    animation.vtable = g_vtable;
    animation.head = &chunk;
    clock.numFrames = 8;
    clock.currentFrame = 0;
    clock.time = 0.0f;
    clock.sampleRate = 4;
    clock.period = 2;
    clock.deltaFrame = 0.25f;
}

static void InitCamera(unsigned char camera[0x260])
{
    static const float basis[9] = {0.8f, 0.6f, 0.0f, -0.6f, 0.8f, 0.0f, 0.0f, 0.0f, 1.0f};
    std::memset(camera, 0, 0x260);
    std::memcpy(camera + 0x238, basis, sizeof basis);
}

static void CompareLog(const char* what, int sideA, int sideB)
{
    const size_t n = (std::min)(g_log[sideA].size(), g_log[sideB].size());
    const bool sameSize = g_log[sideA].size() == g_log[sideB].size();
    Check(sameSize, what);
    int shown = 0;
    for (size_t i = 0; i < n; ++i) {
        const auto& a = g_log[sideA][i];
        const auto& b = g_log[sideB][i];
        if (a != b && shown++ < 8) {
            std::printf("  %s #%u\n    ours: %s\n    orig: %s\n", what, static_cast<unsigned>(i), a.c_str(),
                        b.c_str());
        }
        Check(a == b, what);
    }
}

static bool LogHas(int side, const char* prefix)
{
    const size_t n = std::strlen(prefix);
    for (const std::string& line : g_log[side])
        if (line.compare(0, n, prefix) == 0) return true;
    return false;
}

static int LogCount(int side, const char* prefix)
{
    const size_t n = std::strlen(prefix);
    int count = 0;
    for (const std::string& line : g_log[side])
        if (line.compare(0, n, prefix) == 0) ++count;
    return count;
}

static void FresWavePasses(void* object, FakeSet& f, FakeWaterAnimation& animation, FakeFrameAnimation& clock)
{
    using Batch = void(__cdecl*)(void*, void*, void*, void**, void**, void**, unsigned, int);
    auto batch = reinterpret_cast<Batch>(At<void**>(object, 0)[16]);
    alignas(void*) unsigned char state[0x120]{}, camera[0x260]{}, projected[0x110]{};
    InitCamera(camera);
    At<void*>(f.display, 0x54) = state;
    At<void*>(f.view, 0x20) = camera;
    At<float>(state, 0x8c) = 0.125f;
    state[0xa0] = 4;
    state[0xa1] = 5;
    At<int>(state, 0x68) = 3;
    At<int>(state, 0x6c) = 4;
    float model[]{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 2, -3, 5, 1};
    float other[]{0, 1, 0, 0, -1, 0, 0, 0, 0, 0, 1, 0, -4, 1, 0, 1};
    std::memcpy(camera, other, sizeof other);
    void* matrices[]{model, other};
    // The fixed-function batch reads the first entry even when there is no directional light.
    FakeArrayChunk noLight{};
    noLight.next = noLight.prev = &noLight;
    noLight.count = 1;
    void* empty = &noLight;
    void* lights[]{&empty, &empty};
    void* chunks[]{f.chunk, f.buffer};
    auto** slots = At<void**>(f.display, 0);
    At<void**>(f.buffer, 0) = slots;
    At<void**>(projected, 0) = slots;
    At<void*>(projected, 0x10c) = f.reflection;
    At<int>(f.reflection, 4) = 1;
    slots[0x4c / 4] = reinterpret_cast<void*>(+[](void* camera) {
        Log("reflection view");
        return static_cast<unsigned char*>(camera) + 4;
    });
    std::memcpy(projected + 4, model, sizeof model);
    slots[0xa4 / 4] = reinterpret_cast<void*>(+[](void* chunk, int stream) {
        Log("stream %s %d", Role(chunk).c_str(), stream);
        return chunk;
    });
    slots[0xcc / 4] = reinterpret_cast<void*>(+[](void*, void* p) { Log("material %s", HexVec(p, 8).c_str()); });
    slots[0x50 / 4] = reinterpret_cast<void*>(&VtNoArg);
    slots[0x74 / 4] = reinterpret_cast<void*>(+[](void*, int stage, void* m) {
        Log("scroll %d %s", stage, HexVec(m, 16).c_str());
    });
    slots[0x78 / 4] = reinterpret_cast<void*>(&VtStage);
    slots[0xd0 / 4] = reinterpret_cast<void*>(&VtStage);
    slots[0x128 / 4] = reinterpret_cast<void*>(+[](void*, void* node) { Log("node %s", Role(node).c_str()); });
    slots[0x130 / 4] = slots[0x134 / 4] = reinterpret_cast<void*>(&VtSetConst);
    slots[0x10c / 4] = reinterpret_cast<void*>(+[](void*, int id) { return id; });
    slots[0xe4 / 4] = reinterpret_cast<void*>(+[](void*, int id, int kind, int n, void* vertices, int count) {
        Check((id == 0x13 || id == 0x23) && kind == 5 && n == 2 && count == 4, "FresWave square");
        Log("square %d %s", id, HexVec(vertices, id == 0x13 ? 24 : 32).c_str());
    });
    void* targetSlots[13]{};
    targetSlots[8] = reinterpret_cast<void*>(&VtActivate);
    targetSlots[12] = reinterpret_cast<void*>(+[](void*) { Log("lost"); return false; });
    void** color = targetSlots;
    void** light = targetSlots;
    g_role[&color] = "color";
    g_role[&light] = "light";
    auto** stages = At<void**>(object, 0x180);
    for (int i = 0; i < 10; ++i) {
        stages[i] = &stages[i];
        g_role[stages[i]] = std::to_string(i);
    }
    At<void*>(object, 0x1a4) = &animation;
    At<void*>(object, 0x1a8) = &clock;
    At<void*>(object, 0x190) = f.renderTarget;
    At<void*>(object, 0x194) = &light;
    At<void*>(object, 0x198) = &color;
    At<void*>(object, 0x188) = f.texture1;
    At<float>(object, 0x1c0) = 0.125f;
    At<float>(object, 0x1c4) = 0.5f;
    At<float>(object, 0x1d8) = 0.25f;
    At<float>(object, 0x1b4) = 0;
    At<int>(object, 0x1ac) = -1;
    At<int>(object, 0x1d0) = 0;
    At<unsigned char>(object, 0x1dc) = 1;
    At<unsigned char>(object, 0x1b0) = 0;
    const float rgba[]{0.25f, 0.5f, 0.75f, 1};
    std::memcpy(&At<float>(object, 0xa4), rgba, sizeof rgba);
    auto draw = [&] { batch(object, f.display, f.view, chunks, lights, matrices, 2, 0); };
    draw();  // fixed function with water color target
    At<unsigned char>(object, 0x1b0) = 0x31;
    ++At<unsigned>(f.display, 0x3c);
    draw();  // interpolate then light the two frames
    draw();  // reuse all three targets
    empty = nullptr;
    // The second stream has an explicit light; the wave stream uses the material's light.
    alignas(void*) unsigned char sunlight[0x60]{};
    void* lightSlots[6]{};
    lightSlots[5] = reinterpret_cast<void*>(+[](void* p) { return static_cast<unsigned char*>(p) + 0x40; });
    At<void**>(sunlight, 0) = lightSlots;
    std::memcpy(sunlight + 8, rgba, sizeof rgba);
    std::memcpy(sunlight + 0x18, rgba, sizeof rgba);
    std::memcpy(sunlight + 0x40, rgba, 3 * sizeof(float));
    noLight.data[0] = sunlight;
    FakeArrayChunk* sun = &noLight;
    lights[1] = &sun;
    At<unsigned char>(object, 0x1b0) = 4;
    At<void*>(object, 0x19c) = f.chunk;
    At<void*>(object, 0x184) = f.reflection;
    At<void*>(object, 0xec) = At<void*>(object, 0xf0) = f.vertexProgram;
    At<void*>(object, 0xf4) = At<void*>(object, 0xf8) = f.interpProgram;
    At<void*>(object, 0x178) = At<void*>(object, 0x17c) = f.combiner;
    for (int mode : {1, 2}) {
        if (mode == 2) {
            At<void*>(object, 0x18c) = projected;
            At<unsigned char>(object, 0x1b0) |= 0x31;
        }
        At<float>(object, 0x1b4) = 0.75f;
        At<float>(object, 0x1d4) = 4.0f;
        At<unsigned char>(object, 0xe0) = mode == 2;
        using SetMode = bool(__thiscall*)(void*, int);
        Check(reinterpret_cast<SetMode>(At<void**>(object, 0)[24])(object, mode), "FresWave reflection mode");
        for (int i = 0; i < 27; ++i) At<int>(object, 0x108 + 4 * i) = 64 + i;
        draw();
    }
    Check(At<int>(f.reflection, 4) == 1, "projected texture released");
    Check(LogCount(g_logSide, "square 19 ") == 2 && LogCount(g_logSide, "square 35 ") == 1,
          "FresWave color, light and interpolation passes once");
    Check(LogCount(g_logSide, "render chunk disp view vp ") == 2 &&
              LogCount(g_logSide, "render buf disp view interp ") == 2, "both reflection streams");
    Check(LogCount(g_logSide, "setlocals vp ") == 4 && LogCount(g_logSide, "setlocals interp ") == 4,
          "FresWave local and eye matrix uploads");
    // No reflection: one wave stream is still programmable, the other uses fixed-function rendering.
    At<unsigned char>(object, 0x1b0) = 4;
    At<void*>(object, 0xe4) = f.vertexProgram;
    At<void*>(object, 0x174) = f.combiner;
    At<void*>(object, 0x184) = At<void*>(object, 0x188) = At<void*>(object, 0x18c) = nullptr;
    At<void*>(object, 0x198) = nullptr;
    noLight.data[0] = nullptr;
    Check(reinterpret_cast<bool(__thiscall*)(void*, int)>(At<void**>(object, 0)[24])(object, 0), "reflection off");
    draw();
    Check(LogCount(g_logSide, "render chunk disp view vp ") == 3 &&
              LogCount(g_logSide, "render buf disp view null ") == 4, "mixed programmable and fixed streams");
    Check(LogCount(g_logSide, "viewmat disp 3f800000") == 6 &&
              LogCount(g_logSide, "viewmat disp 00000000") == 6, "FresWave per-chunk model views");

    // Drive the real interpolation pass through two texture wraps, separate from the stage operand check.
    using Detail = void(__thiscall*)(void*, void*);
    auto detail = Func<Detail>(g_logSide, "?CalculateDetailTexture@WaterMaterialFresWave@Jet@@IBEXPAVDisplay@2@@Z");
    clock.numFrames = 2;
    for (int frame = 0; frame < 40; ++frame) {
        clock.currentFrame = frame / 10 % 2;
        clock.deltaFrame = (frame % 10) * 0.1f;
        const auto start = g_log[g_logSide].size();
        detail(object, f.display);
        const auto& log = g_log[g_logSide];
        auto first = log.begin() + start;
        const auto tex0 = clock.currentFrame ? "stage tex1 0" : "stage tex0 0";
        const auto tex1 = clock.currentFrame ? "stage tex0 1" : "stage tex1 1";
        auto left = std::find(first, log.end(), tex0);
        auto right = std::find(left, log.end(), tex1);
        const float d = clock.deltaFrame, weight[]{d, d, d, d};
        auto upload = std::find(right, log.end(), "setconst disp 1 " + HexVec(weight, 4));
        Check(std::find_if(upload, log.end(), [](const auto& line) { return line.find("square 35 ") == 0; }) != log.end(),
              "ordered frame pair, blend weight and interpolation draw");
    }
    Check(!LogHas(g_logSide, "unexpected"), "FresWave unexpected virtual call");
}

static void CheckWaterDraws(void* objects[2], bool wave)
{
    using Bind = void(__cdecl*)(void*, void*, void*, unsigned);
    using Single = void(__cdecl*)(void*, void*, void*, void*, void*, void*, int);
    using Batch = void(__cdecl*)(void*, void*, void*, void**, void**, void**, unsigned, int);
    using Primitives = void(__cdecl*)(void*, void*, void*, void*, void*, void*, unsigned, const unsigned short*,
                                      unsigned, int, int);
    float first[16]{1}, second[16]{2};
    void* matrices[]{first, second};
    const unsigned short indices[]{0, 1, 2};
    for (int s : {1, 0}) {
        FakeSet f;
        FakeWaterAnimation animation;
        FakeFrameAnimation clock;
        InitFakeSet(f, 7, animation, clock);
        auto* o = objects[s];
        auto** table = At<void**>(o, 0);
        void* chunks[]{f.chunk, f.chunk};
        void* lights[]{nullptr, f.buffer};
        g_role[first] = "first";
        g_role[second] = "second";
        At<float>(o, 0x80) = 0.5f;
        At<float>(f.chunk, 0x3c) = 0.25f;
        void* slots[0x140 / 4];
        std::memcpy(slots, g_vtable, sizeof slots);
        slots[0xa0 / 4] = reinterpret_cast<void*>(&VtStage);
        slots[0x3c / 4] = reinterpret_cast<void*>(+[](void*, void*, void*, void*, unsigned n, const unsigned short* ix,
                                                       unsigned count, int kind, bool draw, int stream) {
            Log("indexed %u %u %u %d %d %d", n, ix[2], count, kind, draw, stream);
        });
        At<void**>(f.chunk, 0) = At<void**>(f.display, 0) = slots;
        g_logSide = s;
        g_log[s].clear();
        reinterpret_cast<Primitives>(table[17])(o, f.display, nullptr, f.chunk, nullptr, first, 3, indices, 1, 4, 0);
        if (wave) {
            Check(g_log[s].empty(), "FresWave has no indexed draw");
            FresWavePasses(o, f, animation, clock);
            continue;
        }
        for (unsigned pass : {0u, 1u}) {
            reinterpret_cast<Bind>(table[12])(o, f.display, nullptr, pass);
            reinterpret_cast<Bind>(table[13])(o, f.display, nullptr, pass);
        }
        reinterpret_cast<Single>(table[15])(o, f.display, nullptr, f.chunk, nullptr, second, 0);
        reinterpret_cast<Batch>(table[16])(o, f.display, nullptr, chunks, lights, matrices, 2, 0);
        Check(LogHas(s, "lighting null chunk null buf second 0.125 0"), "water lighting matrix and opacity");
        Check(LogCount(s, "viewmat disp 3f800000") == 2 &&
              LogCount(s, "viewmat disp 40000000") == 2, "per-chunk model views");
        Check(LogHas(s, "indexed 3 2 1 4 1 0"), "OneTex indexed draw");
    }
    g_logSide = -1;
    CompareLog(wave ? "FresWave passes" : "OneTex state, light and matrix order", 0, 1);
}

// The material receives this in ECX, unlike the cdecl display boundary.
static void __fastcall State(void* self, void*, void* display)
{
    Log("state %s %s", Role(self).c_str(), Role(display).c_str());
}

static void __fastcall Clear(void* self, void*, void* display)
{
    Log("clear %s %s", Role(self).c_str(), Role(display).c_str());
}

static void CheckMaterialPasses(void* object, FakeSet& f, bool bump)
{
    using Bind = void(__cdecl*)(void*, void*, void*, unsigned);
    using Draw = void(__cdecl*)(const void*, void*, void*, void*, const void*, const void*, int);
    auto** table = At<void**>(object, 0);
    void* slots[0xd0 / 4];
    std::memcpy(slots, table, sizeof slots);
    slots[0xc8 / 4] = reinterpret_cast<void*>(&State);
    slots[0xcc / 4] = reinterpret_cast<void*>(&Clear);
    At<void**>(object, 0) = slots;
    g_role[object] = "material";
    const auto& log = g_log[g_logSide];
    const size_t start = log.size();
    for (unsigned pass : {0u, 1u}) {
        reinterpret_cast<Bind>(slots[12])(object, f.display, f.view, pass);
        reinterpret_cast<Bind>(slots[13])(object, f.display, f.view, pass);
        Check(log.size() == start + 2 && log[start] == "state material disp" && log[start + 1] == "clear material disp",
              "only pass zero binds and unbinds material state");
    }
    At<void**>(object, 0) = table;

    // Three nonzero terms in column zero distinguish the translation's single-precision sum order.
    alignas(16) unsigned char camera[0x264]{};
    const float basis[]{0.8f, 0.6f, 0, -0.48f, 0.64f, 0.6f, 0.36f, -0.48f, 0.8f};
    std::memcpy(camera + 0x238, basis, sizeof basis);
    const float model[]{0.8f, 0.6f, 0, 0, 0.36f, -0.48f, 0.8f, 0, 0.48f, -0.64f, -0.6f, 0, 2, 3, 4, 1};
    At<void*>(f.view, 0x20) = camera;
    g_role[camera + 0x1b8] = "camera.matrix";
    g_role[model] = "model";
    At<float>(object, 0x80) = 0.75f;
    At<float>(f.display, 0x80) = 0.25f;
    At<float>(f.chunk, 0x3c) = 0.5f;
    const auto uploads = LogCount(g_logSide, "setlocals vp 43 3 ");
    reinterpret_cast<Draw>(table[15])(object, f.display, f.view, f.chunk, nullptr, model, 0);
    Check(LogCount(g_logSide, "setlocals vp 43 3 ") == uploads + 1, "three-axis draw transposed upload");
    if (bump) Check(LogHas(g_logSide, "lighting camera.matrix chunk null null model 0.375 0"),
                    "Bump draw without lights retains the camera and model matrices");
}

static void BumpRenderScenario(FakeEnvironment& env)
{
    using SetupFn = void(__thiscall*)(const void*, void*, void*, const void*);
    using StateFn = void(__thiscall*)(const void*, void*);

    void* object[2] = {nullptr, nullptr};
    for (int s = 0; s < 2; ++s) {
        cur = s;
        object[s] = Construct(s, "??0WaterBumpMaterial@Jet@@QAE@PAVMaterialManager@1@@Z", 0x138, env);
        Check(object[s] != nullptr, "Bump render ctor");
    }
    cur = -1;
    if (!object[0] || !object[1]) return;

    unsigned char camera[0x260];
    InitCamera(camera);
    static const float modelView[16] = {1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f,
                                        0.0f, 0.0f, 1.0f, 0.0f, 2.0f, 3.0f, 4.0f, 1.0f};

    for (int s = 0; s < 2; ++s) {
        g_logSide = s;
        g_log[s].clear();
        g_definesResult = 1;
        FakeSet f;
        FakeWaterAnimation animation;
        FakeFrameAnimation clock;
        InitFakeSet(f, 7, animation, clock);
        *reinterpret_cast<void**>(f.view + 0x20) = camera;

        void* const o = object[s];
        At<void*>(o, 0xe4) = f.reflection;
        At<void*>(o, 0xe8) = f.vertexProgram;
        At<void*>(o, 0xec) = f.interpProgram;
        At<void*>(o, 0xf0) = f.combiner;
        At<void*>(o, 0xf4) = f.lerpCombiner;
        At<void*>(o, 0xf8) = f.renderTarget;
        At<float>(o, 0xfc) = 1.5f;
        At<float>(o, 0x100) = 0.25f;
        At<float>(o, 0x104) = 0.5f;
        At<float>(o, 0x108) = 0.75f;
        At<float>(o, 0x10c) = 1.0f;
        At<void*>(o, 0x114) = &animation;
        At<void*>(o, 0x118) = &clock;
        At<unsigned char>(o, 0x11c) = 1;
        At<unsigned char>(o, 0x11d) = 1;
        At<float>(o, 0x120) = 0.125f;
        At<float>(o, 0x124) = 0.375f;
        At<unsigned>(o, 0x84) = 0;

        auto* const table = *reinterpret_cast<void* const* const*>(o);
        reinterpret_cast<SetupFn>(table[0xc4 / 4])(o, f.display, camera, modelView);
        reinterpret_cast<StateFn>(table[0xc8 / 4])(o, f.display);  // frame 7: runs the lerp
        reinterpret_cast<StateFn>(table[0xc8 / 4])(o, f.display);  // same frame: no lerp
        *reinterpret_cast<unsigned*>(f.display + 0x3c) = 8;
        reinterpret_cast<StateFn>(table[0xc8 / 4])(o, f.display);  // new frame: lerp again
        At<unsigned char>(o, 0x11c) = 0;
        reinterpret_cast<StateFn>(table[0xc8 / 4])(o, f.display);  // direct texture bind
        reinterpret_cast<StateFn>(table[0xcc / 4])(o, f.display);  // ClearDisplayState
        At<unsigned char>(o, 0x11c) = 1;
        g_definesResult = 0;
        *reinterpret_cast<unsigned*>(f.display + 0x3c) = 9;
        reinterpret_cast<StateFn>(table[0xc8 / 4])(o, f.display);  // DirectX not defined: no texSize
        g_definesResult = 1;
        *reinterpret_cast<unsigned*>(f.display + 0x3c) = 10;
        reinterpret_cast<StateFn>(table[0xc8 / 4])(o, f.display);  // DirectX defined again
        CheckMaterialPasses(o, f, true);
    }
    g_logSide = -1;
    Check(LogHas(0, "setlocals vp 20 3"), "Bump setup inverse upload");
    Check(LogHas(0, "setlocals vp 43 3"), "Bump setup transposed upload");
    Check(LogHas(0, "vlocal vp 7"), "Bump refraction colour");
    Check(LogHas(0, "defines interp DirectX"), "Bump DirectX define");
    Check(LogHas(0, "localnumber interp texSize"), "Bump texSize lookup");
    Check(LogHas(0, "stage tex0 0"), "Bump lerp frame 0");
    Check(LogHas(0, "stage tex1 1"), "Bump lerp frame 1");
    Check(LogHas(0, "draw disp 77"), "Bump lerp square");
    Check(LogCount(0, "defines interp DirectX") == 4, "Bump DirectX define count");
    Check(LogCount(0, "localnumber interp texSize") == 3, "Bump texSize count");
    CompareLog("Bump rendering calls", 0, 1);
}

static void OceanRenderScenario(FakeEnvironment& env)
{
    using SetupFn = void(__thiscall*)(const void*, void*, void*, const void*);
    using StateFn = void(__thiscall*)(const void*, void*);
    using RenderFn = void(__cdecl*)(const void*, void*, void*, void*, const void*, const void*, int);

    void* object[2] = {nullptr, nullptr};
    for (int s = 0; s < 2; ++s) {
        cur = s;
        object[s] = Construct(s, "??0WaterOceanMaterial@Jet@@QAE@PAVMaterialManager@1@@Z", 0x174, env);
        Check(object[s] != nullptr, "Ocean render ctor");
    }
    cur = -1;
    if (!object[0] || !object[1]) return;

    unsigned char camera[0x260];
    InitCamera(camera);
    static const float modelView[16] = {1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f,
                                        0.0f, 0.0f, 1.0f, 0.0f, -2.0f, 1.5f, 0.5f, 1.0f};

    for (int s = 0; s < 2; ++s) {
        g_logSide = s;
        g_log[s].clear();
        g_definesResult = 1;
        FakeSet f;
        FakeWaterAnimation animation;
        FakeFrameAnimation clock;
        InitFakeSet(f, 7, animation, clock);
        *reinterpret_cast<void**>(f.view + 0x20) = camera;

        void* const o = object[s];
        At<void*>(o, 0xe4) = f.reflection;
        At<void*>(o, 0xe8) = f.vertexProgram;
        At<void*>(o, 0xec) = f.interpProgram;
        At<void*>(o, 0xf0) = f.combiner;
        At<void*>(o, 0xf4) = f.lerpCombiner;
        At<void*>(o, 0xfc) = f.renderTarget;
        At<float>(o, 0x100) = 1.5f;
        At<float>(o, 0x104) = 0.25f;
        At<float>(o, 0x108) = 0.5f;
        At<float>(o, 0x10c) = 0.75f;
        At<float>(o, 0x110) = 1.0f;
        At<float>(o, 0x114) = 0.5f;
        At<float>(o, 0x118) = 0.6f;
        At<float>(o, 0x11c) = 0.7f;
        At<float>(o, 0x120) = 1.0f;
        At<float>(o, 0x124) = 0.2f;
        At<float>(o, 0x128) = 0.3f;
        At<float>(o, 0x12c) = 0.4f;
        At<float>(o, 0x134) = 0.0f;
        At<float>(o, 0x138) = 0.6f;
        At<float>(o, 0x13c) = -0.8f;
        At<void*>(o, 0x140) = &animation;
        At<void*>(o, 0x144) = &clock;
        At<unsigned char>(o, 0x148) = 1;
        At<unsigned char>(o, 0x149) = 1;
        At<float>(o, 0x14c) = 0.125f;
        At<float>(o, 0x150) = 0.375f;
        At<float>(o, 0x164) = 1.0f;
        At<unsigned>(o, 0x84) = 0;

        auto* const table = *reinterpret_cast<void* const* const*>(o);
        reinterpret_cast<SetupFn>(table[0xc4 / 4])(o, f.display, camera, modelView);
        reinterpret_cast<RenderFn>(table[0x3c / 4])(o, f.display, f.view, f.chunk, nullptr, modelView, 1);
        reinterpret_cast<RenderFn>(table[0x3c / 4])(o, f.display, f.view, f.chunk, nullptr, modelView, 1);
        *reinterpret_cast<unsigned*>(f.display + 0x3c) = 8;
        reinterpret_cast<RenderFn>(table[0x3c / 4])(o, f.display, f.view, f.chunk, nullptr, modelView, 1);
        At<unsigned char>(o, 0x148) = 0;
        reinterpret_cast<RenderFn>(table[0x3c / 4])(o, f.display, f.view, f.chunk, nullptr, modelView, 1);
        const size_t before = g_log[s].size();
        reinterpret_cast<StateFn>(table[0xc8 / 4])(o, f.display);  // both are the 0x10003540 no-op
        reinterpret_cast<StateFn>(table[0xcc / 4])(o, f.display);
        Check(g_log[s].size() == before, "Ocean display state no-op");
        At<unsigned char>(o, 0x148) = 1;
        g_definesResult = 0;
        *reinterpret_cast<unsigned*>(f.display + 0x3c) = 9;
        reinterpret_cast<RenderFn>(table[0x3c / 4])(o, f.display, f.view, f.chunk, nullptr, modelView, 1);
        g_definesResult = 1;
        *reinterpret_cast<unsigned*>(f.display + 0x3c) = 10;
        reinterpret_cast<RenderFn>(table[0x3c / 4])(o, f.display, f.view, f.chunk, nullptr, modelView, 1);
        CheckMaterialPasses(o, f, false);
    }
    g_logSide = -1;
    Check(LogHas(0, "setlocals vp 20 3"), "Ocean setup inverse upload");
    Check(LogHas(0, "setlocals vp 43 3"), "Ocean setup transposed upload");
    Check(LogHas(0, "vlocal vp 10"), "Ocean colour scale");
    Check(LogHas(0, "setlocal vp 8"), "Ocean wave direction");
    Check(LogHas(0, "setlocal vp 9"), "Ocean refraction");
    Check(LogHas(0, "setconst comb 0"), "Ocean combiner colour");
    Check(LogHas(0, "setconst comb 1"), "Ocean combiner depth");
    Check(LogHas(0, "viewmat disp"), "Ocean display view matrix");
    Check(LogHas(0, "draw disp 77"), "Ocean lerp square");
    Check(LogCount(0, "defines interp DirectX") == 4, "Ocean DirectX define count");
    Check(LogCount(0, "localnumber interp texSize") == 3, "Ocean texSize count");
    CompareLog("Ocean rendering calls", 0, 1);
}

int main(int argc, char** argv)
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc < 2) return 2;
    std::printf("start\n");
    const std::string dir = argv[1];
    SetDllDirectoryA(dir.c_str());
    LoadLibraryA((dir + "\\RenderSystem_7c_orig.dll").c_str());
    LoadLibraryA((dir + "\\KernelStandard_7c_orig.dll").c_str());
    std::printf("load orig\n");
    mod[1] = LoadLibraryA((dir + "\\WaterSystem_7c_orig.dll").c_str());
    std::printf("load ours\n");
    mod[0] = LoadLibraryA((dir + "\\WaterSystem_7c.dll").c_str());
    HMODULE ks = GetModuleHandleA("KernelStandard_7c.dll");
    if (!mod[0] || !mod[1] || !ks) {
        std::printf("cannot load modules from %s\n", argv[1]);
        return 2;
    }
    RealNew = reinterpret_cast<NewFn>(GetProcAddress(ks, "?New@Alloc@Jet@@SAPAXI@Z"));
    RealDelete = reinterpret_cast<DeleteFn>(GetProcAddress(ks, "?Delete@Alloc@Jet@@SAXPAX@Z"));

    std::printf("env\n");
    FakeEnvironment env;
    InitEnvironment(env);
    InitVtables();
    {
        struct Patch {
            const char* name;
            void* fn;
        };
        static const Patch wave[] = {
            {"?GetViewTransform@Camera@Jet@@QBAABVMatrix4@2@XZ", reinterpret_cast<void*>(+[](void* camera) {
                 Log("camera view"); return camera;
             })},
            {"?SetDepthWriteMode@Display@Jet@@QAAX_N@Z", reinterpret_cast<void*>(+[](void*, bool on) { Log("write %d", on); })},
            {"?SetLightingMode@Display@Jet@@QAAX_N@Z", reinterpret_cast<void*>(+[](void* d, bool on) {
                 Log("light %d", on);
                 auto& bits = At<unsigned char>(At<void*>(d, 0x54), 0xa1);
                 bits = static_cast<unsigned char>((bits & ~4) | (on ? 4 : 0));
             })},
            {"?SetTextureCoordGen@Display@Jet@@QAAXHW4DTexGenMode@2@I@Z", reinterpret_cast<void*>(+[](void*, int stage, int mode, int n) {
                 Log("coord %d %d %d", stage, mode, n);
             })},
            {"?GetViewModeParams@Display@Jet@@QBAXAAUViewModeParams@12@@Z", reinterpret_cast<void*>(+[](void*, void* p) {
                 std::memset(p, 0x51, 0x24); Log("save");
             })},
            {"?SetViewModeParams@Display@Jet@@QAAXABUViewModeParams@12@@Z", reinterpret_cast<void*>(+[](void*, void* p) {
                 Log("restore %s", HexVec(p, 9).c_str());
             })},
            {"?Set2DView@Display@Jet@@QAAXMMMMMM@Z", reinterpret_cast<void*>(+[](void*, float l, float r, float b, float t, float n, float f) {
                 Log("view2d %g %g %g %g %g %g", l, r, b, t, n, f);
             })},
            {"?SetClearColor@Display@Jet@@QAAXABVColor@2@@Z", reinterpret_cast<void*>(+[](void*, void* p) {
                 Log("clear %s", HexVec(p, 4).c_str());
             })},
            {"?SetAlphaBlendFunction@Display@Jet@@QAAXW4Factor@Src@2@W43Dst@2@@Z", reinterpret_cast<void*>(+[](void*, int a, int b) {
                 Log("blendfunc %d %d", a, b);
             })},
        };
        static const Patch patches[] = {
            {"?SetRenderTarget@Display@Jet@@QAAXPAVDisplayTexture@2@I@Z", reinterpret_cast<void*>(&HookSetRenderTarget)},
            {"?SetDepthTestMode@Display@Jet@@QAAX_N@Z", reinterpret_cast<void*>(&HookSetDepthTestMode)},
            {"?SetAlphaBlendMode@Display@Jet@@QAAX_N@Z", reinterpret_cast<void*>(&HookBlend)},
            {"?SetLightingState@Material@Jet@@QBAXPAVDisplay@2@PBVMatrix4@2@PBVGeometryChunk@2@PBVVertexProgram@2@PBV?$FastDynamicArray@PAVDisplayLight@Jet@@$0N@U?$Less@PAVDisplayLight@Jet@@PAV12@@2@@2@1M_N@Z",
             reinterpret_cast<void*>(&HookLighting)},
            {"?SetCullMode@Display@Jet@@QAAXW4DCull@2@@Z", reinterpret_cast<void*>(&HookSetCullMode)},
            {"?SetLocalConstant@VertexProgram@Jet@@QBA_NHABVColor@2@@Z",
             reinterpret_cast<void*>(&HookSetLocalConstantColor)},
            {"?SetConstantRegister@TextureCombiner@Jet@@QAA_NHABVColor@2@@Z",
             reinterpret_cast<void*>(&HookSetConstantRegisterColor)},
            {"?GetLocalConstantNumber@ExtendedGfxLanguage@Jet@@QBAHABVPString@2@@Z",
             reinterpret_cast<void*>(&HookGetLocalConstantNumber)},
        };
        for (HMODULE m : mod) {
            for (const Patch& p : patches) PatchImport(m, p.name, p.fn);
            PatchImport(m, "?New@Alloc@Jet@@SAPAXI@Z", reinterpret_cast<void*>(&HookNew));
            PatchImport(m, "?Delete@Alloc@Jet@@SAXPAX@Z", reinterpret_cast<void*>(&HookDelete));
        }
        RegisterFactories();
        std::printf("bump\n");
        BumpScenario(env);
        std::printf("ocean\n");
        OceanScenario(env);
        std::printf("bump render\n");
        BumpRenderScenario(env);
        std::printf("ocean render\n");
        OceanRenderScenario(env);
        MaterialScenario(env, false);
        for (HMODULE m : mod)
            for (const Patch& p : wave) PatchImport(m, p.name, p.fn);
    }

    MaterialScenario(env, true);
    CheckFresWaveStages(env);
    for (int side : {1, 0}) {
        cur = side;
        void* base = Construct(side, "??0WaterMaterial@Jet@@QAE@PAVMaterialManager@1@@Z", 0xf0, env);
        Check(base != nullptr, "WaterMaterial constructor");
        if (base) MaterialTables(side, base, "WaterMaterial", 0xf0);
    }
    cur = -1;

    std::printf("%llu checks, %llu mismatches\n", checks, bad);
    return bad ? 1 : 0;
}
