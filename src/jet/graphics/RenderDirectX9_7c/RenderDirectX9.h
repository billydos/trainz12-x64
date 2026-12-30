#pragma once

#include <jet/Texture.h>

#include <d3d9.h>

namespace Jet {

class DisplayDirectX9;
class DisplayTextureDirectX9;

FARPROC D3DXProc(const char* name);

class DisplayDescriptorDirectX9 : public DisplayDescriptor {
public:
    DisplayDescriptorDirectX9();
    DisplayDescriptorDirectX9(const DisplayDescriptorDirectX9& other);
    ~DisplayDescriptorDirectX9() override;
    DisplayDescriptorDirectX9& operator=(const DisplayDescriptorDirectX9& other);

    void __cdecl Initialize(DisplayDirectX9* display);
    void __cdecl Destroy();

private:
    IDirect3D9* direct3D;
    IDirect3DDevice9* device;
};
JET_LAYOUT32(sizeof(DisplayDescriptorDirectX9) == 0x24);

class DirectXFormat {
public:
    unsigned char flags;
    int blockBytes;
    D3DFORMAT format;
    int pixelBytes;
    DirectXFormat* fallback;
    DisplayFormat convertTo;
};
JET_LAYOUT32(sizeof(DirectXFormat) == 0x20);

struct TextureCreationData {
    Size size;
    unsigned levels;
    unsigned depth;
    DWORD usage;
    D3DFORMAT format;
    D3DPOOL pool;
    DisplayTextureDirectX9* texture;
};
JET_LAYOUT32(sizeof(TextureCreationData) == 0x20);

class DisplayTextureDirectX9 : public DisplayTexture {
public:
    JET_HEAP_OBJECT
    explicit DisplayTextureDirectX9(Display* display);
    DisplayTextureDirectX9(const DisplayTextureDirectX9& other);
    ~DisplayTextureDirectX9() override;
    DisplayTextureDirectX9& operator=(const DisplayTextureDirectX9& other);

    bool __cdecl Create(const Size& size, const DisplayFormat& format, TextureDimension dimension, unsigned mips,
                        TextureAutoMip autoMip, unsigned depth, float anisotropy, TextureHint hint,
                        TextureFilter minFilter, TextureFilter magFilter, TextureFilter mipFilter,
                        TextureWrap wrapS, TextureWrap wrapT, const RenderTextureConstruct& construct) override;
    void __cdecl Destroy() override;
    bool __cdecl Load(unsigned level, DisplayFormat& format, const Bitmap& bitmap, unsigned face) override;
    bool __cdecl SubLoad(unsigned level, const Rect& area, DisplayFormat& format, const Bitmap& bitmap,
                         unsigned face) override;
    bool __cdecl SubloadFromFrame(unsigned level, const Point& at, const Rect& area, unsigned face) override;
    bool __cdecl Bind(unsigned unit) const override;
    bool __cdecl Bind(unsigned unit, bool keep, float anisotropy, TextureWrap wrapS, TextureWrap wrapT,
                      TextureFilter minFilter, TextureFilter magFilter, TextureFilter mipFilter) override;
    void __cdecl CopyMipToMip(DisplayTexture* from, int fromLevel, DisplayTexture* to, int toLevel) override;
    DisplayTexture* __cdecl CreateInstance() const override;
    Bitmap* __thiscall GetBitmap(unsigned level, unsigned face, DisplayFormat& format, DFormatId as) const override;
    DFormatId __cdecl GetJetFormat() const override;
    void __cdecl CopySamplerAttributesFrom(DisplayTexture* from) override;
    void __cdecl RefreshFromChangedSettings() override;
    void* __cdecl GetAPITexture() const override;
    virtual IDirect3DTexture9* __cdecl GetDXBuffer() const;
    virtual IDirect3DCubeTexture9* __cdecl GetDXCubeBuffer() const;
    virtual IDirect3DSurface9* __cdecl GetSurface(unsigned level, unsigned face) const;
    virtual IDirect3DSurface9* __cdecl GetDepthSurface(unsigned level, unsigned face) const;

    void __cdecl DestroyD3DTextureBuffer();
    bool __cdecl ReCreateD3DTextureBuffer(const TextureCreationData& data);

protected:
    static int mipCubeMapSupport;
    static int mipVolumeMapSupport;
    static bool canAutoMip;

    DisplayDirectX9* __cdecl GetDisplayDX9() const;
    IDirect3DDevice9* __cdecl GetDevice() const;
    void __cdecl InitInstance(DisplayTextureDirectX9& to) const;
    DirectXFormat* __cdecl CheckFormat(DisplayFormat& format, void*& data, int& pitch, int& left, int& top,
                                       int width, int height);
    void __cdecl Upload(IDirect3DSurface9* surface, DirectXFormat* format, void* data, int left, int top,
                        int width, int height, int pitch);

private:
    static HRESULT CopySurface(IDirect3DSurface9* destination, const RECT* to,
                               IDirect3DSurface9* source, const RECT* from);
    Size MipExtent(unsigned level) const;
    bool FetchSurface(TextureDimension kind, unsigned level, unsigned face, IDirect3DSurface9*& surface) const;
    bool UploadBitmap(unsigned level, unsigned face, const Rect* area, DisplayFormat& format, const Bitmap& bitmap);

    mutable unsigned unit;
    IDirect3DTexture9* texture;
    IDirect3DCubeTexture9* cube;
    IDirect3DVolumeTexture9* volume;
    IDirect3DTexture9* depthTexture;
    int firstLevel;
    bool registered;
    DFormatId formatId;
    D3DTEXTUREFILTERTYPE minFilter;
    D3DTEXTUREFILTERTYPE mipFilter;
    D3DTEXTUREFILTERTYPE magFilter;
    D3DTEXTUREADDRESS addressU;
    D3DTEXTUREADDRESS addressV;
};
JET_LAYOUT32(sizeof(DisplayTextureDirectX9) == 0x6c);

}
