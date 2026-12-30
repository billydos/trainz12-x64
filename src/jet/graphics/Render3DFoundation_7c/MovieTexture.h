#pragma once

#include <jet/InputSystem.h>
#include <jet/KernelResources.h>
#include <jet/Texture.h>

namespace Jet {

class MoviePlayer;

class MovieTextureResource : public TextureResource, public ResourceObserver {
public:
    MovieTextureResource(const PString& name, const ResourceDatabase* owner);
    MovieTextureResource(const MovieTextureResource& other);
    MovieTextureResource& operator=(const MovieTextureResource& other);
    ~MovieTextureResource() override;
    JET_HEAP_ARRAYS

    Result __cdecl Lock() const override;
    bool __cdecl LoadAll() const override;
    Result __cdecl IsAllLoaded() const override;
    bool __cdecl GetMustResetWhenFinished() const override;
    bool __cdecl IsAvailable() const override;
    TextureAlpha __cdecl GetAlphaHint() const override;
    TextureDimension __cdecl GetDimension() const override;
    unsigned int __cdecl GetDepth() const override;
    Size __cdecl GetSize() const override;
    float __cdecl GetAnisotropyFilterLevel() const override;
    void __cdecl GetFileCompression(char* const out) const override;
    Result __cdecl Load(DisplayTexture* texture) const override;
    Texture* __cdecl CreateInstance(const PString& name, TextureManager* manager) const override;
    DFormatId __cdecl GetImageFormatId() const override;
    DFormatId __cdecl GetDisplayFormatId() const override;
    TextureHint __cdecl GetHint() const override;
    TextureWrap __cdecl GetWrapS() const override;
    TextureWrap __cdecl GetWrapT() const override;
    TextureFilter __cdecl GetMinFilter() const override;
    TextureFilter __cdecl GetMagFilter() const override;
    TextureFilter __cdecl GetMipFilter() const override;
    unsigned int __cdecl GetNumMipLevels() const override;
    TextureAutoMip __cdecl GetAutoMipHint() const override;

    const PString& __cdecl GetMovieName() const;
    const BitmapBaseResource* __cdecl GetAlphaImage() const;
    unsigned long __cdecl GetTransparentColor() const;
    unsigned long __cdecl GetTransparentMask() const;
    float __cdecl GetRate() const;
    bool __cdecl IsVideoAlphaValid() const;
    void __cdecl SetAlphaHint(TextureAlpha hint) const;

protected:
    Result __cdecl Load(const char* name) override;
    Result __cdecl LoadTxt(const char* name) override;
    Result __cdecl LoadComplete() override;
    void __cdecl OnLoadNotify() const override;
    unsigned int __cdecl CalculateSize() const override;
    unsigned int __cdecl CalculateDataSize() const override;
    const Bitmap* __cdecl GetMip(unsigned int level, unsigned int face, const Size& size) const override;
    void __cdecl OnLoad(const Resource* resource) const override;
    bool __cdecl LoadConfigData(const ConfigData& config);
    bool __cdecl LookUpEnum(String& text, const EnumCheck* table, unsigned int count, int& value);
    void __cdecl UpdateAlphaHint() const;

private:
    void CopyOptions(const MovieTextureResource& other);
    void ReleaseImage() const;

public:
    PString movieName;  // +0x68
    signed char wrapS, wrapT, minFilter, magFilter, mipFilter;
    float anisotropy;
    unsigned long transparentColor, transparentMask;
    TextureAutoMip autoMip;
    float rate;
    mutable bool videoAlphaValid;
    alignas(4) mutable signed char alphaHint;
    mutable const BitmapBaseResource* alphaImage;
};
JET_LAYOUT32(sizeof(MovieTextureResource) == 0x94 && offsetof(MovieTextureResource, movieName) == 0x68);
JET_LAYOUT32(offsetof(MovieTextureResource, anisotropy) == 0x74 && offsetof(MovieTextureResource, alphaHint) == 0x8c);

class MovieTexture : public Texture {
public:
    MovieTexture(const PString& name, TextureManager* manager, AutoReference<const MovieTextureResource> resource,
                 MoviePlayer* player, const Rect& area);
    JET_HEAP_ARRAYS

    Texture* __cdecl CreateInstance() const override;
    bool __cdecl IsLoadFailure() const override;
    const PString& __cdecl GetResourceName() const override;
    void __cdecl Activate(int how) override;
    void __cdecl Update(float time) override;
    void __cdecl Bind(unsigned int unit) const override;
    virtual bool __cdecl CanMip() const;  // 23

    float __cdecl GetStartU() const;
    float __cdecl GetStartV() const;
    float __cdecl GetEndU() const;
    float __cdecl GetEndV() const;
    bool __cdecl SetRate(float value);
    bool __cdecl Play(float time);
    bool __cdecl Pause();
    bool __cdecl Stop();
    float __cdecl GetTime() const;
    float __cdecl GetLength() const;
    int __cdecl GetLastFrame() const;
    void __cdecl SetLooping(bool loop);
    bool __cdecl IsPlaying() const;
    bool __cdecl IsInPause() const;
    bool __cdecl IsLooping() const;
    bool __cdecl SetTransparentColor(unsigned long color, unsigned long mask);
    bool __cdecl SetAlphaImage(const Bitmap* image);
    bool __cdecl SetAlphaImage(const BitmapBaseResource* image);

protected:
    ~MovieTexture() override;
    virtual void __cdecl Create();  // 24
    void __cdecl InitInstance(MovieTexture& instance) const;
    int __cdecl FindDim(int value);

private:
    template <class Apply> bool ChangeAlpha(Apply apply);
    enum : unsigned char { OwnPlayer = 1, Failed = 2, Playing = 4, Paused = 8, Looping = 16 };

public:
    unsigned char state;
    Rect area;
    int uploadedFrame;
    Size dimensions;
    DFormatId format;
    MoviePlayer* player;
    AutoReference<const MovieTextureResource> resource;
};
JET_LAYOUT32(sizeof(MovieTexture) == 0x60 && offsetof(MovieTexture, area) == 0x38);
JET_LAYOUT32(offsetof(MovieTexture, dimensions) == 0x4c && offsetof(MovieTexture, resource) == 0x5c);

}
