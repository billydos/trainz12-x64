#include "OSD.h"

#include <cstring>

namespace Jet {

OSDSystem::OSDSystem() = default;
OSDSystem::~OSDSystem() = default;

// The registry is non-owning. A new font hands its initial reference to the caller
// and unregisters itself on destruction. The render kernel is not part of the key.
template <class Key>
const OSDFont* OSDSystem::FindOrCreate(RenderKernel* kernel, const Key& key)
{
    for (auto i = fonts.First(); i != fonts.End(); ++i) {
        const OSDFont* font = *i;
        if (*font == key) {
            font->AddReference();
            return font;
        }
    }
    const OSDFont* font = new OSDFont(kernel, this, key);
    fonts.Add(font);
    return font;
}

const OSDFont* OSDSystem::GetFont(RenderKernel* kernel, const FontInstance& font)
{
    return font ? FindOrCreate(kernel, font) : nullptr;
}

const OSDFont* OSDSystem::GetFont(RenderKernel* kernel, const PString& name)
{
    return FindOrCreate(kernel, name);
}

void OSDSystem::ReleaseFont(const OSDFont* font)
{
    fonts.RemovePack(fonts.Find(font));
}

OSDSystem* OSD::osdSys = nullptr;

void OSD::AcquireSystem()
{
    if (osdSys) osdSys->AddReference();
    else osdSys = new OSDSystem;
}

OSD::OSD(const PString& name, int priority) : Overlay(name, priority, true) { AcquireSystem(); }
OSD::OSD(LayerGroup* group, const PString& name, int priority) : Overlay(group, name, priority, true)
{
    AcquireSystem();
}

// The exported copies (0x92f0 / 0x9340) copy the font pointer without touching either count.
OSD::OSD(const OSD&) = default;
OSD& OSD::operator=(const OSD&) = default;

OSD::~OSD()
{
    if (font) font->ReleaseReference();
    if (osdSys->ReleaseReference()) osdSys = nullptr;
}

void OSD::SetFont(const OSDFont* value)
{
    if (font) font->ReleaseReference();
    font = value;
}

void __cdecl OSD::Init(const FontInstance& instance) { SetFont(osdSys->GetFont(Kernel(), instance)); }
void __cdecl OSD::Init(const PString& name) { SetFont(osdSys->GetFont(Kernel(), name)); }
const OSDFont* OSD::GetFont() { return font; }
float __cdecl OSD::GetHeight() const { return font ? font->GetHeight() : 0.0f; }
float __cdecl OSD::GetWidth(const char* text) const
{
    return font ? font->GetWidth(text, static_cast<unsigned>(std::strlen(text))) : 0.0f;
}

void __cdecl OSD::SetPos(const Point& value) { pos = value; }
const Point& __cdecl OSD::GetPos() const { return pos; }
void __cdecl OSD::SetColor(const Color& value) { color = value; }

// 0x9430 takes blue before green and leaves alpha unchanged.
void __cdecl OSD::SetColor(float red, float blue, float green)
{
    color.r = red;
    color.g = green;
    color.b = blue;
}

const Color& __cdecl OSD::GetColor() const { return color; }
void __cdecl OSD::SetOpacity(float value) { color.a = value; }
float __cdecl OSD::GetOpacity() const { return color.a; }

void __cdecl OSD::ResetFontColorList()
{
    if (font) font->ResetColorList();
}

Point __cdecl OSD::RenderString(const char* text, unsigned length, FontColors* tags)
{
    return RenderString(pos, text, length, tags);
}

Point __cdecl OSD::RenderString(const Point& start, const char* text, unsigned length, FontColors* tags)
{
    return RenderString(start, color, color, text, length, tags);
}

Point __cdecl OSD::RenderString(const Point& start, const Color& first, const Color& last,
                                const char* text, unsigned length, FontColors* tags)
{
    return font ? font->Render(start, text, length, first, last, tags) : start;
}

Vector2 __cdecl OSD::RenderString(const Vector2& start, const char* text, unsigned length, FontColors* tags)
{
    return font ? font->Render(start, text, length, color, color, tags) : start;
}

}  // namespace Jet
