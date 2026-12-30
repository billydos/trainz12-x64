#include "DisplayFormats.h"

#include <initializer_list>
#include <iterator>

namespace Jet {

bool __cdecl Convert(const DisplayFormat& from, const DisplayFormat& to, void*& data, int& pitch,
                     int& left, int& top, int width, int height);

namespace {

constexpr unsigned char kNative = 1;
constexpr unsigned char kCompressed = 2;
DirectXFormat formats[kDX9FormatCount]{};
JET_LAYOUT32(offsetof(DirectXFormat, fallback) == 0x10 && offsetof(DirectXFormat, convertTo) == 0x14);

struct TextureFormat {
    D3DFORMAT format;
    int pixelBytes;
    int blockBytes;
};

constexpr TextureFormat textureFormats[] = {
    {}, {D3DFMT_A8R8G8B8, 4}, {D3DFMT_A8B8G8R8, 4}, {D3DFMT_X8R8G8B8, 4}, {D3DFMT_X8B8G8R8, 4},
    {D3DFMT_R8G8B8, 3}, {}, {D3DFMT_A4R4G4B4, 2}, {D3DFMT_R5G6B5, 2}, {D3DFMT_X1R5G5B5, 2},
    {D3DFMT_DXT1, 3, 8}, {D3DFMT_DXT3, 4, 16}, {D3DFMT_DXT5, 4, 16},
    {D3DFMT_L8, 1}, {D3DFMT_L16, 2}, {D3DFMT_A8L8, 2}, {D3DFMT_A8, 1},
    {D3DFMT_D16, 2}, {D3DFMT_D24X8, 4}, {D3DFMT_D32, 4}
};

void SetFallbacks(std::initializer_list<unsigned> sources, std::initializer_list<unsigned> candidates)
{
    FastDynamicArray<unsigned> priority;
    for (unsigned id : candidates) priority.Add(id);
    for (unsigned id : sources) {
        auto& entry = formats[id];
        if (entry.flags & kNative) continue;
        for (auto target = priority.First(); target != priority.End(); ++target) {
            if (!(formats[*target].flags & kNative)) continue;
            entry.fallback = &formats[*target];
            entry.convertTo.Set(static_cast<DFormatId>(*target));
            break;
        }
    }
}

DirectXFormat* ClassifiedEntry(const DisplayFormat& format)
{
    format.Classify();
    return DX9FormatEntry(format.id);
}

}

void __cdecl DX9InitializeFormats(Display* display, const Options*)
{
    auto* bytes = reinterpret_cast<unsigned char*>(display);
    auto& api = *reinterpret_cast<IDirect3D9**>(bytes + 0xf04);
    auto& device = *reinterpret_cast<IDirect3DDevice9**>(bytes + 0xf08);
    D3DDISPLAYMODE mode{};
    D3DDEVICE_CREATION_PARAMETERS parameters{};
    device->GetDisplayMode(0, &mode);
    device->GetCreationParameters(&parameters);
    for (unsigned id = 1; id < std::size(textureFormats); ++id) {
        const auto& candidate = textureFormats[id];
        if (candidate.format == D3DFMT_UNKNOWN) continue;
        if (FAILED(api->CheckDeviceFormat(parameters.AdapterOrdinal, parameters.DeviceType, mode.Format,
                                          0, D3DRTYPE_TEXTURE, candidate.format))) continue;
        auto& entry = formats[id];
        entry.flags |= kNative;
        entry.format = candidate.format;
        entry.pixelBytes = candidate.pixelBytes;
        if (candidate.blockBytes) {
            entry.flags |= kCompressed;
            entry.blockBytes = candidate.blockBytes;
        }
    }

    const std::initializer_list<unsigned> alpha = {1, 2, 7};
    const std::initializer_list<unsigned> color = {5, 6, 3, 4, 8, 9};
    SetFallbacks(alpha, alpha);
    SetFallbacks({3, 4, 5, 6, 8, 9, 10, 11, 12}, color);
    SetFallbacks({13}, color);
    SetFallbacks({14}, {13, 5, 6, 3, 4, 8, 9});
    SetFallbacks({15, 16}, alpha);
}

bool __cdecl DX9SupportsCompression(const Display*, unsigned compression)
{
    if (compression == 1) return (formats[10].flags & kNative) != 0;
    return compression == 0 && (formats[10].flags & formats[11].flags & formats[12].flags & kNative) != 0;
}

DirectXFormat* __cdecl DX9FormatEntry(unsigned id)
{
    return id < kDX9FormatCount ? &formats[id] : nullptr;
}

const DisplayFormat* __cdecl DX9ConversionTarget(const Display*, const DisplayFormat* format)
{
    auto* entry = ClassifiedEntry(*format);
    return entry && !(entry->flags & kNative) ? &entry->convertTo : nullptr;
}

DirectXFormat* __cdecl DX9ResolveFormat(const DisplayFormat& format)
{
    auto* entry = ClassifiedEntry(format);
    return entry && !(entry->flags & kNative) ? entry->fallback : entry;
}

DirectXFormat* __cdecl DX9CheckFormat(const DisplayFormat& format, void*& data, int& pitch,
                                      int& left, int& top, int width, int height)
{
    auto* entry = ClassifiedEntry(format);
    if (!entry || (entry->flags & kNative)) return entry;
    if (entry->fallback && !Convert(format, entry->convertTo, data, pitch, left, top, width, height)) return nullptr;
    return entry->fallback;
}

}
