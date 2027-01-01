// D006: one normal-name WaterSystem per Win32 child. See notes/jfp/WaterABI.md.
#define main diff_ws_u8a_main
#include "../src/jet/tests/diff_ws_u8a.cpp"
#undef main

static_assert(sizeof(void*) == 4);

// The material receives this in ECX, unlike the cdecl display boundary.
static void __fastcall State(void* self, void*, void* display)
{
    Log("state %s %s", Role(self).c_str(), Role(display).c_str());
}

static void __fastcall Setup(void* self, void*, void* display, void* camera, void* matrix)
{
    Log("setup %s %s %s %s", Role(self).c_str(), Role(display).c_str(), Role(camera).c_str(), Role(matrix).c_str());
}

static void __fastcall Clear(void* self, void*, void* display)
{
    Log("clear %s %s", Role(self).c_str(), Role(display).c_str());
}

static void Lighting(void* self, void* display, void* view, void* chunk, void* program,
                     void* lights, void* modelView, float opacity, bool flag)
{
    Log("lighting %s %s %s %s %s %s %s %a %d", Role(self).c_str(), Role(display).c_str(), Role(view).c_str(),
        Role(chunk).c_str(), Role(program).c_str(), Role(lights).c_str(), Role(modelView).c_str(), opacity, flag);
}

static void AlphaTest(void* display, bool on)
{
    Log("test %s %d", Role(display).c_str(), on);
}

static void AlphaFunction(void* display, int mode, float threshold)
{
    Log("function %s %d %a", Role(display).c_str(), mode, threshold);
}

