#define CINTERFACE
#include "../graphics/RenderDirectX9_7c/DisplayFrame.h"
#include "../graphics/RenderDirectX9_7c/DisplayResources.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <string>
#include <vector>

namespace {
using namespace Jet;
static_assert(sizeof(void*) == 4 && sizeof(D3DPRESENT_PARAMETERS) == 0x38);

struct Operations {
    decltype(&DX9BeginFrame) begin;
    decltype(&DX9EndFrame) end;
    decltype(&DX9CheckDevice) check;
    decltype(&DX9LoseDevice) lose;
    ID3DXEffect** effect;
    bool* lost;
};

Operations retail, local{DX9BeginFrame, DX9EndFrame, DX9CheckDevice, DX9LoseDevice, &dx9Effect, &dx9EffectLost};
Operations* active;
using Image = std::array<unsigned char, 0x46a0>;
using Context = std::array<unsigned char, 0x118>;
alignas(8) Image image;
alignas(8) Context context;
auto* display = reinterpret_cast<Display*>(image.data());
void* slots[0x26c / 4]{};
void* buffers[18]{};
void* programs[7]{};
void* effects[71]{};
void** bufferObject = buffers;
void** programObject = programs;
void** effectObject = effects;
IDirect3DDevice9Vtbl deviceTable{};
IDirect3DDevice9 device{&deviceTable};
IDirect3DTexture9Vtbl textureTable{};
IDirect3DTexture9 texture{&textureTable};

enum Flags { Renderable = 1, Ready = 2, InScene = 4, SwapAtStart = 8, Effect = 16 };
struct Case {
    unsigned flags = Renderable | Ready | Effect;
    unsigned frame = 1;
    Size window{800, 600};
    HRESULT level{}, reset{}, present{}, scene{}, secondTexture{};
    bool veto{}, resizeOnLoss{};
} input;

enum Event {
    Prepare, Check, CheckResult, Lose, LoseResult, ReleaseBuffers, RestoreBuffers, RestoreState,
    Initialize, RestorePrograms, EffectLost, EffectReset, Cooperative, Reset, Present, Begin,
    End, CreateTexture, ReleaseTexture, FrameReturn, Done
};
struct Step {
    Event event;
    bool result, lost, live;
    Image display;
    Context context;
};
std::vector<Step> expected;
unsigned pass, step, calls, creations;
bool live;

void Require(bool condition, const char* label)
{
    if (!condition) {
        std::printf("FAIL: case %u step %u: %s\n", pass, step, label);
        std::exit(1);
    }
}

template <class T>
T& Field(unsigned offset) { return *reinterpret_cast<T*>(image.data() + offset); }

void Record(Event event, bool result = false)
{
    if (active == &retail) {
        expected.push_back({event, result, *active->lost, live, image, context});
    } else {
        Require(step < expected.size() && expected[step].event == event, "call order");
        const auto& want = expected[step];
        Require(want.result == result && want.lost == *active->lost && want.live == live, "result and resources");
        Require(want.display == image && want.context == context, "display and context bytes");
        if (event >= EffectLost && event <= ReleaseTexture) ++calls;
    }
    ++step;
}

bool __cdecl CheckDevice(Display* self, bool forceReset)
{
    Require(self == display && !forceReset, "frame check arguments");
    Record(Check);
    const bool ok = !input.veto && active->check(self, false);
    Record(CheckResult, ok);
    return ok;
}

bool __cdecl LoseDevice(Display* self)
{
    Require(self == display, "loss display");
    Record(Lose);
    const bool ok = active->lose(self);
    Record(LoseResult, ok);
    return ok;
}

void PrepareCallbacks()
{
    slots[0x260 / 4] = reinterpret_cast<void*>(CheckDevice);
    slots[0x264 / 4] = reinterpret_cast<void*>(LoseDevice);
    slots[0x268 / 4] = reinterpret_cast<void*>(+[](Display* self) {
        Require(self == display, "restore display");
        Record(RestoreState);
    });
    slots[0x174 / 4] = reinterpret_cast<void*>(+[](Display* self, void* state, bool init, bool reset, const Options* options) {
        Require(self == display && state == context.data() && !init && !reset && !options, "InitializeState");
        Record(Initialize);
        return false;
    });
    buffers[17] = reinterpret_cast<void*>(+[](void* self) {
        Require(self == &bufferObject, "frame manager");
        Record(Prepare);
    });
    buffers[2] = reinterpret_cast<void*>(+[](void* self) {
        Require(self == &bufferObject, "loss manager");
        Record(ReleaseBuffers);
        if (input.resizeOnLoss) Field<Size>(0x28c) = {1280, 720};
    });
    buffers[3] = reinterpret_cast<void*>(+[](void* self) {
        Require(self == &bufferObject, "reset manager");
        Record(RestoreBuffers);
    });
    programs[6] = reinterpret_cast<void*>(+[](void* self, int* result) {
        Require(self == &programObject && result, "RestorePrograms hidden result");
        Record(RestorePrograms);
        *result = 5;
        return result;
    });
    using Notify = HRESULT(WINAPI*)(void*);
    effects[69] = reinterpret_cast<void*>(static_cast<Notify>([](void* self) -> HRESULT {
        Require(self == &effectObject, "OnLostDevice");
        Record(EffectLost);
        return E_FAIL;
    }));
    effects[70] = reinterpret_cast<void*>(static_cast<Notify>([](void* self) -> HRESULT {
        Require(self == &effectObject, "OnResetDevice");
        Record(EffectReset);
        return E_FAIL;
    }));
    deviceTable.TestCooperativeLevel = [](IDirect3DDevice9* self) {
        Require(self == &device, "TestCooperativeLevel");
        Record(Cooperative);
        return input.level;
    };
    deviceTable.Reset = [](IDirect3DDevice9* self, D3DPRESENT_PARAMETERS* params) {
        Require(self == &device && params == &Field<D3DPRESENT_PARAMETERS>(0x1998), "resident Reset parameters");
        Record(Reset);
        params->BackBufferCount = 0;
        return input.reset;
    };
    deviceTable.Present = [](IDirect3DDevice9* self, const RECT* src, const RECT* dst, HWND window, const RGNDATA* dirty) {
        Require(self == &device && !src && !dst && !window && !dirty, "Present arguments");
        Record(Present);
        return input.present;
    };
    deviceTable.BeginScene = [](IDirect3DDevice9* self) {
        Require(self == &device, "BeginScene");
        Record(Begin);
        return input.scene;
    };
    deviceTable.EndScene = [](IDirect3DDevice9* self) {
        Require(self == &device, "EndScene");
        Record(End);
        return input.scene;
    };
    deviceTable.GetDeviceCaps = [](IDirect3DDevice9*, D3DCAPS9* caps) {
        *caps = {};
        return S_OK;
    };
    deviceTable.CreateTexture = [](IDirect3DDevice9* self, UINT w, UINT h, UINT levels, DWORD usage, D3DFORMAT format,
                                   D3DPOOL pool, IDirect3DTexture9** out, HANDLE* shared) {
        Require(self == &device && w == 64 && h == 32 && levels == 1 && usage == D3DUSAGE_RENDERTARGET &&
                format == D3DFMT_A8R8G8B8 && pool == D3DPOOL_DEFAULT && out && !shared && !live, "CreateTexture");
        Record(CreateTexture);
        if (++creations == 2 && FAILED(input.secondTexture)) return input.secondTexture;
        *out = &texture;
        live = true;
        return S_OK;
    };
    textureTable.Release = [](IDirect3DTexture9* self) -> ULONG {
        Require(self == &texture && live, "single texture release");
        Record(ReleaseTexture);
        live = false;
        return 0;
    };
}

template <class Run>
void Compare(Run run)
{
    ++pass;
    expected.clear();
    for (auto* ops : {&retail, &local}) {
        active = ops;
        step = creations = 0;
        *ops->effect = input.flags & Effect ? reinterpret_cast<ID3DXEffect*>(&effectObject) : nullptr;
        *ops->lost = !(input.flags & Renderable);
        std::fill_n(image.begin(), 0x1be4, 0xa5); // keep the resident texture registry
        context.fill(0x5a);
        Field<void**>(0) = slots;
        Field<unsigned>(0x3c) = input.frame;
        image[0x49] = (input.flags & Renderable) != 0;
        Field<unsigned char*>(0x54) = context.data();
        Field<void*>(0x20c) = &bufferObject;
        Field<void*>(0x224) = &programObject;
        Field<Size>(0x28c) = input.window;
        image[0x294] = (input.flags & SwapAtStart) != 0;
        Field<IDirect3DDevice9*>(0xf08) = &device;
        image[0x1060] = (input.flags & InScene) != 0;
        image[0x1063] = (input.flags & Ready) != 0;
        Field<Size>(0x19d4) = {800, 600};
        run();
        Record(Done);
        Require(!live && step == expected.size(), "final resource and call counts");
        *ops->effect = nullptr;
        *ops->lost = false;
    }
}

void Frames()
{
    active->begin(display, 0.125f);
    Record(FrameReturn);
    active->begin(display, 0.25f);
    Record(FrameReturn);
    active->end(display, 0.5f);
    Record(FrameReturn);
    active->end(display, 1.0f);
}

void CompareFrames()
{
    for (unsigned flags = 0; flags < 32; ++flags) {
        for (unsigned frame : {0u, 1u, 0x7fffffffu, ~0u}) {
            input = {flags, frame};
            Compare(Frames);
        }
        input = {flags};
        input.veto = true;
        Compare(Frames);
    }
    constexpr HRESULT errors[] = {S_FALSE, E_FAIL, D3DERR_DEVICELOST};
    for (HRESULT code : errors) {
        for (unsigned flags : {3u, 11u, 19u, 27u}) {
            input = {flags};
            input.scene = code;
            Compare(Frames);
            input.present = code;
            Compare(Frames);
        }
    }
}

void CompareResets()
{
    constexpr HRESULT levels[] = {D3D_OK, S_FALSE, D3DERR_DEVICELOST, D3DERR_DEVICENOTRESET, E_FAIL};
    constexpr HRESULT resets[] = {D3D_OK, S_FALSE, D3DERR_INVALIDCALL};
    for (HRESULT level : levels) {
        for (HRESULT reset : resets) {
            for (Size window : {Size{800, 600}, Size{1024, 600}, Size{800, 768}, Size{0, 0}}) {
                input = {};
                input.window = window;
                input.level = level;
                input.reset = reset;
                Compare([] {
                    Record(CheckResult, active->check(display, false));
                    Record(CheckResult, active->check(display, true));
                    LoseDevice(display);
                    LoseDevice(display);
                });
            }
        }
        input = {};
        input.level = level;
        input.resizeOnLoss = true;
        Compare(Frames);
    }

    DisplayTextureDirectX9 owner(display);
    auto& registry = DX9RegisteredTextures(display);
    registry.Add({{64, 32}, 1, 1, D3DUSAGE_RENDERTARGET, D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &owner});
    for (HRESULT code : {S_OK, E_FAIL}) {
        input = {};
        input.secondTexture = code;
        Compare([] {
            Require(active->check(display, true) && live, "initial registered target");
            Record(CheckResult, active->check(display, true));
            Require(creations == 2, "recreation attempt");
            LoseDevice(display);
        });
    }
    registry.RemoveAll();
}
}

