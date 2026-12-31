#include "Paragraph.h"

#include "Desktop.h"
#include "Window.h"

#include <algorithm>
#include <cstring>

namespace Jet::UI {

Paragraph::TextItem::TextItem(const String& value, const IFont& font, TextItemFlags options, const IFont& highlight,
                              const PString& pointer, GControl* control, TextCallback action)
    : text(value), flags(options), normal(font), hover(highlight), current(font), cursor(pointer), target(control),
      callback(action)
{
}

Paragraph::Paragraph(Just just, int spacing, int border, ParagraphFlags options)
    : paragraphFlags(options), lineSpacing(spacing), borderSpacing(border), doubleBorder(2 * border), horizontal(just)
{
}

Paragraph::~Paragraph() { Clear(); }
Paragraph* Paragraph::IsParagraph() { return this; }
Paragraph::ParagraphFlags Paragraph::Flags() const { return static_cast<ParagraphFlags>(paragraphFlags); }
bool Paragraph::IsWordWrap() const { return (paragraphFlags & WordWrap) != 0; }
bool Paragraph::IsAutoSizeVert() const { return (paragraphFlags & AutoSizeVert) != 0; }
bool Paragraph::IsAutoSizeHoriz() const { return (paragraphFlags & AutoSizeHoriz) != 0; }

void Paragraph::SetWordWrap(bool value)
{
    if (value) paragraphFlags |= WordWrap;
    else paragraphFlags &= ~WordWrap;
}

void Paragraph::SetAutoSizeVert(bool value)
{
    if (value) paragraphFlags |= AutoSizeVert;
    else paragraphFlags &= ~AutoSizeVert;
}

void Paragraph::SetAutoSizeHoriz(bool value)
{
    if (value) paragraphFlags |= AutoSizeHoriz;
    else paragraphFlags &= ~AutoSizeHoriz;
}

bool Paragraph::IsLeftJust() const { return horizontal == JustLeft; }
bool Paragraph::IsRightJust() const { return horizontal == JustRight; }
bool Paragraph::IsHCenterJust() const { return horizontal == JustCenter; }
Just Paragraph::HorizJust() const { return horizontal; }
void Paragraph::SetHorizJust(Just just) { horizontal = just; }
int Paragraph::LineSpacing() const { return lineSpacing; }
void Paragraph::SetLineSpacing(int spacing) { lineSpacing = spacing; }
int Paragraph::BorderSpacing() const { return borderSpacing; }

void Paragraph::SetBorderSpacing(int spacing)
{
    borderSpacing = spacing;
    doubleBorder = 2 * spacing;
}

void Paragraph::SetConstraints(const Size& size) { constraints = size; }

bool __cdecl Paragraph::Init()
{
    Value::Init();
    flags |= MoveEvents | LeftClick;
    constraints = {w, h};
    return true;
}

void __cdecl Paragraph::SetNewDefaults()
{
    SetAutoSizeHoriz(true);
    SetAutoSizeVert(false);
    SetHorizJust(JustCenter);
    IFont normal(PString("Arial"), 12, 0xffffff, Font::Flags{});
    normal.Init(GetResourceDatabase());
    IFont highlight(PString("Arial Bold"), 12, 0xff0000, Font::Flags{});
    highlight.Init(GetResourceDatabase());
    AddText("This is a long line and should be word-wrapped. ");
    AddText("bigbot\n", normal, static_cast<TextItem::TextItemFlags>(TextItem::ChangeCursor | TextItem::ChangeFont |
                                                                TextItem::Clickable),
            highlight, PString("Hand.crs"), this, static_cast<TextCallback>(&Paragraph::TestCallback));
    AddText("dig dog\n");
    AddText("shlabbectomy");
    SetSize(Size{250, 100});
}

// The editor sample's callback is just a ret 4 in build 61388 (0xa840).
void Paragraph::TestCallback(const TextItem*) {}

void Paragraph::AddText(const String& text)
{
    AddText(text, IFont(PString("DefaultFont.tga.font")), TextItem::TextItemFlags{}, IFont(), PString(nullptr), nullptr,
            nullptr);
}

void Paragraph::AddText(const String& text, const IFont& font, TextItem::TextItemFlags options, const IFont& highlight,
                        const PString& cursor, GControl* target, TextCallback action)
{
    items.Add(new TextItem(text, font, options, highlight, cursor, target, action));
}

void Paragraph::AddText(TextItem* item)
{
    item->AddReference();
    items.Add(item);
}

void Paragraph::ScriptAddText(const PString& text)
{
    AddText(String(text));
    SetAutoSize();
    SetDirty();
}

void Paragraph::Clear()
{
    hits.RemoveAll();
    for (auto it = items.First(); it != items.End(); ++it) (*it)->ReleaseReference();
    items.RemoveAll();
}

void __cdecl Paragraph::SetAutoSize()
{
    if (!(paragraphFlags & (AutoSizeHoriz | AutoSizeVert | ShrinkHoriz))) return;
    if ((!IsAutoSizeHoriz() && !constraints.w) || (!IsAutoSizeVert() && !constraints.h)) return;

    Size size;
    int widest = 0;
    DetermineSize(size, widest, Flags());
    if (!IsAutoSizeHoriz()) {
        size.w = constraints.w;
        if (paragraphFlags & ShrinkHoriz) size.w = std::min(size.w, widest + doubleBorder);
    }
    if (!IsAutoSizeVert()) size.h = constraints.h;
    if (size.w != constraints.w || size.h != constraints.h) ResizeTo(size);
}

void Paragraph::DetermineSize(Size& size, int& widest, ParagraphFlags options)
{
    size = {};
    int height = 0, width = 0, top = 0;
    for (auto it = items.First(); it != items.End(); ++it)
        DetermineSize(size, height, widest, width, top, *it, options);

    // Only vertical autosizing commits the last, unterminated line to the measured size.
    if (options & AutoSizeVert) {
        size.h += height;
        size.w = std::max(size.w, width + borderSpacing);
    }
    widest = std::max(widest, width + borderSpacing);
    size.w += doubleBorder;
    size.h += doubleBorder;
}

void Paragraph::DetermineSize(Size& size, int& height, int& widest, int& width, int& top, const TextItem* item,
                              ParagraphFlags options)
{
    const char* text = item->text;
    int remaining = item->text.Length();
    for (;;) {
        height = std::max(height, item->current.GetH());
        const char* newline = std::strchr(text, '\n');
        const int length = newline ? static_cast<int>(newline - text) : remaining;
        if (length > 0) DetermineSize(size, height, widest, width, top, text, length, item, options);
        if (!newline) return;
        if (options & AutoSizeVert) {
            size.h += height + lineSpacing;
            top += height + lineSpacing;
            height = 0;
        }
        if (options & AutoSizeHoriz) size.w = std::max(size.w, width);
        widest = std::max(widest, width);
        width = 0;
        remaining -= length + 1;
        text = newline + 1;
    }
}

void Paragraph::DetermineSize(Size& size, int& height, int& widest, int& width, int& top, const char* text, int length,
                              const TextItem* item, ParagraphFlags options)
{
    const IFont& font = item->current;
    if (options & AutoSizeHoriz) {
        width += font.GetW(text, length);
        return;
    }
    for (;;) {
        const int count = font.GetLine(text, length, constraints.w - width);
        width += font.GetW(text, count);
        if (!count || count >= length || (!(options & AutoSizeVert) && top >= constraints.h) || !(options & WordWrap))
            return;
        text += count;
        length -= count;
        size.w = std::max(size.w, width);
        widest = std::max(widest, width);
        size.h += height + lineSpacing;
        top += height + lineSpacing;
        width = 0;
        height = font.GetH();
    }
}

int Paragraph::GetNewXPos(const char* text, int length, Iterator it, int left, int width, int& height)
{
    const char* newline = std::strchr(text, '\n');
    if (newline) length = static_cast<int>(newline - text);
    const IFont& first = (*it)->current;
    int used = first.GetW(text, first.GetLine(text, length, width));
    height = first.GetH();
    while (!newline && used < width && ++it != items.End()) {
        const TextItem& item = **it;
        text = item.text;
        newline = std::strchr(text, '\n');
        length = newline ? static_cast<int>(newline - text) : static_cast<int>(item.text.Length());
        // 0x38ab0 still locks the font for each glyph but discards the fit count and measures the entire run.
        item.current.GetLine(text, length, width - used);
        used += item.current.GetW(text, length);
        height = std::max(height, item.current.GetH());
    }
    if (IsLeftJust() || used >= width) return left;
    if (IsHCenterJust()) return left + width / 2 - used / 2;
    return left + width - used;
}

void __cdecl Paragraph::PaintThis(Bitmap& bitmap, const Rect& area, const Rect& clip)
{
    hits.RemoveAll();
    auto it = items.First();
    if (it == items.End()) return;
    const int left = area.x + borderSpacing, width = area.w - doubleBorder;
    const int bottom = area.y + area.h - borderSpacing;
    int height = 0;
    int penX = GetNewXPos((*it)->text, (*it)->text.Length(), it, left, width, height);
    int penY = area.y + borderSpacing;
    for (; it != items.End() && penY + height <= bottom; ++it)
        PaintText(bitmap, clip, left, height, penX, penY, width, bottom, it);
}

void Paragraph::PaintText(Bitmap& bitmap, const Rect& clip, int left, int& height, int& penX, int& penY, int width,
                          int bottom, Iterator it)
{
    const char* text = (*it)->text;
    int remaining = (*it)->text.Length();
    for (;;) {
        const char* newline = std::strchr(text, '\n');
        const int length = newline ? static_cast<int>(newline - text) : remaining;
        if (length > 0) PaintText(bitmap, clip, left, height, penX, penY, width, bottom, text, length, it);
        if (!newline) return;
        penY += height + lineSpacing;
        if (penY + height > bottom) return;
        text = newline + 1;
        remaining -= length + 1;
        penX = GetNewXPos(text, remaining, it, left, width, height);
    }
}

void Paragraph::PaintText(Bitmap& bitmap, const Rect& clip, int left, int& height, int& penX, int& penY, int width,
                          int bottom, const char* text, int length, Iterator it)
{
    TextItem* item = *it;
    for (;;) {
        const int count = item->current.GetLine(text, length, left + width - penX);
        const int advance = item->current.GetW(text, count);
        if (count > 0) {
            const Rect area{penX, penY, advance, height};
            if (item->flags & (TextItem::ChangeFont | TextItem::Clickable)) hits.Add({area, item, text, count});
            item->current.Print(bitmap, area, clip, static_cast<Just>(JustLeft | JustBottom), text, count);
        }
        if (count < length) {
            penY += height + lineSpacing;
            if (penY + height <= bottom) {
                if (!IsWordWrap()) return;
                text += count;
                length -= count;
                penX = GetNewXPos(text, length, it, left, width, height);
                continue;
            }
        }
        penX += advance;
        return;
    }
}

const Window* Paragraph::WindowPosition(Point& pos) const
{
    for (Region* parent = Parent(); parent; parent = parent->Parent()) {
        if (auto* window = dynamic_cast<Window*>(parent)) {
            pos.x -= window->x;
            pos.y -= window->y;
            return window;
        }
    }
    return nullptr;
}

int Paragraph::FindHit(Point pos) const
{
    int index = 0;
    for (auto it = hits.First(); it != hits.End(); ++it, ++index) {
        const Rect& r = (*it).area;
        if (pos.x >= r.x && pos.x <= r.x + r.w - 1 && pos.y >= r.y && pos.y <= r.y + r.h - 1) return index;
    }
    return -1;
}

bool __cdecl Paragraph::LDown(Region**, const Point& point)
{
    Point pos = point;
    WindowPosition(pos);
    const int index = FindHit(pos);
    if (index != -1) {
        TextItem* item = hits[index].item;
        if (item->flags & TextItem::Clickable) (item->target->*item->callback)(item);
    }
    return true;
}

void Paragraph::RestoreFont()
{
    TextItem* item = hits[hovered].item;
    item->current = item->normal;
    SetDirty();
}

bool __cdecl Paragraph::Move(Region**, const Point& point)
{
    Point pos = point;
    WindowPosition(pos);
    const int index = FindHit(pos);
    if (index != -1 && index == hovered) return true;
    if (hovered != -1 && (index != -1 || (hits[hovered].item->flags & TextItem::ChangeFont))) RestoreFont();
    TextItem* item = index != -1 ? hits[index].item : nullptr;
    if (item && (item->flags & TextItem::ChangeFont)) {
        item->current = item->hover;
        SetDirty();
    }
    if (item && (item->flags & TextItem::ChangeCursor)) {
        if (!cursorPushed) {
            GetDesktop()->PushCursor();
            cursorPushed = true;
        }
        CursorStack::Value cursor;
        cursor.Adopt(static_cast<const CursorResource*>(GetResourceDatabase()->Get(PString(item->cursor), 0)));
        GetDesktop()->SetCursorResource(cursor);
    } else if (cursorPushed) {
        cursorPushed = false;
        GetDesktop()->PopCursor();
    }
    hovered = index;
    return true;
}

bool __cdecl Paragraph::GotFocus(Region**)
{
    SetFocus(true);
    cursorPushed = false;
    hovered = -1;
    return true;
}

bool __cdecl Paragraph::LostFocus(Region**)
{
    SetFocus(false);
    if (cursorPushed) {
        GetDesktop()->PopCursor();
        cursorPushed = false;
    }
    if (hovered != -1) {
        if (hits[hovered].item->flags & TextItem::ChangeFont) RestoreFont();
        hovered = -1;
    }
    return true;
}

void __cdecl Paragraph::Dump(Console& console) const
{
    Region::Dump(console);
    const Point pos = GetDesktop()->GetMouse().pos;
    Point local = pos;
    const Window* window = WindowPosition(local);
    console.Printf("Relative Mouse (to wnd)\t: (%d,%d)\n", local.x, local.y);
    console.Printf("Relative Mouse (to para)\t: (%d,%d)\n", pos.x - x, pos.y - y);
    if (window) console.Printf("Main Window\t: (%d,%d,%d,%d)\n", window->x, window->y, window->w, window->h);
    auto dumpHit = [&](Point point, const char* format, const char* missing) {
        const int index = FindHit(point);
        if (index == -1) {
            console.Printf(missing);
            return;
        }
        const Hit& hit = hits[index];
        const Rect& r = hit.area;
        console.Printf(format, r.x, r.y, r.w, r.h, static_cast<const char*>(hit.item->text));
    };
    dumpHit(pos, "Global Pos Text item\t: (%d,%d,%d,%d), %s\n", "No global pos text item found!\n");
    dumpHit(local, "Wnd Relative Text item\t: (%d,%d,%d,%d), %s\n", "No wnd relative text item found!\n");
}

}  // namespace Jet::UI
