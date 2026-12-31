#include "OSDLines.h"

#include <cstdarg>

namespace Jet {

OSDConsole::OSDConsole(const PString& name, int priority) : OSD(name, priority) {}
OSDConsole::OSDConsole(LayerGroup* group, const PString& name, int priority) : OSD(group, name, priority) {}
OSDConsole::OSDConsole(const OSDConsole&) = default;
OSDConsole::~OSDConsole() = default;
OSDConsole& OSDConsole::operator=(const OSDConsole&) = default;

void __cdecl OSDConsole::Init(const Size& size) { Console::Init(size); }
void __cdecl OSDConsole::Init(const FontInstance& instance) { OSD::Init(instance); }
void __cdecl OSDConsole::Init(const PString& name) { OSD::Init(name); }
void __cdecl OSDConsole::SetBackgroundColor(const Color& value) { background = value; }
void __cdecl OSDConsole::SetBackgroundOpacity(float opacity) { background.a = opacity; }

void __cdecl OSDConsole::SetBackgroundColor(float red, float blue, float green)
{
    background.r = red;
    background.g = green;
    background.b = blue;
}

void __cdecl OSDConsole::Render()
{
    const int step = static_cast<int>(GetHeight());
    if (step <= 0) return;

    Point start = pos;
    int row = top;
    ResetFontColorList();
    // Console's span ring is the KernelStandard representation of the font color array.
    static_assert(sizeof(Chunk) == sizeof(FontColors::Chunk) && sizeof(Span) == sizeof(FontColor));
    auto* tags = reinterpret_cast<FontColors*>(&spans);
    for (int i = 0; i < height; ++i, ++row) {
        if (row >= height) row = 0;
        const char* line = reinterpret_cast<const char*>(buffer + row * width);
        const Point end = RenderString(start, line, width, tags);
        start = {pos.x, end.y + step};
    }
}

OSDLine::OSDLine(const PString& name, int priority) : OSD(name, priority) {}
OSDLine::OSDLine(LayerGroup* group, const PString& name, int priority) : OSD(group, name, priority) {}
OSDLine::OSDLine(const OSDLine&) = default;
OSDLine::~OSDLine() = default;
OSDLine& OSDLine::operator=(const OSDLine&) = default;

void __cdecl OSDLine::Print(const char* format, ...)
{
    va_list args;
    va_start(args, format);
    text.Set(format, args);
    va_end(args);
}

void __cdecl OSDLine::Render()
{
    FontColors tags;
    const char* bytes = text;
    unsigned length = text.Length();
    for (unsigned i = 0; i < length;) {
        if (bytes[i++] != '<') continue;
        const unsigned start = i - 1;
        unsigned end = i;
        String tag;
        while (end < length && bytes[end] != '>') {
            const char ch[] = {bytes[end++], '\0'};
            tag += ch;
        }
        // Failed matches resume just after '<', so nested tags can still match.
        FontColor entry{false, start, 0};
        if (!ParseColor(tag, entry)) continue;
        const unsigned rgb = entry.color;
        entry.color = (rgb & 0xff00ff00u) | ((rgb >> 16) & 0xff) | ((rgb & 0xff) << 16);
        tags.Add(entry);
        text.Del(start, end - start + 1);
        bytes = text;
        length = text.Length();
        i = start;
    }
    ResetFontColorList();
    RenderString(text, 0x7fffffff, &tags);
}

} // namespace Jet