int main(int argc, char** argv)
{
    if (argc != 2) {
        std::printf("usage: diff_rdx9_frame <bin dir>\n");
        return 2;
    }
    SetDllDirectoryA(argv[1]);
    auto module = LoadLibraryA((std::string(argv[1]) + "\\RenderDirectX9_7c_orig.dll").c_str());
    auto* base = reinterpret_cast<unsigned char*>(module);
    Require(module && GetProcAddress(module, "??_7DisplayTextureDirectX9@Jet@@6B@") ==
            reinterpret_cast<FARPROC>(base + 0x1448c), "61388 texture table");
    const auto table = reinterpret_cast<void* const*>(base + 0x14dfc);
    Require(table[0x44 / 4] == base + 0x59e0 && table[0x48 / 4] == base + 0x5a90 &&
            table[0x260 / 4] == base + 0x5870 && table[0x264 / 4] == base + 0x5350, "61388 frame slots");
    retail = {reinterpret_cast<decltype(&DX9BeginFrame)>(table[0x44 / 4]),
              reinterpret_cast<decltype(&DX9EndFrame)>(table[0x48 / 4]),
              reinterpret_cast<decltype(&DX9CheckDevice)>(table[0x260 / 4]),
              reinterpret_cast<decltype(&DX9LoseDevice)>(table[0x264 / 4]),
              reinterpret_cast<ID3DXEffect**>(base + 0x1be4c), reinterpret_cast<bool*>(base + 0x1be50)};
    Require(!*retail.effect && !*retail.lost, "initial effect state");
    PrepareCallbacks();
    auto* registry = ::new (image.data() + 0x1be4) DX9TextureRegistry;
    CompareFrames();
    CompareResets();
    registry->~DX9TextureRegistry();
    FreeLibrary(module);
    std::printf("DX9 frame: %u cases, %u COM calls compared, 0 mismatches\n", pass, calls);
    return 0;
}
