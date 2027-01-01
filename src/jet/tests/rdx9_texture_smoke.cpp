#include "../graphics/RenderDirectX9_7c/DisplayResources.h"
#include "../graphics/RenderDirectX9_7c/DisplayCaps.h"
#include <jet/VCall.h>
#include "rdx9_private.h"

#include <array>
#include <cstdio>
#include <memory>

namespace {
using namespace Jet;

unsigned Pixel(unsigned face, unsigned level, int column, int row)
{
    return 0x91000000u | (face << 16) | (level << 12) | (column << 8) | row;
}

bool CheckPixels(const DisplayTexture& texture, unsigned faces)
{
    for (unsigned face = 0; face < faces; ++face) {
        for (unsigned level : {0u, 1u}) {
            DisplayFormat format;
            Bitmap* result = texture.GetBitmap(level, face, format, DFORMAT_DEFAULT);
            if (!result) return false;
            const int size = 8 >> level;
            bool valid = format.id == DFORMAT_DEFAULT && result->width == size && result->height == size;
            for (int row = 0; valid && row < size; ++row) {
                for (int column = 0; column < size; ++column) {
                    if (result->Pixel({column, row}).argb != Pixel(face, level, column, row)) valid = false;
                }
            }
            result->~Bitmap();
            Alloc::Delete(result);
            if (!valid) return false;
        }
    }
    return true;
}

bool CheckTransfers(Display* display, IDirect3DDevice9* device)
{
    IDirect3DSurface9* back = nullptr;
    if (FAILED(device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &back))) return false;
    D3DSURFACE_DESC info;
    back->GetDesc(&info);
    back->Release();
    auto& size = *reinterpret_cast<Size*>(reinterpret_cast<unsigned char*>(display) + 0x28c);
    size = {int(info.Width), int(info.Height)};
    const Rect sample{1, 0, 2, 2};
    unsigned pixels[4]{};
    D3DRECT row{0, size.h - 1, size.w, size.h};
    if (FAILED(device->Clear(0, nullptr, D3DCLEAR_TARGET, 0xff225588, 1, 0)) ||
        FAILED(device->Clear(1, &row, D3DCLEAR_TARGET, 0xff77aa11, 1, 0)) ||
        !VCall<bool>(display, 0xd4, &sample, pixels) || (pixels[0] & 0xffffff) != 0x77aa11 ||
        (pixels[3] & 0xffffff) != 0x225588 || VCall<unsigned>(display, 0x8c) != 0) return false;
    for (int dim : {8, 2, 1}) {
        Bitmap source({dim, dim}, Bitmap::ARGB, nullptr);
        source.Clear(0xffff0000);
        Bitmap* result = nullptr;
        if (VCall<bool>(display, 0x148, &result, &source, 1, 1) ||
            !VCall<bool>(display, 0x148, &result, &source, 10, 1) || !result) return false;
        const bool valid = result->dataSize == (dim == 8 ? 32 : 8) &&
                           result->width == dim && result->height == dim &&
                           *reinterpret_cast<unsigned short*>(result->GetPtr()) == 0xf800;
        result->~Bitmap();
        Alloc::Delete(result);
        if (!valid) return false;
    }
    return true;
}

