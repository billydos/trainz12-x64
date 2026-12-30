#include "MoviePlayback.h"
#include "MovieTexture.h"
#include "../../core/KernelStandard_7c/X87.h"

namespace Jet {
namespace {

enum : unsigned long { Loop = 1, VideoAlpha = 2, AlphaImage = 4, ColorKey = 8 };

struct MovieWrap {
    TextureWrap s = TextureResource::GetDefaultWrapS();
    TextureWrap t = TextureResource::GetDefaultWrapT();

    MovieWrap()
    {
        TextureResource::SetDefaultWrapS(static_cast<TextureWrap>(1));
        TextureResource::SetDefaultWrapT(static_cast<TextureWrap>(1));
    }

    void Restore() const
    {
        TextureResource::SetDefaultWrapS(s);
        TextureResource::SetDefaultWrapT(t);
    }
};

PString TextureName(const PString& name)
{
    const unsigned n = name.Length();
    if (name.Text() && (AnsiString::FindIgnoreCase(name.Text(), n, "-tex", 0) != -1 ||
                        (n > 6 && AnsiString::FindIgnoreCase(name.Text(), n, ".movie", n - 6) != -1)))
        return name;
    PString result(name);
    result.node = PString::Cache()->Ins(result.node, reinterpret_cast<const unsigned char*>("-tex"), n);
    return result;
}

int LastTile(int size, int step)
{
    const int remainder = size % step;
    return remainder ? remainder : step;
}

}  // namespace

unsigned long MovieCanvas::uniqueTexId = 0;

MovieCanvas::MovieCanvas(const PString& name, int priority, bool flag) : Overlay(name, priority, flag) {}
MovieCanvas::MovieCanvas(LayerGroup* group, const PString& name, int priority, bool flag)
    : Overlay(group, name, priority, flag) {}

// A copy retains each texture, but copies the player and its ownership bit verbatim.
MovieCanvas::MovieCanvas(const MovieCanvas& other)
    : Overlay(other), options(other.options), frameSize(other.frameSize), tileSize(other.tileSize),
      position(other.position), extent(other.extent), declaration(other.declaration), columns(other.columns),
      rows(other.rows), tiles(other.tiles), player(other.player), ownsPlayer(other.ownsPlayer)
{
    X87Copy(opacity, other.opacity);
}

MovieCanvas& MovieCanvas::operator=(const MovieCanvas& other)
{
    Overlay::operator=(other);
    options = other.options;
    frameSize = other.frameSize;
    tileSize = other.tileSize;
    SetPosition(other.position);
    SetSize(other.extent);
    X87Copy(opacity, other.opacity);
    declaration = other.declaration;
    columns = other.columns;
    rows = other.rows;
    tiles = other.tiles;
    player = other.player;
    ownsPlayer = other.ownsPlayer;
    return *this;
}

MovieCanvas::~MovieCanvas() { Close(); }

void MovieCanvas::Close()
{
    if (player) {
        player->Stop();
        if (ownsPlayer) player->ReleaseReference();
    }
    player = nullptr;
    tiles.RemoveAll();
    ownsPlayer = 0;
}

void MovieCanvas::ResetMovie(unsigned long flags)
{
    Close();
    options = flags;
    position = {0, 0};
    extent = {1, 1};
    opacity = 1;
}

bool MovieCanvas::Open(const ResourceDatabase* database, const PString& name, unsigned long flags)
{
    ResetMovie(flags);
    auto* manager = Kernel()->GetTextureManager();
    MovieWrap wrap;
    AutoReference<const Resource> found;
    found = database->Get(TextureName(name), 2);
    wrap.Restore();

    AutoReference<const MovieTextureResource> resource;
    const auto* movie = dynamic_cast<const MovieTextureResource*>(found.Get());
    if (!movie) return false;
    movie->InlineAddReference();
    resource = movie;
    if (movie->Lock().code) return false;
    if (!player) {
        player = MoviePlayer::CreateInstance(Kernel()->GetOS());
        if (!player) {
            movie->Unlock();
            return false;
        }
        ownsPlayer = 1;
    }

    const unsigned long color = movie->transparentColor, mask = movie->transparentMask;
    const float rate = movie->rate;
    const auto hint = movie->GetAlphaHint();
    const auto* image = movie->alphaImage;
    if (flags & (VideoAlpha | AlphaImage)) movie->alphaHint = 1;
    else if (hint != 1 && (flags & ColorKey)) movie->alphaHint = 2;
    if (hint || (flags & (VideoAlpha | AlphaImage | ColorKey))) {
        if (image) flags |= AlphaImage;
        if (color != ~0UL) flags |= ColorKey;
        if (movie->videoAlphaValid) flags |= VideoAlpha;
    }

    const auto format = flags & (VideoAlpha | AlphaImage | ColorKey) ? Bitmap::ARGB : Bitmap::XRGB;
    const auto* owner = movie->Owner();
    const PString path = owner ? owner->GetFileName(movie->movieName) : movie->movieName;
    if (player->Init(path.Text(), format, (flags & VideoAlpha) != 0).code) {
        movie->Unlock();
        return false;
    }
    if (image) player->SetAlphaImage(image);
    if (color != ~0UL) player->SetTransparentColor(color, mask);
    if (rate != 1.0f) player->SetRate(rate);
    player->SetLooping((flags & Loop) != 0);
    frameSize = player->GetSize();
    CreateTiles(manager, resource, player);
    return true;
}

bool MovieCanvas::Open(MoviePlayer* source, unsigned long flags)
{
    auto* manager = Kernel()->GetTextureManager();
    ResetMovie(flags);
    MovieWrap wrap;
    AutoReference<MovieTextureResource> movie;
    movie = new MovieTextureResource(PString("User defined MoviePlayer"), nullptr);
    // Retail omits this reference. Without it Lock bins the ownerless resource through a null database.
    movie.Get()->InlineAddReference();
    // Retail leaves the temporary wrap defaults in place on this failure path.
    if (movie.Get()->Lock().code) return false;
    movie.Get()->alphaHint = flags & (VideoAlpha | AlphaImage) ? 1 : (flags & ColorKey ? 2 : 0);
    wrap.Restore();
    frameSize = source->GetSize();
    if (flags & Loop) source->SetLooping(true);
    AutoReference<const MovieTextureResource> resource;
    movie.Get()->InlineAddReference();
    resource = movie.Get();
    CreateTiles(manager, resource, source);
    return true;
}

void MovieCanvas::CreateTiles(TextureManager* manager, const AutoReference<const MovieTextureResource>& resource,
                              MoviePlayer* source)
{
    tileSize = {512, 512};
    columns = (frameSize.w + tileSize.w - 1) / tileSize.w;
    rows = (frameSize.h + tileSize.h - 1) / tileSize.h;
    const int lastWidth = LastTile(frameSize.w, tileSize.w);
    const int lastHeight = LastTile(frameSize.h, tileSize.h);
    tiles.RemoveAll();
    PString name("MovieTexture");
    // The last row and column are emitted even when the reported frame size is zero.
    for (int y = 0;; ++y) {
        const bool lastRow = y >= rows - 1;
        for (int x = 0;; ++x) {
            const bool lastColumn = x >= columns - 1;
            const Rect area{x * tileSize.w, y * tileSize.h, lastColumn ? lastWidth : tileSize.w,
                            lastRow ? lastHeight : tileSize.h};
            name.Setf("MovieTexture:%08x", uniqueTexId++);
            AutoReference<MovieTexture> tile;
            tile = new MovieTexture(name, manager, resource, source, area);
            tiles.Add(tile);
            if (!lastColumn) continue;
            if (!lastRow) break;
            overlayFlags |= 2;
            declaration = VCall<int>(Kernel()->GetDisplay(), 0x10c, 0x13);
            resource.Get()->Unlock();
            player = source;
            return;
        }
    }
}

void MovieCanvas::Update(float time)
{
    if (tiles.IsEmpty()) return;
    player->Update(time);
    player->Lock();
    for (unsigned i = 0; i < tiles.Count(); ++i) tiles[i].Get()->Activate(-1);
    player->Unlock();
}

void MovieCanvas::Render()
{
    if (tiles.IsEmpty()) return;
    auto* display = Kernel()->GetDisplay();
    display->SetAlphaBlendFunction(Src::SRC_SRC_ALPHA, Dst::DST_ONE_MINUS_SRC_ALPHA);
    const auto color = Display::ConvertColor({1, 1, 1, opacity});
    const float dx = tileSize.w * extent.x / frameSize.w;
    const float dy = tileSize.h * extent.y / frameSize.h;
    const float lastWidth = LastTile(frameSize.w, tileSize.w) * extent.x / frameSize.w;
    const float lastHeight = LastTile(frameSize.h, tileSize.h) * extent.y / frameSize.h;
    struct Vertex {
        float x, y, z;
        unsigned long color;
        float u, v;
    };
    for (int y = 0; y < rows; ++y) {
        for (int x = 0; x < columns; ++x) {
            auto* tile = tiles[y * columns + x].Get();
            const float u = static_cast<float>(tile->area.w) / tile->dimensions.w;
            const float v = static_cast<float>(tile->area.h) / tile->dimensions.h;
            const float left = x * dx + position.x, top = y * dy + position.y;
            const float right = (x < columns - 1 ? dx : lastWidth) + left;
            const float bottom = (y < rows - 1 ? dy : lastHeight) + top;
            const Vertex strip[] = {{left, top, 0, color, 0, 0}, {right, top, 0, color, u, 0},
                                    {left, bottom, 0, color, 0, v}, {right, bottom, 0, color, u, v}};
            tile->Bind(0);
            VCall<void>(display, 0xe4, declaration, 4, 2, strip, 4);
        }
    }
}

bool MovieCanvas::SetTransparentColor(unsigned long color, unsigned long mask)
{
    return (options & ColorKey) && player && player->SetTransparentColor(color, mask);
}

bool MovieCanvas::SetAlphaImage(const Bitmap* bitmap)
{
    return (options & AlphaImage) && player && player->SetAlphaImage(bitmap);
}

bool MovieCanvas::SetAlphaImage(const BitmapBaseResource* resource)
{
    return (options & AlphaImage) && player && player->SetAlphaImage(resource);
}

bool MovieCanvas::SetRate(float rate) { return player && player->SetRate(rate); }
bool MovieCanvas::Play(float time) { return player && (time < 0 || player->SetTime(time)) && player->Play(); }
bool MovieCanvas::Pause() { return player && player->Pause(); }
float MovieCanvas::GetTime() const { return player ? player->GetTime() : 0; }
float MovieCanvas::GetLength() const { return player ? player->GetLength() : 0; }
bool MovieCanvas::IsPlaying() const { return player && player->IsPlaying(); }
bool MovieCanvas::IsInPause() const { return player && player->IsInPause(); }
void MovieCanvas::SetOpacity(float value) { opacity = value; }

void MovieCanvas::SetPosition(const Vector2& value)
{
    X87Copy(position.x, value.x);
    X87Copy(position.y, value.y);
}

void MovieCanvas::SetSize(const Vector2& value)
{
    X87Copy(extent.x, value.x);
    X87Copy(extent.y, value.y);
}

}  // namespace Jet
