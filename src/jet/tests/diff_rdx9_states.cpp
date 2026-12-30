#include "../graphics/RenderDirectX9_7c/DisplayDX9.h"
#include "rdx9_private.h"

#include <bit>
#include <cstdlib>
#include <vector>

namespace {
using Jet::DX9::Field;

struct Event {
    unsigned method;
    DWORD a, b, c, d;
    bool operator==(const Event&) const = default;
};

struct DisplayImage {
    void** table;
    unsigned char data[0x4690 - sizeof(void*)];
    std::vector<Event> calls;
};

DisplayImage retail{}, local{};
DisplayImage* active;
void* deviceSlots[105]{};
void** device = deviceSlots;
void** clearDevice = deviceSlots;
alignas(4) unsigned char state[0x180];
unsigned checks, calls, slot;

void Require(bool ok, const char* message)
{
    if (!ok) {
        std::fprintf(stderr, "DX9 states: %s at slot %u, check %u\n", message, slot, checks);
        std::exit(1);
    }
}

HRESULT __stdcall Render(void* self, DWORD key, DWORD value)
{
    Require(self == &device && Field<DWORD>(active, 0x1c18 + key * 4) == value, "render cache before call");
    active->calls.push_back({57, key, value});
    return E_FAIL;
}

HRESULT __stdcall Stage(void* self, DWORD stage, DWORD key, DWORD value)
{
    Require(self == &device && Field<DWORD>(active, 0x2018 + stage * 256 + key * 4) == value, "stage cache before call");
    active->calls.push_back({67, stage, key, value});
    return E_FAIL;
}

HRESULT __stdcall Clear(void* self, DWORD count, const D3DRECT* rect, DWORD mask, DWORD color, float depth, DWORD stencil)
{
    Require(self == &clearDevice && !count && !rect, "clear target");
    active->calls.push_back({43, mask, color, std::bit_cast<DWORD>(depth), stencil});
    return E_FAIL;
}

HRESULT __stdcall Stream(void* self, UINT index, void* buffer, UINT offset, UINT stride)
{
    Require(self == &device && !index && !buffer && !offset && !stride && !Field<void*>(active, 0x38a4) &&
            !Field<UINT>(active, 0x38a8) && !Field<UINT>(active, 0x38ac), "stream release");
    active->calls.push_back({100});
    return E_FAIL;
}

HRESULT __stdcall Indices(void* self, void* buffer)
{
    Require(self == &device && !buffer && !Field<void*>(active, 0x3964), "index release");
    active->calls.push_back({104});
    return E_FAIL;
}

HRESULT __stdcall Texture(void* self, DWORD stage, void* texture)
{
    Require(self == &device && !texture && !Field<void*>(active, 0x3818 + stage * 4), "texture release");
    active->calls.push_back({65, stage});
    return E_FAIL;
}

template <class T>
void Set(unsigned offset, T value)
{
    Field<T>(&retail, offset) = Field<T>(&local, offset) = value;
}

template <class... Args>
void Compare(unsigned index, Args... args)
{
    slot = index;
    for (auto* image : {&retail, &local}) {
        active = image;
        image->calls.clear();
        auto* entry = image->table[index];
        Require(entry != nullptr, "missing slot");
        if (index == 69 || index == 111) {
            using Query = bool(__cdecl*)(void*, Args...);
            bool result = reinterpret_cast<Query>(entry)(image, args...);
            image->calls.push_back({index, result});
        } else {
            using Setter = void(__cdecl*)(void*, Args...);
            reinterpret_cast<Setter>(entry)(image, args...);
        }
    }
    Require(retail.calls == local.calls, "device order, arguments or result differ");
    Require(!std::memcmp(retail.data, local.data, sizeof(local.data)), "display fields differ");
    calls += static_cast<unsigned>(retail.calls.size());
    ++checks;
}

void DepthStencil()
{
    for (bool stencil : {false, true}) {
        Set(0x1077, stencil);
        Compare(69);
        for (bool enabled : {true, false}) {
            Compare(109, enabled);
            Compare(109, enabled);
            Compare(110, enabled);
            Compare(111, enabled, true);
            Compare(111, enabled, false);
            Compare(107, 2, enabled ? 256u : 0u);
            Compare(107, 4, enabled ? ~0u : 0u);
        }
        for (int face : {0, 1}) {
            Compare(112, face, 0x1234u);
            for (int fn = 0; fn < 8; ++fn) {
                Compare(108, fn);
                Compare(113, face, fn, -fn, 1u << fn);
                Compare(114, face, fn, 7 - fn, fn ^ 3);
                Compare(115, face, 7 - fn, fn, ~(1u << fn), fn ^ 1, fn, 7 - fn);
                Compare(115, face, 7 - fn, fn, ~(1u << fn), fn ^ 1, fn, 7 - fn);
            }
        }
        Compare(106, -17L);
        for (float depth : {-1.0f, -0.0f, 0.375f, 1.5f, std::bit_cast<float>(0x7fc00001u)}) {
            Compare(105, depth);
            for (unsigned mask = 0; mask <= 8; ++mask) Compare(52, mask);
        }
    }
    for (int caps = 0; caps < 4; ++caps) {
        Set(0x1072, bool(caps & 1));
        Set(0x1073, bool(caps & 2));
        Compare(141, 2.5f, -5.0f);
        Compare(88, true);
        Compare(88, true);
        Compare(142, 0, true);
        Compare(88, false);
    }
}

void Blending()
{
    for (bool hardware : {false, true}) {
        Set<BYTE>(0x1078, hardware);
        for (unsigned mask : {0u, 0u, 256u, 5u, 15u, ~0u}) {
            Compare(107, 1, mask);
            Compare(123, false);
            for (int src = 0; src < 9; ++src) Compare(119, src, (src + 3) % 8);
            Compare(123, true);
        }
    }
    for (int eq = 0; eq < 5; ++eq) Compare(120, eq);
    for (float alpha : {-0.75f, 0.0f, 0.5f, 0.9f, 1.0f, 1.5f, std::bit_cast<float>(0x7fc00001u)}) {
        Jet::Color color{0.9f, -0.3f, 1.2f, alpha};
        Compare(104, &color);
        Compare(122, 3, alpha);
        Compare(52, 1u);
        Compare(130, &color);
    }
    for (unsigned flags : {4u, 0x1cu}) {
        Set<BYTE>(0x1070, static_cast<BYTE>(flags));
        for (int mode = 0; mode < 3; ++mode) Compare(118, mode);
        for (unsigned stage : {0u, 3u}) {
            Compare(134, stage, true, true);
            Compare(134, stage, true, false);
            Compare(134, stage, false, true);
        }
    }
}

void OtherStates()
{
    for (bool on : {true, false}) {
        for (unsigned index : {99u, 117u, 121u, 125u, 126u, 132u}) Compare(index, on);
        Set(0x4a, on);
        Compare(133, true);
        Compare(133, false);
        Set(0x1c0d, on);
        Field<float>(state, 0x134) = 0.0f;
        Compare(124, true);
        Field<float>(state, 0x134) = 0.25f;
        Compare(124, true);
        Compare(124, false);
    }
    for (int mode = 0; mode < 4; ++mode) Compare(127, mode);
    Compare(128, 0.5f);
    Compare(129, -0.0f, 1000.0f);
    for (int mode = 0; mode <= 6; ++mode) Compare(131, mode);
    Set(0xfb0, 4);
    Set(0x38ac, 32u);
    Set(0x3964, &device);
    Set(0x381c, &device);
    Set(0x3824, &device);
    Compare(91);
    Compare(91);
    Set(0x38a8, 24u);
    Compare(91);
    Set(0x38a4, &device);
    Compare(91);
}
} // namespace

