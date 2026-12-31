#include "EditBox.h"

#include "Cursor.h"
#include "Desktop.h"
#include "Dialog.h"
#include "Group.h"

#include <cstdlib>

namespace Jet::UI {

Cursor* EditBox::cursor = nullptr;

EditBox::EditBox()
    : currentIcon(&normalIcon), displayText(&text), maxLength(1000), cursorIndex(0), cursorPosition(0), scroll(0),
      editFlags(0)
{
    flags |= TabStop;
    SetKeyLookupTable(PString(nullptr));
}

EditBox::~EditBox()
{
    if (IsEdit()) CloseEditCursor();
}

void __cdecl EditBox::SetEdit(bool value) { editFlags = (editFlags & ~2u) | (value << 1); }
void __cdecl EditBox::SetAutoExpand(bool value) { editFlags = (editFlags & ~1u) | static_cast<unsigned>(value); }
void __cdecl EditBox::SetReadOnly(bool value) { editFlags = (editFlags & ~32u) | (value << 5); }
void __cdecl EditBox::SetWordDivision(bool value) { editFlags = (editFlags & ~256u) | (value << 8); }
void __cdecl EditBox::SetUsingStringTable(bool value) { editFlags = (editFlags & ~512u) | (value << 9); }
void EditBox::SetMaxLength(int length) { maxLength = length; }
void __cdecl EditBox::SetKeyLookupTable(const PString& keys) { keyLookup = keys; }

void __cdecl EditBox::SetMultiline(bool value)
{
    editFlags = (editFlags & ~64u) | (value << 6);
    if (!value) editFlags &= ~128u;
}

void __cdecl EditBox::SetWordWrap(bool value)
{
    editFlags = (editFlags & ~128u) | (value << 7);
    if (value) editFlags |= 64;
}

bool __cdecl EditBox::IsEdit() const { return (editFlags & 2) != 0; }
bool __cdecl EditBox::IsAutoExpand() const { return (editFlags & 1) != 0; }
bool __cdecl EditBox::IsCursorVisible() const { return (editFlags & 4) != 0; }
bool __cdecl EditBox::IsReadOnly() const { return (editFlags & 32) != 0; }
bool __cdecl EditBox::IsMultiline() const { return (editFlags & 64) != 0; }
bool __cdecl EditBox::IsWordWrap() const { return (editFlags & 128) != 0; }
bool __cdecl EditBox::IsWordDivision() const { return (editFlags & 256) != 0; }
bool __cdecl EditBox::IsUsingStringTable() const { return (editFlags & 512) != 0; }

void __cdecl EditBox::SetCallback(const PString& event, const CallBack& callback)
{
    if (event == PString("OnUpdate")) onUpdate = callback;
    else if (event == PString("OnAutoExpand")) onAutoExpand = callback;
    else if (event == PString("OnEscape")) onEscape = callback;
    else if (event == PString("OnKeyPress")) onKeyPress = callback;
    else if (event == PString("OnGotKeyFocus")) onGotKeyFocus = callback;
    else if (event == PString("OnLostKeyFocus")) onLostKeyFocus = callback;
    else if (event == PString("OnDown")) onDown = callback;
    else Region::SetCallback(event, callback);
}

bool __cdecl EditBox::Init()
{
    const bool result = Value::Init();
    UpdateState();
    return result;
}

void __cdecl EditBox::SetDefaults()
{
    InitBorders();
    InitControlGraphics();
}

void __cdecl DragnDrop::SetDefaults()
{
    EditBox::SetDefaults();
    SetValueString(PString("Static"));
}

void __cdecl EditBox::SetNewDefaults()
{
    SetValueString(PString("Edit"));
    SetDefaultGraphics(PString("EditBox"));
}

void __cdecl EditBox::SetDefaultGraphics(const PString& value) { Region::SetDefaultGraphics(value); }

void __cdecl EditBox::Reset()
{
    normalIcon.Reset();
    focusIcon.Reset();
    disabledIcon.Reset();
}

void __cdecl EditBox::InitControlGraphics()
{
    const ResourceDatabase* db = GetResourceDatabase();
    normalIcon.Init(db);
    focusIcon.Init(db);
    disabledIcon.Init(db);
}

void __cdecl EditBox::InitGraphics()
{
    InitControlGraphics();
    Base::InitGraphics();
}

void __cdecl EditBox::InitMissingGraphics()
{
    Base::InitMissingGraphics();
    const PString graphics = GetDefaultGraphics();
    if (graphics.Text()) {
        if (!normalIcon) normalIcon.InitDefault(GetDesktop()->database, WithSuffix(graphics, ".icon"));
        if (!focusIcon) focusIcon.InitDefault(GetDesktop()->database, WithSuffix(graphics, ",focus.icon"));
        if (!disabledIcon) disabledIcon.InitDefault(GetDesktop()->database, WithSuffix(graphics, ",disable.icon"));
    }
    if (!focusIcon) focusIcon.InitDefault(normalIcon);
    if (!disabledIcon) disabledIcon.InitDefault(normalIcon);
}

bool __cdecl EditBox::SetIcon(const PString& prefix)
{
    const ResourceDatabase* db = GetResourceDatabase();
    normalIcon.Init(db, WithSuffix(prefix, ".icon"));
    focusIcon.Init(db, WithSuffix(prefix, ",focus.icon"), false);
    disabledIcon.Init(db, WithSuffix(prefix, ",disable.icon"), false);
    if (!focusIcon) focusIcon.InitDefault(normalIcon);
    return normalIcon;
}

bool __cdecl EditBox::SetIcon(ResourceDatabase& db, const PString& prefix)
{
    const PString icon = WithSuffix(prefix, ".icon");
    normalIcon.Init(&db, icon);
    focusIcon.Init(&db, icon, false);
    disabledIcon.Init(&db, icon, false);
    return normalIcon;
}

bool __cdecl EditBox::SetIcon(int state, const PString& prefix)
{
    const ResourceDatabase* db = GetResourceDatabase();
    if (state < 0 || state > 2) return false;
    Icon& icon = state == 0 ? normalIcon : state == 1 ? focusIcon : disabledIcon;
    if (state == 0) icon.Init(db, WithSuffix(prefix, ".icon"));
    else {
        icon.Init(db, WithSuffix(prefix, ".icon"), false);
        if (!icon) icon.InitDefault(normalIcon);
    }
    SetDirty();
    return icon;
}

const Icon& __cdecl EditBox::GetNormalIcon() const { return normalIcon; }
const Icon& __cdecl EditBox::GetFocusIcon() const { return focusIcon; }
const Icon& __cdecl EditBox::GetDisabledIcon() const { return disabledIcon; }

const Icon* __cdecl EditBox::GetCurrentIconState() const
{
    if (IsDisabled()) return &disabledIcon;
    return IsFocus() ? &focusIcon : &normalIcon;
}

void __cdecl EditBox::UpdateState()
{
    const Icon* previous = currentIcon;
    currentIcon = GetCurrentIconState();
    if (currentIcon != previous && *currentIcon != *previous) SetDirty();
    UpdateBorderState();
}

void __cdecl EditBox::SetDisabled(bool value)
{
    Region::SetDisabled(value);
    UpdateState();
    SetDirty();
}

bool __cdecl EditBox::GotFocus(Region** path)
{
    SetFocus(true);
    if (auto* group = dynamic_cast<Group*>(Parent())) group->FocusObject(this);
    Base::GotFocus(path);
    UpdateState();
    return true;
}

bool __cdecl EditBox::LostFocus(Region** path)
{
    SetFocus(false);
    Base::LostFocus(path);
    UpdateState();
    return true;
}

void __cdecl EditBox::ClampResize(Rect& rect, Rect::Handle handle)
{
    Region::ClampResize(rect, handle);
    if (rect.w < 8) rect.w = 8;
    if (rect.h < 4) rect.h = 4;
}

Size __cdecl EditBox::GetAutoSize() const
{
    const Size normal = normalIcon.GetAutoSize(GetDisplayValue().Text(), IsMultiline());
    const Size focus = focusIcon.GetAutoSize(GetDisplayValue().Text(), IsMultiline());
    return {normal.w > focus.w ? normal.w : focus.w, normal.h > focus.h ? normal.h : focus.h};
}

void __cdecl EditBox::SetAutoSize() { SetSize(GetAutoSize()); }

void __cdecl EditBox::UpdateAutoExpand()
{
    if (!IsAutoExpand() || IsWordWrap()) return;
    Size size = GetAutoSize();
    if (size.w < w) size.w = w;
    if (size.h < h) size.h = h;
    ResizeTo(size);
    if (IsHilited()) {
        if (State* state = GetDesktop()->GetState()) state->OnAutoResize(this);
    }
}

const PString& __cdecl EditBox::GetText() const { return text; }
void __cdecl EditBox::SetDisplayText(const PString* value) { displayText = value; }

void __cdecl EditBox::SetText(const PString& value)
{
    String clean(value);
    fontInfo.ExtractTags(clean);
    text = PString(static_cast<const char*>(clean));
}

PString __cdecl EditBox::GetDisplayValue() const
{
    const PString& value = IsEdit() ? text : *displayText;
    if (IsUsingStringTable() && !IsEdit()) {
        if (Dialog* dialog = GetDialog()) {
            if (const char* translated = dialog->GetString(value)) return PString(translated);
        }
    }
    return value;
}

int __cdecl EditBox::GetValueInt() const { return std::atoi(text.Text()); }
float __cdecl EditBox::GetValueFloat() const { return static_cast<float>(std::atof(text.Text())); }
bool __cdecl EditBox::GetValueBool() const { return GetValueString() == PString("True"); }

const PString __cdecl EditBox::GetValueString() const
{
    return IsConfigReference() ? Value::GetValueString() : text;
}

void __cdecl EditBox::InitReference()
{
    if (IsReference()) text = GetValueString();
}

void EditBox::NewStringValue()
{
    if (!IsEdit()) return;
    if (static_cast<unsigned>(cursorIndex) > text.Length()) CursorEnd();
    UpdateAutoExpand();
}

void __cdecl EditBox::SetCurrentValue(const PString& value)
{
    SetText(value);
    NewStringValue();
    SetDirty();
}

void __cdecl EditBox::SetValueString(const PString& value)
{
    if (IsConfigReference()) *reference << value;
    SetCurrentValue(value);
}

void __cdecl EditBox::SetValueInt(int value)
{
    text.Setf("%d", value);
    NewStringValue();
    SetDirty();
}

void __cdecl EditBox::SetValueFloat(float value)
{
    text.Setf("%0.2f", value);
    NewStringValue();
    SetDirty();
}

bool __cdecl EditBox::GetProperties(ConfigData& data, bool compact) const
{
    if (!compact || text.Text()) data(PString("Text")) << text;
    data(PString("ReadOnly")) << IsReadOnly();
    data(PString("MaxLength")) << static_cast<unsigned>(maxLength);
    data(PString("UseStringTable")) << IsUsingStringTable();
    const auto writeIcon = [&](const char* key, const PString& icon) {
        if (!compact || icon.Text()) data(PString(key)) << icon;
    };
    writeIcon("Normal", normalIcon);
    writeIcon("Focus", focusIcon);
    writeIcon("Disabled", disabledIcon);
    return Base::GetProperties(data, compact);
}

bool __cdecl EditBox::SetProperties(const ConfigData& data, DLTree<Region>* tree)
{
    data(PString("Text")) >> text;
    SetText(text);
    bool readOnly = IsReadOnly();
    data(PString("ReadOnly")) >> readOnly;
    SetReadOnly(readOnly);
    unsigned length = maxLength;
    data(PString("MaxLength")) >> length;
    maxLength = static_cast<int>(length);
    if (const auto& icon = data(PString("Normal"))) icon >> static_cast<PString&>(normalIcon);
    if (const auto& icon = data(PString("Focus"))) icon >> static_cast<PString&>(focusIcon);
    if (const auto& icon = data(PString("Disabled"))) icon >> static_cast<PString&>(disabledIcon);
    bool useTable = IsUsingStringTable();
    data(PString("UseStringTable")) >> useTable;
    SetUsingStringTable(useTable);
    if (!Base::SetProperties(data, tree)) return false;
    NewStringValue();
    return true;
}

void __cdecl EditBox::RefreshConfig()
{
    Region::RefreshConfig();
    Newsize();
}

void __cdecl EditBox::Dump(Console& console) const
{
    Region::Dump(console);
    console.Printf(" - Index: %d Offset: %d\n", cursorIndex, cursorPosition);
}

bool __cdecl EditBox::GotKeyFocus()
{
    onGotKeyFocus();
    Desktop* ui = GetDesktop();
    State* state = ui->GetState();
    if (state && state->GetName() == PString("Normal") && IsReadOnly()) {
        ui->SetKeyFocus(nullptr);
        return false;
    }
    if (IsEdit()) return true;
    if (!IsReference()) savedText = text;
    SetEdit(true);
    ui->timer.Add(this, 700, Time::Ms() + 700);
    cursor = new Cursor;
    if (Dialog* dialog = GetDialog()) {
        File::Path path(dialog->resource.GetName().Text());
        path.DelName(false);
        path.AddPath("Edit.cursor");
        cursor->Init(GetResourceDatabase(), PString(static_cast<const char*>(path)), ui->context->group);
        if (!*cursor) cursor->Init(GetResourceDatabase(), PString("Edit.cursor"), ui->context->group);
    }
    if (!*cursor) cursor->Init(ui->database, PString("Edit.cursor"), nullptr);
    cursorIndex = text.Length();
    UpdateAutoExpand();
    PositionCursor(nullptr);
    SetDirty();
    return true;
}

void __cdecl EditBox::CloseEditCursor()
{
    GetDesktop()->timer.Remove(this);
    delete cursor;
    cursor = nullptr;
}

bool __cdecl EditBox::LostKeyFocus()
{
    if (IsEdit()) {
        savedText = text;
        if (IsReference()) SetValueString(savedText);
        NewStringValue();
    }
    CloseEditCursor();
    onLostKeyFocus();
    SetEdit(false);
    cursorIndex = scroll = 0;
    SetDirty();
    return true;
}

void __cdecl EditBox::LostEditFocus() { LostKeyFocus(); }

void __cdecl EditBox::SetCursorVisible(bool value)
{
    editFlags = (editFlags & ~4u) | (value << 2);
    if (cursor) cursor->SetVisible(value);
}

bool __cdecl EditBox::Timer()
{
    SetDirty();
    if (!IsEdit()) return true;
    SetCursorVisible(!IsCursorVisible());
    return false;
}

void EditBox::ResetBlink()
{
    GetDesktop()->ResetEvent(this, 1000);
    SetCursorVisible(true);
}

bool __cdecl EditBox::LDown(Region** path, const Point& point)
{
    if (*path && (*path)->LClick(path - 1, point)) return true;
    cursorIndex = GetCursorIndex(point);
    SetDirty();
    ResetBlink();
    onDown();
    return true;
}

int __cdecl EditBox::GetCursorIndex(const Point& point)
{
    const PString value = GetDisplayValue();
    const unsigned target = scroll - GetAbsPos().x + point.x;
    const char* chars = value.Text();
    if (!chars) return 0;
    unsigned offset = 0;
    int index = 0;
    while (chars[index]) {
        const int width = currentIcon->GetW(chars + index, 1);
        if (offset + width / 2 > target) break;
        offset += width;
        ++index;
    }
    return index;
}

int __cdecl EditBox::GetCursorPosition(const Rect* area)
{
    const PString value = GetDisplayValue();
    if (!value.Text() || !IsEdit()) return 0;
    const int origin = currentIcon->GetW(value.Text(), 0, area);
    const int position = currentIcon->GetW(value.Text(), cursorIndex, area);
    if (position - scroll > 3 * w / 4) {
        scroll = position - 3 * w / 4;
        const int limit = currentIcon->GetW(value.Text(), area) - w + 3;
        if (scroll > limit) scroll = limit;
    }
    if (position < scroll + w / 4) scroll = position - w / 4;
    const int minimum = origin < 0 ? origin : 0;
    if (scroll < minimum) scroll = minimum;
    return position;
}

void EditBox::PositionCursor(const Rect* area)
{
    const int position = GetCursorPosition(area);
    if (cursor) {
        const Point pos = GetAbsPos();
        *cursor = Point{pos.x + position - scroll, pos.y + h};
    }
}

void __cdecl EditBox::NewPos()
{
    if (auto* group = dynamic_cast<Group*>(Parent())) group->NewPosSub(this);
    Region::NewPos();
    if (cursor && IsEdit()) PositionCursor(nullptr);
}

void __cdecl EditBox::PaintThis(Bitmap& bitmap, const Rect& area, const Rect& clip)
{
    const PString value = GetDisplayValue();
    int mode = 0;
    if (IsEdit()) PositionCursor(&area);
    else {
        if (IsMultiline()) mode |= 1;
        if (IsWordWrap()) mode |= IsWordDivision() ? 2 : 6;
    }
    currentIcon->Render(bitmap, area, clip, fontInfo.GetColorList(), Point{-scroll, 0}, mode, value.Text());
}

bool __cdecl EditBox::KeyPress(KeyboardEvent event)
{
    if (!(event.data & 0x80)) return false;
    switch (event.data & 0xff00c7) {
    case 0x610080: case 0x620080: case 0x5e0080: case 0x630080: break;
    default: onKeyPress(); break;
    }
    return IsEdit() ? EditKeyPress(event) : NormalKeyPress(event);
}

bool __cdecl EditBox::NormalKeyPress(KeyboardEvent) { return false; }

bool __cdecl EditBox::CharInput(CharEvent event)
{
    if (!IsEdit()) return false;
    if (event.ch == 0x7f) return true;
    if (keyLookup.node && PString::Cache()->Find(keyLookup.node, event.ch, 0) == -1) return false;
    InsertChar(event.ch);
    ResetBlink();
    return true;
}

bool __cdecl EditBox::EditKeyPress(KeyboardEvent event)
{
    const bool control = (event.data & 2) != 0;
    switch ((event.data >> 16) & 0xff) {
    case 0x61: CursorLeft(); break;
    case 0x62: CursorRight(); break;
    case 0x5e: CursorHome(); break;
    case 0x63: CursorEnd(); break;
    case 0x0f:
        if (cursorIndex) {
            if (control) EraseToStart();
            else Backspace();
        }
        break;
    case 0x67:
        if (static_cast<unsigned>(cursorIndex) != text.Length()) {
            if (control) EraseToEnd();
            else Erase();
        }
        break;
    case 0x1d: Enter(); break;
    case 0x01:
        onEscape();
        text = IsConfigReference() ? GetValueString() : savedText;
        cursorIndex = 0;
        SetDirty();
        GetDesktop()->SetKeyFocus(nullptr);
        break;
    default: return false;
    }
    ResetBlink();
    return true;
}

bool __cdecl EditBox::CursorLeft()
{
    if (!cursorIndex) return false;
    --cursorIndex;
    SetDirty();
    return true;
}

bool __cdecl EditBox::CursorRight()
{
    if (static_cast<unsigned>(cursorIndex) >= text.Length()) return false;
    ++cursorIndex;
    SetDirty();
    return true;
}

bool __cdecl EditBox::CursorHome()
{
    if (!cursorIndex) return false;
    cursorIndex = 0;
    SetDirty();
    return true;
}

bool __cdecl EditBox::CursorEnd()
{
    if (static_cast<unsigned>(cursorIndex) == text.Length()) return false;
    cursorIndex = text.Length();
    SetDirty();
    return true;
}

bool __cdecl EditBox::InsertChar(unsigned ch)
{
    if (text.Length() >= static_cast<unsigned>(maxLength)) return false;
    SetDirty();
    text.node = PString::Cache()->Ins(text.node, ch, cursorIndex, 1);
    CursorRight();
    SetDirty();
    return true;
}

bool __cdecl EditBox::EraseToStart()
{
    if (!cursorIndex) return false;
    SetDirty();
    text.node = PString::Cache()->Del(text.node, 0, cursorIndex);
    cursorIndex = 0;
    SetDirty();
    return true;
}

bool __cdecl EditBox::EraseToEnd()
{
    if (text.Length() == static_cast<unsigned>(cursorIndex)) return false;
    SetDirty();
    text.node = PString::Cache()->Del(text.node, cursorIndex, text.Length() - cursorIndex);
    SetDirty();
    return true;
}

void __cdecl EditBox::Backspace()
{
    if (CursorLeft()) {
        text.node = PString::Cache()->Del(text.node, cursorIndex, 1);
        SetDirty();
    }
}

void __cdecl EditBox::Erase()
{
    SetDirty();
    text.node = PString::Cache()->Del(text.node, cursorIndex, 1);
    SetDirty();
}

void __cdecl EditBox::Enter()
{
    SetValueString(text);
    GetDesktop()->SetKeyFocus(nullptr);
    onUpdate();
    cursorIndex = scroll = 0;
    SetDirty();
}

}  // namespace Jet::UI
