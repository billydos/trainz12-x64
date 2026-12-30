#define CINTERFACE
#include "../graphics/RenderDirectX9_7c/DisplayResources.h"
#include "rdx9_private.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace {
using namespace Jet;
using Word = std::uintptr_t;
using Owners = std::vector<std::unique_ptr<DisplayTexture>>;
static_assert(sizeof(Word) == 4);

struct TestDisplay {
    void** slots;
    unsigned char beforeApi[0xf04 - 4];
    IDirect3D9* api;
    IDirect3DDevice9* device;
    unsigned char beforeRegistry[0x1be4 - 0xf0c];
    DX9TextureRegistry registry;
};
static_assert(offsetof(TestDisplay, device) == 0xf08);
static_assert(offsetof(TestDisplay, registry) == 0x1be4);

IDirect3D9Vtbl apiTable{};
IDirect3DDevice9Vtbl deviceTable{};
IDirect3DTexture9Vtbl textureTable{};
IDirect3DCubeTexture9Vtbl cubeTable{};
IDirect3D9 api{&apiTable};
IDirect3DDevice9 device{&deviceTable};
std::array<IDirect3DTexture9, 256> colors;
std::array<IDirect3DCubeTexture9, 256> cubes;
std::set<const void*> live;
std::vector<Word> trace;
unsigned allocations, calls, failAt;
bool depthSupported;
unsigned char* retail;
constexpr char textureTableName[] = "??_7DisplayTextureDirectX9@Jet@@6B@";

void Require(bool condition, const char* label)
{
    if (!condition) {
        std::printf("FAIL: %s (fault %u, call %u, trace %zu)\n", label, failAt, calls, trace.size());
        std::exit(1);
    }
}

template <class Interface>
ULONG WINAPI Release(Interface* resource)
{
    Require(live.erase(resource) == 1, "single release");
    trace.insert(trace.end(), {2, Word(resource)});
    return 0;
}

template <class Interface>
HRESULT WINAPI AutoFilter(Interface* resource, D3DTEXTUREFILTERTYPE filter)
{
    trace.insert(trace.end(), {14, Word(resource), Word(filter)});
    return S_OK;
}

template <class Interface, class Table>
HRESULT Allocate(std::array<Interface, 256>& pool, Table& table, Interface** result)
{
    if (++calls == failAt) return E_FAIL;
    Require(allocations < pool.size(), "allocation capacity");
    *result = &pool[allocations++];
    (*result)->lpVtbl = &table;
    live.insert(*result);
    return S_FALSE;
}

void PrepareDevice()
{
    apiTable.CheckDeviceFormat = [](IDirect3D9*, UINT, D3DDEVTYPE, D3DFORMAT, DWORD, D3DRESOURCETYPE, D3DFORMAT) {
        return S_OK;
    };
    deviceTable.GetDisplayMode = [](IDirect3DDevice9*, UINT, D3DDISPLAYMODE* mode) {
        *mode = {640, 480, 60, D3DFMT_X8R8G8B8};
        return S_OK;
    };
    deviceTable.GetCreationParameters = [](IDirect3DDevice9*, D3DDEVICE_CREATION_PARAMETERS* parameters) {
        *parameters = {0, D3DDEVTYPE_HAL, nullptr, 0};
        return S_OK;
    };
    deviceTable.GetDeviceCaps = [](IDirect3DDevice9*, D3DCAPS9* caps) {
        trace.push_back(7);
        *caps = {};
        caps->TextureCaps = D3DPTEXTURECAPS_MIPCUBEMAP;
        caps->Caps2 = D3DCAPS2_CANAUTOGENMIPMAP;
        return S_OK;
    };
    deviceTable.CreateTexture = [](IDirect3DDevice9*, UINT width, UINT height, UINT levels, DWORD usage,
                                   D3DFORMAT format, D3DPOOL pool, IDirect3DTexture9** result, HANDLE* shared) {
        trace.insert(trace.end(), {23, width, height, levels, usage, Word(format), Word(pool), Word(shared)});
        return Allocate(colors, textureTable, result);
    };
    deviceTable.CreateCubeTexture = [](IDirect3DDevice9*, UINT edge, UINT levels, DWORD usage, D3DFORMAT format,
                                       D3DPOOL pool, IDirect3DCubeTexture9** result, HANDLE* shared) {
        trace.insert(trace.end(), {25, edge, levels, usage, Word(format), Word(pool), Word(shared)});
        return Allocate(cubes, cubeTable, result);
    };
    textureTable.Release = Release<IDirect3DTexture9>;
    cubeTable.Release = Release<IDirect3DCubeTexture9>;
    textureTable.SetAutoGenFilterType = AutoFilter<IDirect3DTexture9>;
    cubeTable.SetAutoGenFilterType = AutoFilter<IDirect3DCubeTexture9>;
}