int main(int argc, char** argv)
{
    if (argc != 2) return 2;
    SetDllDirectoryA(argv[1]);
    auto* base = reinterpret_cast<unsigned char*>(LoadLibraryA((std::string(argv[1]) + "\\RenderDirectX9_7c_orig.dll").c_str()));
    Require(base && LoadLibraryA((std::string(argv[1]) + "\\RenderDirectX9_7c.dll").c_str()), "load modules");
    retail.table = reinterpret_cast<void**>(base + 0x14dfc);
    Require(retail.table[107] == base + 0x6680 && retail.table[115] == base + 0xcb20, "61388 state slots");
    void* slots[155]{};
    auto install = reinterpret_cast<void(__cdecl*)(void**)>(DX9Private(argv[1], "?DX9InstallDisplaySlots@Jet@@"));
    Require(install != nullptr, "local installer");
    install(slots);
    local.table = slots;
    deviceSlots[43] = reinterpret_cast<void*>(Clear);
    deviceSlots[57] = reinterpret_cast<void*>(Render);
    deviceSlots[65] = reinterpret_cast<void*>(Texture);
    deviceSlots[67] = reinterpret_cast<void*>(Stage);
    deviceSlots[100] = reinterpret_cast<void*>(Stream);
    deviceSlots[104] = reinterpret_cast<void*>(Indices);
    Set(0x468c, &device);
    Set(0xf08, &clearDevice);
    Set(0x54, state);
    Field<int>(state, 0x68) = 2;
    Field<int>(state, 0x6c) = 6;
    Set<BYTE>(0x1070, 6);
    Compare(52, 7u);
    Set(0x49, true);
    Compare(52, 7u);
    Set(0x1063, true);
    for (bool replay : {false, true}) {
        Set(0x4688, replay);
        state[0xa1] = replay;
        DepthStencil();
        Blending();
        OtherStates();
    }
    std::printf("DX9 states: %u checks, %u trace entries, 0 mismatches\n", checks, calls);
    return 0;
}
