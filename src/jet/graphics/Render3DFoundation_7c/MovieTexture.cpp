#include "MovieTexture.h"

#include "MoviePlayback.h"
#include "../../core/KernelStandard_7c/X87.h"

namespace Jet {
namespace {

AutoReference<const MovieTextureResource> Share(const MovieTextureResource* resource)
{
    AutoReference<const MovieTextureResource> ref;
    resource->InlineAddReference();
    ref = resource;
    return ref;
}

}

Texture* __cdecl MovieTextureResource::CreateInstance(const PString& name, TextureManager* manager) const
{
    auto* movie = new MovieTexture(name, manager, Share(this), nullptr, {});
    if (movie && movie->IsLoadFailure()) {
        movie->ReleaseReference();
        return nullptr;
    }
    return movie;
}

MovieTexture::MovieTexture(const PString& name, TextureManager* manager, AutoReference<const MovieTextureResource> source,
                           MoviePlayer* player, const Rect& area)
    : Texture(name, manager), area(area), player(player), resource(source)
{
    state = (state & ~(OwnPlayer | Playing)) | Looping;
    Create();
}

MovieTexture::~MovieTexture()
{
    if (player) {
        if (state & OwnPlayer) {
            player->Stop();
            player->Done();
        }
        player->ReleaseReference();
    }
}

Texture* __cdecl MovieTexture::CreateInstance() const
{
    const PString unique = GenerateUniqueName(name);
    return new MovieTexture(unique, manager, resource, nullptr, area);
}

// The original's InitInstance (0x21cf0) returns immediately; CreateInstance opens its own player.
void __cdecl MovieTexture::InitInstance(MovieTexture&) const {}

int __cdecl MovieTexture::FindDim(int value)
{
    const auto n = static_cast<unsigned int>(value);
    if (!(n & (n - 1))) return value;
    unsigned int bits = 0;
    for (auto v = n; v; v >>= 1) ++bits;
    return static_cast<int>(1u << (bits & 31));
}

void __cdecl MovieTexture::Create()
{
    state |= Failed;
    // Retail interns the name up to "-tex" even though the movie file comes from the resource.
    PString base(name);
    if (base.node) {
        auto* cache = PString::Cache();
        const unsigned int pos = cache->Find(base.node, reinterpret_cast<const unsigned char*>("-tex"), 0);
        if (pos < base.Length()) base.node = cache->Del(base.node, pos, base.Length() - pos);
    }
    const auto* source = resource.Get();
    if (source->Lock().code) return;

    Bitmap::Format pixels;
    if (!player) {
        const auto color = source->transparentColor;
        const auto mask = source->transparentMask;
        float rate = source->rate;
        const auto* image = source->alphaImage;
        format = source->GetDisplayFormatId();
        switch (static_cast<int>(format)) {
        case DFORMAT_DEFAULT: pixels = Bitmap::ARGB; break;
        case 3: pixels = Bitmap::XRGB; break;
        case 5: pixels = Bitmap::RGB; break;
        default:
            source->Unlock();
            return;
        }
        player = MoviePlayer::CreateInstance(manager->GetRenderKernel()->GetOS());
        if (!player) {
            source->Unlock();
            return;
        }
        const auto* owner = source->Owner();
        const PString path = owner ? owner->GetFileName(source->movieName) : source->movieName;
        if (player->Init(path.Text(), pixels, source->videoAlphaValid).code) {
            source->Unlock();
            return;
        }
        if (image) player->SetAlphaImage(image);
        if (color != ~0ul) player->SetTransparentColor(color, mask);
        if (rate != 1.0f) {
            X87Copy(rate, rate);
            player->SetRate(rate);
        }
        player->SetLooping(IsLooping());
        const auto& size = player->GetSize();
        area = {0, 0, size.w, size.h};
        state |= OwnPlayer;
        SetRequiresUpdate(true);
    } else {
        player->AddReference();
        pixels = player->GetFormat();
        switch (pixels) {
        case Bitmap::RGB: format = static_cast<DFormatId>(5); break;
        case Bitmap::ARGB: format = DFORMAT_DEFAULT; break;
        case Bitmap::XRGB: format = static_cast<DFormatId>(3); break;
        default:
            source->Unlock();
            return;
        }
    }

    dimensions = {FindDim(area.w), FindDim(area.h)};
    Bitmap blank(dimensions, pixels, nullptr);
    blank.Clear();
    auto* deviceTexture = VCall<DisplayTexture*>(manager->GetRenderKernel()->GetDisplay(), 0x98);
    if (deviceTexture) {
        DisplayFormat displayFormat(format);
        if (deviceTexture->Create(dimensions, displayFormat, source->GetDimension(), source->GetNumMipLevels(),
                                  source->GetAutoMipHint(), source->GetDepth(), source->GetAnisotropyFilterLevel(),
                                  source->GetHint(), source->GetMinFilter(), source->GetMagFilter(),
                                  source->GetMipFilter(), source->GetWrapS(), source->GetWrapT(), {})) {
            deviceTexture->Load(0, displayFormat, blank, 0);
            SetDisplayTexture(deviceTexture);
            alpha = source->GetAlphaHint();
            uploadedFrame = -1;
            state = (state & ~(Failed | Playing | Paused)) | Looping;
        } else {
            delete deviceTexture;
        }
    }
    source->Unlock();
}

void __cdecl MovieTexture::Update(float time)
{
    if ((state & (Failed | OwnPlayer | Paused)) != OwnPlayer) return;
    if (!IsPlaying()) Play(-1.0f);
    X87Copy(time, time);
    player->Update(time);
}

void __cdecl MovieTexture::Activate(int how)
{
    if (!(state & Failed) && !GetActive()) {
        const int frame = player->GetFrameNumber();
        if (frame >= 0 && frame != uploadedFrame) {
            if (state & OwnPlayer) player->Lock();
            if (const Bitmap* bitmap = player->GetFrame(area)) {
                DisplayFormat displayFormat(format);
                auto* target = GetDisplayTexture();
                target->SubLoad(0, {0, 0, bitmap->width, bitmap->height}, displayFormat, *bitmap, 0);
                uploadedFrame = frame;
            }
            if (state & OwnPlayer) player->Unlock();
        }
    }
    Texture::Activate(how);
}

void __cdecl MovieTexture::Bind(unsigned int unit) const
{
    if (state & Failed) manager->GetRenderKernel()->GetDisplay()->SetTexture(0);
    else Texture::Bind(unit);
}

const PString& __cdecl MovieTexture::GetResourceName() const { return resource.Get() ? resource.Get()->GetName() : name; }
bool __cdecl MovieTexture::CanMip() const { return false; }
bool __cdecl MovieTexture::IsLoadFailure() const { return (state & Failed) != 0; }
bool __cdecl MovieTexture::IsPlaying() const { return (state & Playing) != 0; }
bool __cdecl MovieTexture::IsInPause() const { return (state & Paused) != 0; }
bool __cdecl MovieTexture::IsLooping() const { return (state & Looping) != 0; }
float __cdecl MovieTexture::GetTime() const { return player ? player->GetTime() : 0.0f; }
float __cdecl MovieTexture::GetLength() const { return player ? player->GetLength() : 0.0f; }
int __cdecl MovieTexture::GetLastFrame() const { return player ? player->GetFrameNumber() : 0; }
float __cdecl MovieTexture::GetStartU() const { return 0; }
float __cdecl MovieTexture::GetStartV() const { return 0; }

#if defined(_M_IX86)
// The return stays in ST(0); rounding either integer to float before division changes large dimensions.
static __declspec(naked) float __cdecl EndCoordinate(int, int)
{
    __asm {
        fild dword ptr [esp + 4]
        fidiv dword ptr [esp + 8]
        ret
    }
}
#else
static float EndCoordinate(int extent, int dimension)
{
    return static_cast<float>(static_cast<double>(extent) / dimension);
}
#endif

float __cdecl MovieTexture::GetEndU() const { return EndCoordinate(area.w, dimensions.w); }
float __cdecl MovieTexture::GetEndV() const { return EndCoordinate(area.h, dimensions.h); }

void __cdecl MovieTexture::SetLooping(bool loop)
{
    state = (state & ~Looping) | (loop ? Looping : 0);
    if (player) player->SetLooping(loop);
}

bool __cdecl MovieTexture::SetRate(float value)
{
    if (!(state & OwnPlayer) || !player) return false;
    X87Copy(value, value);
    return player->SetRate(value);
}

bool __cdecl MovieTexture::Play(float time)
{
    if (!(state & OwnPlayer) || (IsPlaying() && !IsInPause())) return false;
    if (!IsPlaying()) uploadedFrame = -1;
    // A rejected seek skips Play but still marks the texture playing (0x1e38b).
    bool start = time < 0.0f;
    if (!start) {
        X87Copy(time, time);
        start = player->SetTime(time);
    }
    if (start && !player->Play()) return false;
    state = (state & ~Paused) | Playing;
    return true;
}

bool __cdecl MovieTexture::Pause()
{
    if (!(state & OwnPlayer)) return false;
    if (IsInPause()) return true;
    if (!IsPlaying()) uploadedFrame = -1;
    if (!player->Pause()) return false;
    state |= Playing | Paused;
    return true;
}

bool __cdecl MovieTexture::Stop()
{
    if (!(state & OwnPlayer)) return false;
    if (!IsPlaying()) return true;
    if (!player->Stop()) return false;
    state &= ~(Playing | Paused);
    return true;
}

template <class Apply>
bool MovieTexture::ChangeAlpha(Apply apply)
{
    const auto* source = resource.Get();
    if (!(state & OwnPlayer) || source->Lock().code) return false;
    const bool changed = source->GetAlphaHint() && apply();
    source->Unlock();
    return changed;
}

bool __cdecl MovieTexture::SetTransparentColor(unsigned long color, unsigned long mask)
{
    return ChangeAlpha([&] { return player->SetTransparentColor(color, mask); });
}

bool __cdecl MovieTexture::SetAlphaImage(const Bitmap* image)
{
    return ChangeAlpha([&] { return player->SetAlphaImage(image); });
}

bool __cdecl MovieTexture::SetAlphaImage(const BitmapBaseResource* image)
{
    return ChangeAlpha([&] { return player->SetAlphaImage(image); });
}

}
