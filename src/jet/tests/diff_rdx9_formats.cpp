#define CINTERFACE
#include "../graphics/RenderDirectX9_7c/DisplayFormats.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace Jet {
void __cdecl FlushScratchBuffer();
}

namespace {
using namespace Jet;
using Word = std::uintptr_t;
static_assert(sizeof(Word) == 4 && kDX9FormatCount == 29);

using CheckFormat = DirectXFormat*(__cdecl*)(void*, DisplayFormat&, void*&, int&, int&, int&, int, int);
constexpr char checkName[] = "?CheckFormat@DisplayTextureDirectX9@Jet@@IAAPAVDirectXFormat@2@AAVDisplayFormat@2@AAPAXAAH22HH@Z";

struct Retail {
    const DirectXFormat* formats;
    decltype(&DX9InitializeFormats) initialize;
    decltype(&DX9SupportsCompression) supports;
    decltype(&DX9ConversionTarget) target;
    CheckFormat check;
};

struct Probe {
    unsigned slot;
    UINT index;
    D3DDEVTYPE type;
    D3DFORMAT adapter;
    DWORD usage;
    D3DRESOURCETYPE resource;
    D3DFORMAT format;
    bool operator==(const Probe&) const = default;
};

std::vector<Probe> trace;
unsigned checks, pass, converted, rejected;
D3DFORMAT supported;
bool all;

void Require(bool condition, const char* label, unsigned id = 0)
{
    ++checks;
    if (!condition) {
        std::printf("FAIL: pass %u, id %u, %s\n", pass, id, label);
        std::exit(1);
    }
}

Retail GetRetail(HMODULE module)
{
    const auto* base = reinterpret_cast<unsigned char*>(module);
    Require(reinterpret_cast<const void*>(GetProcAddress(module, "??_7DisplayTextureDirectX9@Jet@@6B@"))
                == base + 0x1448c, "61388 texture vtable");
    const auto* slots = reinterpret_cast<void* const*>(base + 0x14dfc);
    Require(slots[8] == base + 0x5dc0 && slots[9] == base + 0x5e10 && slots[143] == base + 0x95b0,
            "61388 display format slots");
    const auto check = reinterpret_cast<CheckFormat>(GetProcAddress(module, checkName));
    Require(reinterpret_cast<const void*>(check) == base + 0xebd0, "61388 CheckFormat");
    return {reinterpret_cast<const DirectXFormat*>(base + 0x1be60),
            reinterpret_cast<decltype(&DX9InitializeFormats)>(slots[143]),
            reinterpret_cast<decltype(&DX9SupportsCompression)>(slots[8]),
            reinterpret_cast<decltype(&DX9ConversionTarget)>(slots[9]), check};
}

HRESULT WINAPI GetDisplayMode(IDirect3DDevice9*, UINT chain, D3DDISPLAYMODE* mode)
{
    trace.push_back({8, chain});
    *mode = {1024, 768, 60, pass % 2 ? D3DFMT_R5G6B5 : D3DFMT_X8R8G8B8};
    return pass % 3 ? S_OK : E_FAIL;
}

HRESULT WINAPI GetCreationParameters(IDirect3DDevice9*, D3DDEVICE_CREATION_PARAMETERS* parameters)
{
    trace.push_back({9});
    *parameters = {pass + 2, pass % 2 ? D3DDEVTYPE_REF : D3DDEVTYPE_HAL, nullptr, 0};
    return pass % 4 ? S_OK : E_FAIL;
}

HRESULT WINAPI CheckDeviceFormat(IDirect3D9*, UINT index, D3DDEVTYPE type, D3DFORMAT adapter, DWORD usage,
                                 D3DRESOURCETYPE resource, D3DFORMAT format)
{
    trace.push_back({10, index, type, adapter, usage, resource, format});
    if (!all && format != supported) return D3DERR_NOTAVAILABLE;
    return pass % 2 ? S_FALSE : S_OK;
}

const DirectXFormat* LocalRow(const Retail& retail, const DirectXFormat* row)
{
    if (!row) return nullptr;
    for (unsigned id = 0; id < kDX9FormatCount; ++id)
        if (row == retail.formats + id) return DX9FormatEntry(id);
    Require(false, "retail pointer outside the format table");
    return nullptr;
}

void CompareInput(const Retail& retail, Display* display, const DisplayFormat& input)
{
    DisplayFormat original = input;
    DisplayFormat local = input;
    const auto* expected = retail.target(display, &original);
    const auto* actual = DX9ConversionTarget(display, &local);
    const unsigned id = original.id;
    Require(id < kDX9FormatCount && !std::memcmp(&original, &local, sizeof(local)), "slot 9 classification", id);
    const auto& row = retail.formats[id];
    Require(expected ? expected == &row.convertTo && actual == &DX9FormatEntry(id)->convertTo : !actual,
            "slot 9 result address", id);

    local = input;
    Require(DX9ResolveFormat(local) == LocalRow(retail, row.flags & 1 ? &row : row.fallback) && local.id == id,
            "creation format", id);

    std::array<unsigned char, 96> pixels;
    for (unsigned index = 0; index < pixels.size(); ++index) pixels[index] = static_cast<unsigned char>(index * 17);
    void* data = pixels.data();
    int pitch = 6, left = 2, top = 1;
    original = input;
    const auto* native = retail.check(nullptr, original, data, pitch, left, top, 4, 2);
    std::array<unsigned char, 32> result{};
    const bool changed = data != pixels.data();
    if (changed) {
        Require(native && native->pixelBytes > 0 && native->pixelBytes <= 4, "converted pixel size", id);
        std::memcpy(result.data(), data, 8 * native->pixelBytes);
        ++converted;
    } else if (!native && !(row.flags & 1) && row.fallback) {
        ++rejected;
    }

    local = input;
    void* localData = pixels.data();
    int localPitch = 6, localLeft = 2, localTop = 1;
    auto* checked = DX9CheckFormat(local, localData, localPitch, localLeft, localTop, 4, 2);
    Require(checked == LocalRow(retail, native) && !std::memcmp(&original, &local, sizeof(local)),
            "CheckFormat row and classification", id);
    Require(localPitch == pitch && localLeft == left && localTop == top && changed == (localData != pixels.data()),
            "CheckFormat buffer and coordinates", id);
    if (changed) Require(!std::memcmp(result.data(), localData, 8 * native->pixelBytes), "converted pixels", id);
}

void CompareTable(const Retail& retail, Display* display)
{
    for (unsigned compression : {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u, ~0u})
        Require(retail.supports(display, compression) == DX9SupportsCompression(display, compression),
                "slot 8 compression support", compression);
    for (unsigned id = 0; id < kDX9FormatCount; ++id) {
        const auto& expected = retail.formats[id];
        const auto* actual = DX9FormatEntry(id);
        Require(actual && actual->flags == expected.flags && actual->blockBytes == expected.blockBytes &&
                actual->format == expected.format && actual->pixelBytes == expected.pixelBytes, "native fields", id);
        Require(actual->fallback == LocalRow(retail, expected.fallback) &&
                !std::memcmp(&actual->convertTo, &expected.convertTo, sizeof(DisplayFormat)), "fallback fields", id);

        DisplayFormat input(static_cast<DFormatId>(id));
        CompareInput(retail, display, input);
        input.id = DFORMAT_UNKNOWN;
        if (!id) input.bits = 17;
        CompareInput(retail, display, input);
    }
}

void Initialize(const Retail& retail, Display* display, D3DFORMAT offered)
{
    ++pass;
    supported = offered;
    trace.clear();
    retail.initialize(display, nullptr);
    const auto expected = trace;
    trace.clear();
    DX9InitializeFormats(display, nullptr);
    Require(expected.size() == 20 && trace == expected, "slot 143 device calls");
    CompareTable(retail, display);
}

}