bool __cdecl Query(const Display*, int capability)
{
    trace.push_back(capability);
    return capability == 11 && depthSupported;
}

const DisplayFormat* __cdecl Native(const Display*, const DisplayFormat*) { return nullptr; }
float __cdecl MaxAnisotropy(const Display*) { return 1.0f; }

__declspec(noinline) bool __cdecl RetailReCreate(Display* display)
{
    const auto entry = retail + 0xbf40;
    bool result;
    __asm {
        mov ebx, display
        call entry
        mov result, al
    }
    return result;
}

void Snapshot(const DX9TextureRegistry& registry, const Owners& owners)
{
    Require(registry.Count() == owners.size() - 1, "only render targets registered");
    trace.push_back(registry.Count());
    for (auto entry = registry.First(); entry != registry.End(); ++entry) {
        const auto& data = *entry;
        const auto owner = std::find_if(owners.begin(), owners.end(), [&](const auto& texture) {
            return texture.get() == data.texture;
        });
        Require(owner != owners.end() && owner != owners.begin(), "registered owner");
        trace.insert(trace.end(), {Word(owner - owners.begin()), Word(data.size.w), Word(data.size.h), data.levels,
                                   data.depth, data.usage, Word(data.format), Word(data.pool)});
    }
    for (const auto& texture : owners) {
        const auto* words = reinterpret_cast<const Word*>(texture.get());
        const auto* bytes = reinterpret_cast<const unsigned char*>(texture.get());
        trace.insert(trace.end(), {words[1], bytes[0x2c] & 7u, words[0x3c / 4], words[0x40 / 4],
                                   words[0x44 / 4], words[0x48 / 4], words[0x4c / 4], bytes[0x50]});
    }
}

