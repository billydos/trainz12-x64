#include "FontResource.h"
#include "FontFx.h"

#include <cstdlib>
#include <cstring>

namespace Jet {
namespace {

const UId fontFxGroup("E2BDE190-BDC1-45c8-A324-2D601002BD41");

// Keep the factory referenced through creation, initialization and release of its effect.
struct EffectFactory : PluginBase {
    explicit EffectFactory(const PString& name)
    {
        PluginType* type = nullptr;
        if (LookupPluginType(&type, fontFxGroup, name).code == 0)
            factory = static_cast<PluginFactoryBase<FontFx>*>(type);
    }
    ~EffectFactory()
    {
        if (factory) factory->ReleaseReference();
    }
    PluginFactoryBase<FontFx>* factory = nullptr;
};

// After ')', 0x10007862 skips spaces and consumes one separator before testing for another comma.
bool NextEffect(String& list, String& name, String& args)
{
    const int open = list.Find('(', 0);
    if (open == -1) {
        name = list;
        args = "";
        list = nullptr;
        return true;
    }
    name.Setn(list, open);
    list.Del(0, open + 1);
    const int close = list.Find(')', 0);
    if (close == -1) {
        name = nullptr;
        args = "";
        return false;
    }
    args.Setn(list, close);
    const char* text = list;
    unsigned next = close;
    do {
        while (text[++next] == ' ') {}
        if (!text[next]) break;
    } while (text[++next] == ',');
    list.Del(0, next);
    return true;
}

}  // namespace

FontBaseResource::FontBaseResource(const PString& name, const ResourceDatabase* owner) : Resource(name, owner) {}
FontBaseResource::FontBaseResource(const FontBaseResource& other) : Resource(other), onTheFly(other.onTheFly) {}
FontBaseResource::~FontBaseResource() = default;

FontBaseResource& FontBaseResource::operator=(const FontBaseResource& other)
{
    Resource::operator=(other);
    onTheFly = other.onTheFly;
    return *this;
}

void __cdecl FontBaseResource::SetOnTheFly(bool enabled) { onTheFly = enabled; }

FontResource::FontResource(const PString& name, const ResourceDatabase* owner)
    : FontBaseResource(name, owner), font(nullptr), points(0), color(0), fontFlags{}
{
    SetOnTheFly(false);
}

// TS12 copies the pointer, not the Font or its effects. Loaded resources must not be copied.
FontResource::FontResource(const FontResource& other) = default;
FontResource& FontResource::operator=(const FontResource& other) = default;

FontResource::~FontResource()
{
    delete font;
    font = nullptr;
}

Resource::Result __cdecl FontResource::Load(const char* name)
{
    if (onTheFly) return Create() ? 0 : 1;

    font = new Font;
    File::Path path(name);
    path.SetExt(nullptr);
    auto* effect = new FontFxBitmap;
    if (effect->Load(Owner()->GetFileName(PString(path)).Text())) {
        font->AddFx(effect);
        const bool ok = font->Init();
        effect->ReleaseReference();
        if (ok) return 0;
    }
    // Both built-in loaders in TS12 only drop the initial effect reference after Load succeeds.
    delete font;
    font = nullptr;
    return 1;
}

bool FontResource::Create()
{
    String list(GetName().Text()), name, args;
    font = new Font;
    const int extension = list.FindIgnoreCase(".font", 0);
    if (extension != -1) list.Left(extension);

    bool haveEffect = false;
    bool ok = true;
    for (;;) {
        if (!NextEffect(list, name, args)) {
            ok = !haveEffect;
            break;
        }
        if (!name.Length()) break;
        const EffectFactory lookup{PString(name)};
        if (!lookup.factory) continue;
        FontFx* effect = lookup.factory->CreateInstance();
        if (!effect) continue;
        haveEffect = true;
        ok = effect->Init(args);
        if (ok) font->AddFx(effect);
        effect->ReleaseReference();
        if (!ok) break;
    }

    // No effect plugin recognized the name: parse the original face,points,color,flags form.
    if (!haveEffect) {
        String spec(GetName().Text());
        String face(spec.Token(","));
        String size(spec.Token(","));
        String rgb(spec.Token(","));
        String style(spec.Token(","));
        if (face.Length() && size.Length() && rgb.Length() && style.Length()) {
            points = std::atoi(size);
            color = Console::StringToHex(rgb, rgb.Length());
            fontFlags = static_cast<Font::Flags>(std::atoi(style));
            auto* effect = new FontFxTT;
            if (effect->Load(face, static_cast<int>(points), color, fontFlags)) {
                font->AddFx(effect);
                effect->ReleaseReference();
            }
        }
    }
    if (ok && font->Init()) return true;
    delete font;
    font = nullptr;
    return false;
}

bool __cdecl FontResource::Unload()
{
    delete font;
    font = nullptr;
    points = 0;
    color = 0;
    return true;  // +0x6c retains the last style
}

unsigned int __cdecl FontResource::CalculateSize() const { return sizeof(FontResource); }
unsigned int __cdecl FontResource::CalculateDataSize() const { return font->GetMemorySize(); }
unsigned long __cdecl FontResource::GetPoints() const { return points; }
unsigned long __cdecl FontResource::GetColor() const { return color; }
Font::Flags __cdecl FontResource::GetFlags() const { return fontFlags; }
int __cdecl FontResource::GetH() const { return font->GetH(); }
int __cdecl FontResource::GetH(int textFlags, const char* text, int length, int width) const
{
    return font->GetH(textFlags, text, length, width);
}
int __cdecl FontResource::GetH(int textFlags, const char* text, int length, int* width) const
{
    return font->GetH(textFlags, text, length, width);
}
int __cdecl FontResource::GetW(unsigned int ch) const { return font->GetW(ch); }
int __cdecl FontResource::GetW(const char* text) const { return font->GetW(text); }
int __cdecl FontResource::GetW(const char* text, int length) const { return font->GetW(text, length); }
int __cdecl FontResource::GetW(const Rect& area, Just just, const char* text) const
{
    return font->GetW(area, just, text);
}
int __cdecl FontResource::GetW(const Rect& area, Just just, const char* text, int length) const
{
    return font->GetW(area, just, text, length);
}
void __cdecl FontResource::GetWH(int textFlags, const char* text, int length, int& w, int& h) const
{
    font->GetWH(textFlags, text, length, w, h);
}

void __cdecl FontResource::Print(Bitmap& dest, const Rect& area, const Rect& clip, const FontColors* colors,
                                 Just just, const char* text, int length) const
{
    font->Print(dest, area, clip, colors, just, text, length);
}
void __cdecl FontResource::Print(Bitmap& dest, const Rect& area, const Rect& clip, const FontColors* colors,
                                 Just just, const char* format, char* args) const
{
    font->Print(dest, area, clip, colors, just, format, args);
}
void __cdecl FontResource::Print(Bitmap& dest, const Rect& area, const Rect& clip, const FontColors* colors,
                                 Just just, unsigned int ch, int count) const
{
    font->Print(dest, area, clip, colors, just, ch, count);
}
void __cdecl FontResource::Print(Bitmap& dest, const Rect& area, const Rect& clip, const FontColors* colors,
                                 Just just, int textFlags, const char* text, int length) const
{
    font->Print(dest, area, clip, colors, just, textFlags, text, length);
}

FontInstance::FontInstance() = default;
FontInstance::FontInstance(const FontInstance& other) = default;
FontInstance::~FontInstance() = default;
FontInstance& FontInstance::operator=(const FontInstance& other) = default;

const FontBaseResource* FontInstance::LockFont() const
{
    return Lock().code == 0 ? static_cast<const FontBaseResource*>(resource) : nullptr;
}

const PString __cdecl FontInstance::GetName() const
{
    const auto* font = LockFont();
    if (!font) return PString();
    const PString name = font->GetName();
    Unlock();
    return name;
}

unsigned int __cdecl FontInstance::GetPoints() const
{
    const auto* font = LockFont();
    if (!font) return 0;
    const auto points = font->GetPoints();
    Unlock();
    return points;
}

PackedColor __cdecl FontInstance::GetColor() const
{
    PackedColor result{10};
    if (const auto* font = LockFont()) {
        result.argb = font->GetColor();
        Unlock();
    }
    if (!(result.argb & 0xff000000)) result.argb |= 0xff000000;
    return result;
}

Font::Flags __cdecl FontInstance::GetFlags() const
{
    const auto* font = LockFont();
    if (!font) return {};
    const auto result = font->GetFlags();
    Unlock();
    return result;
}

int __cdecl FontInstance::GetH() const
{
    const auto* font = LockFont();
    if (!font) return 10;
    const int h = font->GetH();
    Unlock();
    return h;
}

int __cdecl FontInstance::GetH(int textFlags, const char* text, int length, int width) const
{
    const auto* font = LockFont();
    if (!font) return 10;
    const int h = font->GetH(textFlags, text, length, width);
    Unlock();
    return h;
}

int __cdecl FontInstance::GetW(unsigned int ch) const
{
    const auto* font = LockFont();
    if (!font) return 2;
    const int w = font->GetW(ch);
    Unlock();
    return w;
}

int __cdecl FontInstance::GetW(const char* text) const
{
    const auto* font = LockFont();
    if (!font) return static_cast<int>(2 * std::strlen(text));
    const int w = font->GetW(text);
    Unlock();
    return w;
}

int __cdecl FontInstance::GetW(const char* text, int length) const
{
    const auto* font = LockFont();
    if (!font) return 2 * length;
    const int w = font->GetW(text, length);
    Unlock();
    return w;
}

int __cdecl FontInstance::GetW(const Rect& area, Just just, const char* text) const
{
    const auto* font = LockFont();
    if (!font) return static_cast<int>(2 * std::strlen(text));
    const int w = font->GetW(area, just, text);
    Unlock();
    return w;
}

int __cdecl FontInstance::GetW(const Rect& area, Just just, const char* text, int length) const
{
    const auto* font = LockFont();
    if (!font) return 2 * length;
    const int w = font->GetW(area, just, text, length);
    Unlock();
    return w;
}

void __cdecl FontInstance::GetWH(int textFlags, const char* text, int length, int& w, int& h) const
{
    if (const auto* font = LockFont()) {
        font->GetWH(textFlags, text, length, w, h);
        Unlock();
    } else {
        w = 2 * length;
        h = 10;
    }
}

void __cdecl FontInstance::Print(Bitmap& dest, const Rect& area, const Rect& clip, const FontColors* colors,
                                 Just just, const char* text) const
{
    Print(dest, area, clip, colors, just, text, static_cast<int>(std::strlen(text)));
}

void __cdecl FontInstance::Print(Bitmap& dest, const Rect& area, const Rect& clip, const FontColors* colors,
                                 Just just, const char* text, int length) const
{
    if (const auto* font = LockFont()) font->Print(dest, area, clip, colors, just, text, length);
    Unlock();
}

void __cdecl FontInstance::Print(Bitmap& dest, const Rect& area, const Rect& clip, const FontColors* colors,
                                 Just just, const char* format, char* args) const
{
    if (const auto* font = LockFont()) font->Print(dest, area, clip, colors, just, format, args);
    Unlock();
}

void __cdecl FontInstance::Print(Bitmap& dest, const Rect& area, const Rect& clip, const FontColors* colors,
                                 Just just, unsigned int ch, int count) const
{
    if (const auto* font = LockFont()) font->Print(dest, area, clip, colors, just, ch, count);
    Unlock();
}

void __cdecl FontInstance::Print(Bitmap& dest, const Rect& area, const Rect& clip, const FontColors* colors,
                                 Just just, int textFlags, const char* text) const
{
    if (!text) return;
    if (const auto* font = LockFont())
        font->Print(dest, area, clip, colors, just, textFlags, text, static_cast<int>(std::strlen(text)));
    Unlock();
}

}  // namespace Jet