int main(int argc, char** argv)
{
    const bool reverse = argc == 3 && !std::strcmp(argv[2], "reverse");
    if (argc < 2 || argc > 3 || (argc == 3 && !reverse && std::strcmp(argv[2], "all"))) {
        std::printf("usage: diff_rdx9_formats <bin dir> [reverse|all]\n");
        return 2;
    }
    SetDllDirectoryA(argv[1]);
    HMODULE module = LoadLibraryA((std::string(argv[1]) + "\\RenderDirectX9_7c_orig.dll").c_str());
    if (!module) {
        std::printf("cannot load retail RenderDirectX9 from %s (%lu)\n", argv[1], GetLastError());
        return 2;
    }
    const Retail retail = GetRetail(module);
    IDirect3D9Vtbl apiTable{};
    IDirect3DDevice9Vtbl deviceTable{};
    apiTable.CheckDeviceFormat = CheckDeviceFormat;
    deviceTable.GetDisplayMode = GetDisplayMode;
    deviceTable.GetCreationParameters = GetCreationParameters;
    IDirect3D9 api{&apiTable};
    IDirect3DDevice9 device{&deviceTable};
    std::array<Word, 0x4690 / sizeof(Word)> storage{};
    storage[0xf04 / sizeof(Word)] = reinterpret_cast<Word>(&api);
    storage[0xf08 / sizeof(Word)] = reinterpret_cast<Word>(&device);
    auto* display = reinterpret_cast<Display*>(storage.data());
    CompareTable(retail, display);

    if (argc == 2 || reverse) {
        std::array offers = {D3DFMT_A4R4G4B4, D3DFMT_X1R5G5B5, D3DFMT_R5G6B5,
                             D3DFMT_X8B8G8R8, D3DFMT_X8R8G8B8, D3DFMT_R8G8B8, D3DFMT_L8,
                             D3DFMT_A8B8G8R8, D3DFMT_A8R8G8B8, D3DFMT_L16, D3DFMT_A8L8, D3DFMT_A8,
                             D3DFMT_DXT1, D3DFMT_DXT5, D3DFMT_DXT3, D3DFMT_D16, D3DFMT_D24X8, D3DFMT_D32};
        if (reverse) std::reverse(offers.begin(), offers.end());
        Initialize(retail, display, D3DFMT_UNKNOWN);
        for (auto offer : offers) Initialize(retail, display, offer);
        Require(converted && rejected, "successful and failed conversions");
    }
    all = true;
    Initialize(retail, display, D3DFMT_UNKNOWN);
    all = false;
    Initialize(retail, display, D3DFMT_UNKNOWN);
    FlushScratchBuffer();
    FreeLibrary(module);
    std::printf("DX9 formats: %u checks, %u initializations, %u conversions, %u rejected, 0 mismatches\n",
                checks, pass, converted, rejected);
    return 0;
}