void Run(bool original, const char* directory)
{
    const auto table = reinterpret_cast<void* const*>(retail + 0x14dfc);
    auto create = original ? reinterpret_cast<decltype(&DX9CreateTexture)>(table[38]) : DX9CreateTexture;
    auto destroy = original ? reinterpret_cast<decltype(&DX9DestroyTextureBuffers)>(retail + 0xbe40)
                            : DX9DestroyTextureBuffers;
    auto restore = original ? RetailReCreate : DX9ReCreateTextureBuffers;
    void* slots[39]{};
    slots[7] = reinterpret_cast<void*>(Query);
    slots[9] = reinterpret_cast<void*>(Native);
    slots[10] = reinterpret_cast<void*>(MaxAnisotropy);
    slots[38] = reinterpret_cast<void*>(create);
    TestDisplay storage{};
    storage.slots = slots;
    storage.api = &api;
    storage.device = &device;
    auto* display = reinterpret_cast<Display*>(&storage);
    Require(&DX9RegisteredTextures(display) == &storage.registry, "display registry offset");
    if (original) {
        using InitializeFormats = void(__cdecl*)(Display*, const void*);
        reinterpret_cast<InitializeFormats>(table[143])(display, nullptr);
    } else {
        Require(InitializeLocalDX9Formats(directory, display), "local InitializeFormats (matching linker map)");
    }
    trace.clear();
    allocations = calls = failAt = 0;
    depthSupported = true;
    destroy(display);
    Require(restore(display) && trace.empty(), "empty registry");
    const auto module = original ? reinterpret_cast<HMODULE>(retail) : GetModuleHandleA("RenderDirectX9_7c.dll");
    const auto vtable = GetProcAddress(module, textureTableName);
    Require(vtable && (Word(vtable) == Word(retail + 0x1448c)) == original, "distinct texture tables");
    constexpr int dimensions[] = {0, 0, 1, 1, 3};
    Owners owners;
    for (unsigned index = 0; index < 22; ++index) {
        auto* texture = create(display);
        Require(texture && texture->GetDisplay() == display, "texture factory");
        owners.emplace_back(texture);
        const int dimension = dimensions[index % std::size(dimensions)];
        const int edge = 8 << (index % 4);
        RenderTextureConstruct target(static_cast<TextureTarget>(index ? (index % 2 ? 3 : 1) : 0),
                                      false, false, false, nullptr);
        DisplayFormat format(index % 2 ? DFORMAT_DEFAULT : static_cast<DFormatId>(8));
        Require(texture->Create({edge, dimension == 1 ? edge : 8}, format, static_cast<TextureDimension>(dimension),
                                2, static_cast<TextureAutoMip>(index % 2), index + 1, 1.0f,
                                {}, {}, {}, {}, {}, {}, target), "texture creation");
    }
    owners.emplace_back(owners[1]->CreateInstance());
    Require(owners.back() != nullptr, "clone via display slot 38");
    Snapshot(storage.registry, owners);
    for (const auto& owner : owners)
        Require(*reinterpret_cast<const Word*>(owner.get()) == Word(vtable), "factory texture table");
    struct Attempt { unsigned fault; bool depth; };
    constexpr Attempt attempts[] = {{1, true}, {2, true}, {3, true}, {0, true}, {0, false}};
    for (const auto& [fault, depth] : attempts) {
        destroy(display);
        Require(live.size() == 1, "only managed texture survives loss");
        Snapshot(storage.registry, owners);
        destroy(display);
        if (fault == 1) owners.erase(owners.begin() + 10);
        calls = 0;
        failAt = fault;
        depthSupported = depth;
        Require(restore(display) == !fault, "aggregate restore result");
        Require(calls >= storage.registry.Count(), "continued after failure");
        Snapshot(storage.registry, owners);
    }
    owners.clear();
    Require(live.empty() && storage.registry.IsEmpty(), "final release and unregister");
}
}

int main(int argc, char** argv)
{
    if (argc != 2) {
        std::printf("usage: diff_rdx9_resources <bin dir>\n");
        return 2;
    }
    const auto module = LoadLibraryA((std::string(argv[1]) + "\\RenderDirectX9_7c_orig.dll").c_str());
    retail = reinterpret_cast<unsigned char*>(module);
    Require(module && GetProcAddress(module, textureTableName) ==
            reinterpret_cast<FARPROC>(retail + 0x1448c), "61388 texture table");
    const auto table = reinterpret_cast<void* const*>(retail + 0x14dfc);
    Require(table[38] == retail + 0x6a40 && table[143] == retail + 0x95b0, "61388 display table");
    PrepareDevice();
    Run(true, argv[1]);
    const auto expected = trace;
    Run(false, argv[1]);
    if (trace != expected) {
        const auto diff = std::mismatch(trace.begin(), trace.end(), expected.begin(), expected.end());
        std::printf("mismatch at word %zu, lengths %zu/%zu\n", size_t(diff.first - trace.begin()),
                    trace.size(), expected.size());
        return 1;
    }
    std::printf("DX9 resources: %zu trace words, 0 mismatches\n", trace.size());
    return 0;
}