bool Exercise(IDirect3D9* api, IDirect3DDevice9* device, bool cube)
{
    void* slots[155]{};
    const auto install = reinterpret_cast<void(__cdecl*)(void**)>(DX9Private(".", "?DX9InstallDisplaySlots@Jet@@"));
    if (!install) return false;
    install(slots);
    std::array<uintptr_t, 0x4690 / sizeof(uintptr_t)> storage{};
    storage[0] = reinterpret_cast<uintptr_t>(slots);
    storage[0xf04 / sizeof(uintptr_t)] = reinterpret_cast<uintptr_t>(api);
    storage[0xf08 / sizeof(uintptr_t)] = reinterpret_cast<uintptr_t>(device);
    storage[0x468c / sizeof(uintptr_t)] = reinterpret_cast<uintptr_t>(device);
    auto* display = reinterpret_cast<Display*>(storage.data());
    Options options;
    if (!DX9InitializeCaps(display, &options)) return false;
    if (!VCall<bool>(display, 0x260, false) || (cube && !VCall<bool>(display, 0x1c, 27))) return false;
    VCall<void>(display, 0x23c, &options);
    if (!cube && !CheckTransfers(display, device)) return false;
    VCall<void>(display, 0x2c, 2.0f);
    const float maximum = VCall<float>(display, 0x28);
    std::unique_ptr<DisplayTexture> texture(DX9CreateTexture(display));
    DisplayFormat format(DFORMAT_DEFAULT);
    const unsigned faces = cube ? 6 : 1;
    if (!texture->Create({8, 8}, format, static_cast<TextureDimension>(cube), 2, {}, faces, 4.0f,
                         {}, {}, {}, {}, {}, {}, {}) || texture->GetNumMipLevels() != 2 ||
        texture->GetAnisotropy() != maximum) return false;
    for (unsigned face = 0; face < faces; ++face) {
        for (unsigned level : {0u, 1u}) {
            const int size = 8 >> level;
            Bitmap image({size, size}, Bitmap::ARGB, nullptr);
            for (int row = 0; row < size; ++row)
                for (int column = 0; column < size; ++column)
                    image.Pixel({column, row}, PackedColor{Pixel(face, level, column, row)});
            if (!texture->Load(level, format, image, face)) return false;
        }
    }
    if (!texture->Bind(0)) return false;
    IDirect3DBaseTexture9* bound = nullptr;
    if (FAILED(device->GetTexture(0, &bound)) || !bound) return false;
    const bool typeMatches = bound->GetType() == (cube ? D3DRTYPE_CUBETEXTURE : D3DRTYPE_TEXTURE);
    bound->Release();
    if (FAILED(device->SetTexture(0, nullptr)) || !typeMatches || !CheckPixels(*texture, faces)) return false;
    std::unique_ptr<DisplayTexture> copy(texture->CreateInstance());
    texture.reset();
    return copy && CheckPixels(*copy, faces);
}
}

int main()
{
    if (GetModuleHandleA("RenderDirectX9_7c_orig.dll") || !GetModuleHandleA("RenderDirectX9_7c.dll")) return 2;
    HWND window = CreateWindowA("STATIC", "", WS_OVERLAPPEDWINDOW, 0, 0, 64, 64, nullptr, nullptr, nullptr, nullptr);
    if (!window) return 2;
    auto* api = Direct3DCreate9(D3D_SDK_VERSION);
    D3DPRESENT_PARAMETERS params{};
    params.Windowed = TRUE;
    params.SwapEffect = D3DSWAPEFFECT_DISCARD;
    params.hDeviceWindow = window;
    IDirect3DDevice9* device = nullptr;
    const HRESULT status = api ? api->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, window,
        D3DCREATE_SOFTWARE_VERTEXPROCESSING, &params, &device) : E_FAIL;
    const bool texture = SUCCEEDED(status) && Exercise(api, device, false);
    const bool cube = SUCCEEDED(status) && Exercise(api, device, true);
    const HRESULT reset = cube ? device->Reset(&params) : E_FAIL;
    const bool restored = SUCCEEDED(reset) && Exercise(api, device, false) && Exercise(api, device, true);
    const auto refs = device ? device->Release() : 0;
    if (api) api->Release();
    DestroyWindow(window);
    std::printf("D3D9 device=%08lx 2D=%d cube=%d outstanding device refs=%lu\n", status, texture, cube, refs);
    std::printf("D3D9 windowed reset=%08lx restored=%d\n", reset, restored);
    return restored && !refs && !GetModuleHandleA("RenderDirectX9_7c_orig.dll") ? 0 : 1;
}
