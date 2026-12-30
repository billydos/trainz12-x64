#include "MovieTexture.h"

#include "../../core/KernelStandard_7c/X87.h"
#include <jet/Config.h>

#include <cstring>
#include <new>

struct EnumCheck {
    const char* name;
    int value;
};

namespace Jet {
namespace {

const PString movieTextureKey("MovieTexture"), alphaKey("Alpha"), alphaHintKey("AlphaHint");
const PString anisotropyKey("Anisotropy"), autoMipKey("AutoMip"), magKey("MagFilter"), minKey("MinFilter");
const PString movieKey("Movie"), rateKey("Rate"), tileKey("Tile"), colorKey("TransColor"), maskKey("TransMask");

const EnumCheck alphas[] = {{"opaque", 0}, {"semitransparent", 1}, {"masked", 2}};
const EnumCheck autoMips[] = {{"none", 0}, {"default", 1}, {"fastest", 2}, {"nicest", 3}};
const EnumCheck filters[] = {{"nearest", 0}, {"linear", 1}, {"default", 2}};

}

MovieTextureResource::MovieTextureResource(const PString& name, const ResourceDatabase* owner)
    : TextureResource(name, owner), wrapS(static_cast<signed char>(GetDefaultWrapS())),
      wrapT(static_cast<signed char>(GetDefaultWrapT())), minFilter(static_cast<signed char>(GetDefaultMinFilter())),
      magFilter(static_cast<signed char>(GetDefaultMagFilter())), mipFilter(1), anisotropy(1), transparentColor(~0ul),
      transparentMask(0), autoMip(), rate(1), videoAlphaValid(false), alphaHint(-1), alphaImage(nullptr)
{
}

void MovieTextureResource::CopyOptions(const MovieTextureResource& other)
{
    wrapS = other.wrapS;
    wrapT = other.wrapT;
    minFilter = other.minFilter;
    magFilter = other.magFilter;
    mipFilter = other.mipFilter;
    X87Copy(anisotropy, other.anisotropy);
    transparentColor = other.transparentColor;
    transparentMask = other.transparentMask;
    autoMip = other.autoMip;
    X87Copy(rate, other.rate);
    videoAlphaValid = other.videoAlphaValid;
    alphaHint = other.alphaHint;
    // As with TextureResource::info, retail copies the pointer without acquiring a reference.
    alphaImage = other.alphaImage;
}

MovieTextureResource::MovieTextureResource(const MovieTextureResource& other)
    : TextureResource(other), movieName(other.movieName)
{
    CopyOptions(other);
}

MovieTextureResource& MovieTextureResource::operator=(const MovieTextureResource& other)
{
    TextureResource::operator=(other);
    movieName = other.movieName;
    CopyOptions(other);
    return *this;
}

MovieTextureResource::~MovieTextureResource()
{
    if (alphaImage) ReleaseImage();
}

void MovieTextureResource::ReleaseImage() const
{
    alphaImage->RemoveObserver(this);
    alphaImage->ReleaseReference();
}

unsigned int __cdecl MovieTextureResource::CalculateSize() const { return sizeof(*this); }
unsigned int __cdecl MovieTextureResource::CalculateDataSize() const { return 0; }
bool __cdecl MovieTextureResource::GetMustResetWhenFinished() const { return false; }
TextureDimension __cdecl MovieTextureResource::GetDimension() const { return {}; }
unsigned int __cdecl MovieTextureResource::GetDepth() const { return 1; }
Size __cdecl MovieTextureResource::GetSize() const { return {0, 0}; }
float __cdecl MovieTextureResource::GetAnisotropyFilterLevel() const { return anisotropy; }
void __cdecl MovieTextureResource::GetFileCompression(char* const out) const { std::memset(out, 0, 8); }
TextureHint __cdecl MovieTextureResource::GetHint() const { return static_cast<TextureHint>(1); }
TextureWrap __cdecl MovieTextureResource::GetWrapS() const { return static_cast<TextureWrap>(wrapS); }
TextureWrap __cdecl MovieTextureResource::GetWrapT() const { return static_cast<TextureWrap>(wrapT); }
TextureFilter __cdecl MovieTextureResource::GetMinFilter() const { return static_cast<TextureFilter>(minFilter); }
TextureFilter __cdecl MovieTextureResource::GetMagFilter() const { return static_cast<TextureFilter>(magFilter); }
TextureFilter __cdecl MovieTextureResource::GetMipFilter() const { return GetDefaultMipFilter(); }
unsigned int __cdecl MovieTextureResource::GetNumMipLevels() const { return 1; }
TextureAutoMip __cdecl MovieTextureResource::GetAutoMipHint() const { return autoMip; }
const Bitmap* __cdecl MovieTextureResource::GetMip(unsigned int, unsigned int, const Size&) const { return nullptr; }
const PString& __cdecl MovieTextureResource::GetMovieName() const { return movieName; }
const BitmapBaseResource* __cdecl MovieTextureResource::GetAlphaImage() const { return alphaImage; }
unsigned long __cdecl MovieTextureResource::GetTransparentColor() const { return transparentColor; }
unsigned long __cdecl MovieTextureResource::GetTransparentMask() const { return transparentMask; }
float __cdecl MovieTextureResource::GetRate() const { return rate; }
bool __cdecl MovieTextureResource::IsVideoAlphaValid() const { return videoAlphaValid; }
TextureAlpha __cdecl MovieTextureResource::GetAlphaHint() const { return static_cast<TextureAlpha>(alphaHint); }
void __cdecl MovieTextureResource::SetAlphaHint(TextureAlpha hint) const { alphaHint = static_cast<signed char>(hint); }
DFormatId __cdecl MovieTextureResource::GetDisplayFormatId() const { return GetImageFormatId(); }

DFormatId __cdecl MovieTextureResource::GetImageFormatId() const
{
    if (!alphaImage) return transparentColor == ~0ul ? static_cast<DFormatId>(3) : DFORMAT_DEFAULT;
    if (alphaImage->Lock().code) return static_cast<DFormatId>(3);
    const auto format = GetAlphaHint() ? DFORMAT_DEFAULT : static_cast<DFormatId>(3);
    alphaImage->Unlock();
    return format;
}

// The movie player, not the resource, supplies the pixels (0x1ac80).
Resource::Result __cdecl MovieTextureResource::Load(DisplayTexture*) const { return 0; }

Resource::Result __cdecl MovieTextureResource::Load(const char* name)
{
    movieName.~PString();
    ::new (&movieName) PString(name);
    return 0;
}

Resource::Result __cdecl MovieTextureResource::LoadTxt(const char* name)
{
    ConfigParser parser;
    if (parser.Parse(Owner()->GetFileName(PString(name)).Text()).code || !LoadConfigData(parser.Root())) return 1;
    if (!alphaImage && (alphaHint == 1 || alphaHint == 2)) videoAlphaValid = true;
    return 0;
}

bool __cdecl MovieTextureResource::LookUpEnum(String& text, const EnumCheck* table, unsigned int count, int& value)
{
    text.ToLower();
    for (unsigned int i = 0; i < count; ++i) {
        if (text == table[i].name) {
            value = table[i].value;
            return true;
        }
    }
    return false;
}

bool __cdecl MovieTextureResource::LoadConfigData(const ConfigData& config)
{
    String text;
    const auto& options = config(movieTextureKey);
    if (&options == &ConfigData::unknownItem) return false;
    const auto& movie = options(movieKey);
    if (&movie == &ConfigData::unknownItem) return false;
    movie >> movieName;

    const auto& image = options(alphaKey);
    if (&image != &ConfigData::unknownItem) {
        image >> text;
        ConvertResourceName(text);
        const Resource* found = Owner()->Get(PString(text), 2);
        const auto* bitmap = dynamic_cast<const BitmapResource*>(found);
        if (!bitmap) {
            if (found) found->ReleaseReference();
            return false;
        }
        alphaImage = bitmap;
        bitmap->SetPriority(GetPriority());
    }

    auto readEnum = [&]<size_t N, class T>(const PString& key, const EnumCheck (&table)[N], T& field) {
        const auto& entry = options(key);
        if (&entry == &ConfigData::unknownItem) return true;
        entry >> text;
        int value;
        if (!LookUpEnum(text, table, N, value)) return false;
        field = static_cast<T>(value);
        return true;
    };
    if (!readEnum(alphaHintKey, alphas, alphaHint)) return false;
    options(anisotropyKey) >> anisotropy;
    if (anisotropy < 1) anisotropy = 1;
    if (!readEnum(autoMipKey, autoMips, autoMip) || !readEnum(magKey, filters, magFilter) ||
        !readEnum(minKey, filters, minFilter)) return false;

    const auto& tile = options(tileKey);
    if (&tile != &ConfigData::unknownItem) {
        tile >> text;
        text.ToLower();
        wrapS = text.Find('s', 0) == -1 ? 1 : 2;
        wrapT = text.Find('t', 0) == -1 ? 1 : 2;
    }
    options(rateKey) >> rate;
    options(colorKey) >> transparentColor;
    transparentColor &= 0xffffff;
    options(maskKey) >> transparentMask;
    transparentMask &= 0xffffff;
    return true;
}

Resource::Result __cdecl MovieTextureResource::Lock() const
{
    const auto result = TextureResource::Lock();
    if (result.code || !alphaImage) return result;
    const auto imageResult = alphaImage->Lock();
    if (imageResult.code) Resource::Unlock();
    else alphaImage->Unlock();
    return imageResult;
}

bool __cdecl MovieTextureResource::LoadAll() const { return Resource::LoadAll(); }

Resource::Result __cdecl MovieTextureResource::IsAllLoaded() const
{
    const auto result = Resource::IsAllLoaded();
    if (result.code || !alphaImage) return result;
    return alphaImage->IsAllLoaded();
}

bool __cdecl MovieTextureResource::IsAvailable() const
{
    return (!alphaImage || alphaImage->Status() == STATUS_AVAILABLE) && Status() == STATUS_AVAILABLE;
}

Resource::Result __cdecl MovieTextureResource::LoadComplete()
{
    if (alphaImage && alphaHint == -1) alphaImage->AddObserver(this);
    return 0;
}

void __cdecl MovieTextureResource::OnLoad(const Resource*) const
{
    if (alphaImage && alphaHint == -1) UpdateAlphaHint();
    if (Status() == STATUS_AVAILABLE) OnLoadNotify();
}

void __cdecl MovieTextureResource::OnLoadNotify() const
{
    if (alphaImage) {
        if (alphaImage->Status() != STATUS_AVAILABLE) return;
    } else if (alphaHint == -1) {
        UpdateAlphaHint();
    }
    Resource::OnLoadNotify();
}

void __cdecl MovieTextureResource::UpdateAlphaHint() const
{
    if (!alphaImage) {
        if (alphaHint == -1) alphaHint = transparentColor == ~0ul ? 0 : 2;
        else videoAlphaValid = true;
        return;
    }
    if (alphaHint == -1) alphaHint = 0;
    if (!alphaImage->Lock().code) {
        const Bitmap* bitmap = alphaImage->GetBitmap();
        const auto format = bitmap->GetFormat();
        if (format == Bitmap::ARGB || format == Bitmap::XRGB || format == Bitmap::INDEX) {
            if (!alphaHint) alphaHint = 2;
            // ARGB stores alpha in the high byte. XRGB and indexed masks use the first byte.
            const int channel = format == Bitmap::ARGB ? 3 : 0;
            const int step = format == Bitmap::INDEX ? 1 : 4;
            for (int y = 0; y < bitmap->height && alphaHint == 2; ++y) {
                const auto* pixel = bitmap->GetPtr({0, y});
                for (int x = 0; x < bitmap->width; ++x, pixel += step) {
                    if (pixel[channel] != 0 && pixel[channel] != 255) {
                        alphaHint = 1;
                        break;
                    }
                }
            }
            alphaImage->Unlock();
            return;
        }
        alphaImage->Unlock();
    }
    ReleaseImage();
    alphaImage = nullptr;
}

}
