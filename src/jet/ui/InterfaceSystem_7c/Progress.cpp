#include "Progress.h"
#include "Desktop.h"

namespace Jet::UI {
namespace {

const PString kBarBorder("BarBorder"), kDisplayed("Displayed"), kIncrement("Increment");
const PString kTotal("Total"), kCurrent("Current"), kMode("Mode"), kReadOnly("ReadOnly"), kOnUpdate("OnUpdate");

int ClampValue(int value, int total)
{
    if (value < 0) value = 0;
    return value < total ? value : total - 1;
}

}  // namespace

Progress::Progress()
    : orientation(LeftToRight), displayedItems(2), totalItems(10), currentItem(0), increment(1), readOnly(true)
{
    flags |= Sticky;
}

Progress::~Progress() = default;

// Both exports are a single RET in build 61388 (RVA 0x8c00).
void __cdecl Progress::SetProgressBitmap(const Image&) {}
void __cdecl Progress::Recalc() {}

void __cdecl Progress::SetOrientation(Mode mode) { orientation = mode; }
Progress::Mode __cdecl Progress::GetOrientation() { return orientation; }
bool __cdecl Progress::IsReadOnly() const { return readOnly; }
void __cdecl Progress::SetReadOnly(bool value) { readOnly = value; }
const Rect __cdecl Progress::GetRect() { return *this; }
int __cdecl Progress::GetTotalItems() const { return totalItems; }
int __cdecl Progress::GetDisplayedItems() { return displayedItems; }
int __cdecl Progress::GetCurrentItem() const { return currentItem; }
int __cdecl Progress::GetValueInt() const { return displayedItems; }

const PString __cdecl Progress::GetValueString() const
{
    PString result;
    result.Setf("%d", displayedItems);
    return result;
}

void __cdecl Progress::SetValueInt(int value)
{
    displayedItems = ClampValue(value, totalItems);
    SetDirty();
}

void __cdecl Progress::SetTotalItems(int count)
{
    totalItems = count < 1 ? 1 : count;
    SetDirty();
    Recalc();
}

void __cdecl Progress::SetDisplayedItems(int count)
{
    displayedItems = count > totalItems ? totalItems : count;
    SetDirty();
    Recalc();
}

void __cdecl Progress::SetCurrentItem(int item)
{
    currentItem = item;
    SetDirty();
}

void __cdecl Progress::SetInc(unsigned long step)
{
    increment = static_cast<int>(step);
    SetDirty();
}

void __cdecl Progress::DoInc() { Inc(); }
void __cdecl Progress::DoDec() { Dec(); }

void __cdecl Progress::Inc()
{
    const int old = displayedItems;
    displayedItems += increment;
    if (displayedItems > totalItems) displayedItems = totalItems;
    if (displayedItems != old) onChange();
    SetDirty();
}

void __cdecl Progress::Dec()
{
    const int old = displayedItems;
    displayedItems -= increment;
    if (displayedItems < 0) displayedItems = 0;
    if (displayedItems != old) onChange();
    SetDirty();
}

void __cdecl Progress::IncPage()
{
    currentItem += displayedItems;
    if (currentItem > totalItems - displayedItems) currentItem = totalItems - displayedItems;
    onChange(PString("int"), &currentItem);
    SetDirty();
}

void __cdecl Progress::DecPage()
{
    currentItem -= displayedItems;
    if (currentItem < 0) currentItem = 0;
    onChange(PString("int"), &currentItem);
    SetDirty();
}

void __cdecl Progress::SetCallback(const PString& name, const CallBack& callback)
{
    if (name == kOnUpdate) onChange = callback;
    else Region::SetCallback(name, callback);
}

CallBack __cdecl Progress::GetCallback(const PString& name)
{
    if (!name.Compare("DoInc")) return CallBack(this, &Progress::DoInc);
    if (!name.Compare("DoDec")) return CallBack(this, &Progress::DoDec);
    return Region::GetCallback(name);
}

bool __cdecl Progress::LDown(Region** path, const Point& point)
{
    if (*path) return (*path)->LDown(path - 1, point);
    if (!readOnly) {
        if (!(flags & DeltaEvents)) {
            dragStart = displayedItems;
            flags |= DeltaEvents;
        }
        SetDirty();
    }
    return true;
}

bool __cdecl Progress::LUp(Region** path, const Point& point, bool click)
{
    if (*path) return (*path)->LUp(path - 1, point, click);
    flags &= ~DeltaEvents;
    return true;
}

bool __cdecl Progress::Delta(Region** path, const Point& delta)
{
    if (*path) return (*path)->Delta(path - 1, delta);
    const bool vertical = orientation == TopToBottom || orientation == BottomToTop;
    const int offset = vertical ? delta.y * totalItems / h : delta.x * totalItems / w;
    const bool forward = orientation == LeftToRight || orientation == TopToBottom;
    const int next = ClampValue(forward ? dragStart + offset : dragStart - offset, totalItems);
    if (next != displayedItems) {
        displayedItems = next;
        onChange();
        SetDirty();
    }
    return false;
}

void __cdecl Progress::ClampResize(Rect& rect, Rect::Handle handle)
{
    Region::ClampResize(rect, handle);
    if (rect.w < 4) rect.w = 4;
    if (rect.h < 4) rect.h = 4;
}

void __cdecl Progress::SetDefaults()
{
    Base::SetDefaults();
    SetSize(Size{100, 16});
    InitControlGraphics();
    orientation = LeftToRight;
}

void __cdecl Progress::SetNewDefaults() { SetDefaultGraphics(PString("Progress")); }
void __cdecl Progress::SetDefaultGraphics(const PString& name) { Region::SetDefaultGraphics(name); }
void __cdecl Progress::InitControlGraphics() { bar.Init(GetResourceDatabase()); }

void __cdecl Progress::InitGraphics()
{
    InitControlGraphics();
    Base::InitGraphics();
}

void __cdecl Progress::InitMissingGraphics()
{
    Base::InitMissingGraphics();
    const PString graphics = GetDefaultGraphics();
    if (!bar && graphics.Text()) bar.InitDefault(GetDesktop()->database, WithSuffix(graphics, ",bar.bmborder"));
}

void __cdecl Progress::SetBorder(const PString& name)
{
    Base::SetBorder(name);
    bar.Init(GetResourceDatabase(), WithSuffix(name, ",bar.bmborder"));
}

void __cdecl Progress::SetBorder(int index, const PString& name)
{
    if (index != 3) {
        Base::SetBorder(index, name);
        return;
    }
    bar.Init(GetResourceDatabase(), WithSuffix(name, ".bmborder"));
    SetDirty();
}

void __cdecl Progress::DrawBarAt(Bitmap& bitmap, const Rect& area, const Rect& clip)
{
    bar.Render(bitmap, area, clip);
}

void __cdecl Progress::PaintThis(Bitmap& bitmap, const Rect& area, const Rect& clip)
{
    if (w <= 0 || h <= 0) return;
    Rect fill = area;
    // Retail uses an inclusive scale only for the forward horizontal bar.
    switch (orientation) {
    case LeftToRight: {
        const int start = area.w * currentItem / (totalItems - 1);
        fill.x += start;
        fill.w = area.w * (currentItem + displayedItems) / (totalItems - 1) - start;
        break;
    }
    case RightToLeft:
        fill.w = area.w * (currentItem + displayedItems + 1) / totalItems - area.w * (currentItem + 1) / totalItems;
        fill.x += area.w - fill.w;
        break;
    case TopToBottom:
    case BottomToTop: {
        const int start = area.h * currentItem / totalItems;
        fill.h = area.h * (currentItem + displayedItems) / totalItems - start;
        fill.y += orientation == TopToBottom ? start : area.h - fill.h;
        break;
    }
    default:
        fill = {};
    }
    DrawBarAt(bitmap, fill, clip);
}

bool __cdecl Progress::GetProperties(ConfigData& data, bool compact) const
{
    const PString& borderName = bar;
    if (!compact || borderName.Text()) data(kBarBorder) << borderName;
    data(kDisplayed) << displayedItems;
    data(kIncrement) << increment;
    data(kTotal) << totalItems;
    data(kCurrent) << currentItem;
    data(kMode) << static_cast<int>(orientation);
    data(kReadOnly) << IsReadOnly();
    return Base::GetProperties(data, compact);
}

bool __cdecl Progress::SetProperties(const ConfigData& data, DLTree<Region>* tree)
{
    int mode = orientation;
    const ConfigData& border = data(kBarBorder);
    if (&border != &ConfigData::unknownItem) border >> static_cast<PString&>(bar);
    data(kDisplayed) >> displayedItems;
    data(kIncrement) >> increment;
    data(kTotal) >> totalItems;
    data(kCurrent) >> currentItem;
    data(kMode) >> mode;
    bool locked = readOnly;
    data(kReadOnly) >> locked;
    readOnly = locked;
    if (static_cast<unsigned>(mode) <= 4) orientation = static_cast<Mode>(mode);
    return Base::SetProperties(data, tree);
}

}  // namespace Jet::UI
