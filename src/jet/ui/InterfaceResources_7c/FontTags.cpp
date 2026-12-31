#include "Font.h"

namespace Jet {

FontInformation::FontInformation() = default;
FontInformation::~FontInformation() = default;

FontInformation::FontInformation(const FontInformation& other)
{
    colors.AppendChunks(other.colors);
}

FontInformation& FontInformation::operator=(const FontInformation& other)
{
    // The original clears even on self-assignment.
    colors.RemoveAll();
    colors.AppendChunks(other.colors);
    return *this;
}

const FontColors* __cdecl FontInformation::GetColorList() const
{
    return &colors;
}

void __cdecl FontInformation::ExtractTags(String& text)
{
    colors.RemoveAll();
    const char* bytes = text;
    unsigned length = text.Length();
    for (unsigned i = 0; i < length;) {
        if (bytes[i++] != '<') continue;
        const unsigned start = i - 1;
        String tag;
        while (i < length && bytes[i] != '>') {
            const char ch[] = {bytes[i++], '\0'};
            tag += ch;
        }
        ++i; // An unterminated tag is still parsed; Del truncates at the end.
        FontColor entry{false, start, 0};
        if (!ParseColor(tag, entry)) continue;
        colors.Add(entry);
        text.Del(start, i - start);
        bytes = text;
        length = text.Length();
        i = start;
    }
}

} // namespace Jet