int main()
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    mod[0] = LoadLibraryA(".\\WaterSystem_7c.dll");
    HMODULE ks = GetModuleHandleA("KernelStandard_7c.dll");
    HMODULE core = GetModuleHandleA("Render3DCore_7c.dll");
    if (!mod[0] || !ks || !core) return 2;
    RealNew = reinterpret_cast<NewFn>(GetProcAddress(ks, "?New@Alloc@Jet@@SAPAXI@Z"));
    if (!RealNew || PatchImport(mod[0], "?SetLightingState@Material@Jet@@QBAXPAVDisplay@2@PBVMatrix4@2@PBVGeometryChunk@2@PBVVertexProgram@2@PBV?$FastDynamicArray@PAVDisplayLight@Jet@@$0N@U?$Less@PAVDisplayLight@Jet@@PAV12@@2@@2@1M_N@Z",
                                reinterpret_cast<void*>(&Lighting)) != 1) return 2;
    FakeEnvironment env;
    InitEnvironment(env);
    void* material = Construct(0, "??0WaterBumpMaterial@Jet@@QAE@PAVMaterialManager@1@@Z", 0x138, env);
    if (!material || !MaterialTables(0, material, "WaterBumpMaterial", 0x138) || bad) return 2;
    auto** table = At<void**>(material, 0);
    void* draw = Func<void*>(0, "?RenderChunk@WaterBumpMaterial@Jet@@UBAXPAVDisplay@2@PAVViewPort@2@PAVGeometryChunk@2@PBV?$FastDynamicArray@PAVDisplayLight@Jet@@$0N@U?$Less@PAVDisplayLight@Jet@@PAV12@@2@@2@PBVMatrix4@2@H@Z");
    if (!draw || table[0x3c / 4] != draw || !OwnedBy(0, draw)) return 2;
    std::fprintf(stderr, "Material table RVA %x, RenderChunk RVA %x\n",
                 uintptr_t(table) - uintptr_t(mod[0]), uintptr_t(draw) - uintptr_t(mod[0]));

    // Keep the live draw slot. Intercept state callbacks before they need a device.
    void* slots[0xd0 / 4];
    std::memcpy(slots, table, sizeof slots);
    slots[0xc8 / 4] = reinterpret_cast<void*>(&State);
    slots[0xc4 / 4] = reinterpret_cast<void*>(&Setup);
    slots[0xcc / 4] = reinterpret_cast<void*>(&Clear);
    At<void**>(material, 0) = slots;
    InitVtables();
    g_vtable[0xc8 / 4] = reinterpret_cast<void*>(+[](void* self, void* arg) {
        Log("state %s %s", Role(self).c_str(), Role(arg).c_str());
    });
    g_vtable[0xc4 / 4] = reinterpret_cast<void*>(+[](void* self, void* arg, void* camera, void* matrix) {
        Log("setup %s %s %s %s", Role(self).c_str(), Role(arg).c_str(), Role(camera).c_str(), Role(matrix).c_str());
    });
    g_vtable[0xcc / 4] = reinterpret_cast<void*>(+[](void* self, void* arg) {
        Log("clear %s %s", Role(self).c_str(), Role(arg).c_str());
    });
    g_vtable[0x54 / 4] = reinterpret_cast<void*>(+[](void* self, void* word) {
        Log("matrix %s %s", Role(self).c_str(), Role(word).c_str());
    });
    static int program;
    g_vtable[0xf0 / 4] = reinterpret_cast<void*>(+[](void* self, int index) -> void* {
        Log("program %s %d", Role(self).c_str(), index);
        return &program;
    });
    FakeSet f;
    FakeWaterAnimation animation;
    FakeFrameAnimation clock;
    InitFakeSet(f, 7, animation, clock);
    // Pad the separate light sentinel for a possible Camera::GetViewTransform read.
    alignas(16) unsigned char camera[0x260], lights[0x260]{};
    InitCamera(camera);
    float model[16] = {3};
    At<float>(camera, 0x1b8) = 5;
    At<float>(lights, 0x1b8) = 7;
    At<void*>(f.view, 0x20) = camera;
    At<void*>(material, 0xe8) = f.vertexProgram;
    At<void*>(material, 0xf0) = f.combiner;
    At<float>(material, 0x80) = 0.75f;
    At<float>(f.display, 0x80) = 0.25f;
    At<float>(f.chunk, 0x3c) = 0.5f;
    g_role[material] = "material";
    g_role[&program] = "program";
    g_role[camera] = "camera";
    g_role[camera + 0x1b8] = "camera.matrix";
    g_role[lights] = "lights";
    g_role[lights + 0x1b8] = "lights.matrix";
    g_role[model] = "model";
    g_logSide = 0;
    using Draw = void(__cdecl*)(void*, void*, void*, void*, void*, void*, int);
    g_role[reinterpret_cast<void*>(73)] = "pass73";
    g_role[reinterpret_cast<void*>(-1)] = "pass-1";
    std::puts("direct pass 73");
    reinterpret_cast<Draw>(At<void**>(material, 0)[0x3c / 4])(material, f.display, f.view, f.chunk, lights, model, 73);
    for (const auto& line : g_log[0]) std::puts(line.c_str());
    Check(g_log[0].size() == 10 && LogHas(0, "render chunk disp view program 1 0") &&
          LogHas(0, "lighting material disp ") && LogHas(0, "clear "), "complete direct draw");

    // Let retail Add and End marshal two records and dispatch the same draw slot.
    using Ctor = void(__thiscall*)(void*, int);
    using Add = void(__cdecl*)(void*, void*, void*, void*, void*);
    using End = void(__cdecl*)(void*, void*, void*);
    auto ctor = reinterpret_cast<Ctor>(GetProcAddress(core, "??0AlphaMaskCache@Jet@@QAE@XZ"));
    auto add = reinterpret_cast<Add>(GetProcAddress(core, "?Add@AlphaMaskCache@Jet@@UAAXPBVMaterial@2@PAVGeometryChunk@2@PBV?$FastDynamicArray@PAVDisplayLight@Jet@@$0N@U?$Less@PAVDisplayLight@Jet@@PAV12@@2@@2@PBVMatrix4@2@@Z"));
    auto end = reinterpret_cast<End>(GetProcAddress(core, "?End@AlphaMaskCache@Jet@@UAAXPAVDisplay@2@PAVViewPort@2@@Z"));
    if (!ctor || !add || !end ||
        PatchImport(core, "?SetAlphaTestMode@Display@Jet@@QAAX_N@Z", reinterpret_cast<void*>(&AlphaTest)) != 1 ||
        PatchImport(core, "?SetAlphaBlendMode@Display@Jet@@QAAX_N@Z", reinterpret_cast<void*>(&HookBlend)) != 1 ||
        PatchImport(core, "?SetAlphaTestFunction@Display@Jet@@QAAXW4DFunction@2@M@Z", reinterpret_cast<void*>(&AlphaFunction)) != 1)
        return 2;
    static unsigned char cache[0x58];
    unsigned char state[0xd0]{};
    At<float>(state, 0xcc) = 0.625f;
    At<void*>(f.display, 0x54) = state;
    ctor(cache, 1);
    if (At<void**>(cache, 0)[4] != reinterpret_cast<void*>(end)) return 2;
    g_log[0].clear();
    std::puts("AlphaMaskCache pass -1");
    add(cache, material, f.chunk, lights, model);
    add(cache, material, f.chunk, nullptr, model);
    for (unsigned offset : {0x20, 0x2c, 0x38, 0x44}) Check(At<int>(cache, offset) == 2, "cache add");
    end(cache, f.display, f.view);
    for (const auto& line : g_log[0]) std::puts(line.c_str());
    Check(g_log[0].size() == 26 && LogCount(0, "render chunk disp view program 1 0") == 2 &&
          LogCount(0, "lighting material disp ") == 2 && LogCount(0, "clear ") == 2, "complete cached draws");
    for (unsigned offset : {0x20, 0x2c, 0x38, 0x44}) Check(At<int>(cache, offset) == 0, "cache reset");
    At<void**>(material, 0) = table;
    return bad ? 2 : 0;
}
