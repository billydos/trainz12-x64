#include "Scroller.h"

#include "ListView.h"
#include "Slider.h"

namespace Jet::UI {
namespace {

constexpr unsigned Framed = 1, AutoResize = 2, AutoArrange = 4, KeepBottomBased = 8, Arranging = 16;
const PString kFramed("Framed"), kAutoResize("AutoResize"), kAutoArrange("AutoArrange"), kIndent("Indent");
const PString kVertical("VerticalSliderMode"), kHorizontal("HorizontalSliderMode");
const PString kListView("ListView"), kSlider("Slider"), kOnUpdate("OnUpdate");
const PString kLineUp("LineUp"), kLineDown("LineDown");

Region* DefaultControl(const PString& type)
{
    Region* control = Region::CreateInstance(type);
    control->SetDefaults();
    return control;
}

}  // namespace

Scroller::Scroller() : verSlider_(nullptr), hozSlider_(nullptr), listView_(nullptr), indent_{}
{
    SetDroppable(true);
    // The original leaves AutoResize and the unused bits untouched.
    scrollerFlags_ = (scrollerFlags_ & ~(Framed | KeepBottomBased | Arranging)) | AutoArrange;
    sliderModes_ = (sliderModes_ & ~0xffu) | 0x22;
}

Scroller::~Scroller() = default;

void __cdecl Scroller::SetDefaults()
{
    InitBorders();
    SetSize({100, 100});

    listView_ = static_cast<ListView*>(DefaultControl(kListView));
    listView_->SetName(kListView);
    listView_->SetSubControl(true);
    listView_->SetSize({w, h});
    Add(listView_);

    verSlider_ = static_cast<Slider*>(DefaultControl(kSlider));
    verSlider_->SetOrientation(Progress::TopToBottom);
    verSlider_->SetName(PString("VSlider"));
    verSlider_->SetSubControl(true);
    verSlider_->SetVisible(false);
    verSlider_->SetSize({12, h});
    Add(verSlider_);

    hozSlider_ = static_cast<Slider*>(DefaultControl(kSlider));
    hozSlider_->SetOrientation(Progress::LeftToRight);
    hozSlider_->SetName(PString("HSlider"));
    hozSlider_->SetSubControl(true);
    hozSlider_->SetVisible(false);
    hozSlider_->SetSize({w, 12});
    Add(hozSlider_);

    verSlider_->SetCallback(kOnUpdate, listView_->GetCallback(PString("DoVUpdate")));
    hozSlider_->SetCallback(kOnUpdate, listView_->GetCallback(PString("DoHUpdate")));
    SetFramed(true);
    SetAutoSize();
    SetDefaultGraphics(PString("Scroller"));
}

void __cdecl Scroller::SetDefaultGraphics(const PString& prefix)
{
    Region::SetDefaultGraphics(prefix);
    listView_->SetDefaultGraphics(WithSuffix(prefix, "View"));
    hozSlider_->SetDefaultGraphics(WithSuffix(prefix, "Hor"));
    verSlider_->SetDefaultGraphics(WithSuffix(prefix, "Ver"));
}

bool __cdecl Scroller::Init()
{
    listView_ = static_cast<ListView*>(FindChild(kListView, false));
    if (!listView_) return false;
    hozSlider_ = static_cast<Slider*>(FindChild(PString("HSlider"), false));
    if (!hozSlider_) return false;
    verSlider_ = static_cast<Slider*>(FindChild(PString("VSlider"), false));
    if (!verSlider_) return false;

    hozSlider_->SetCallback(kOnUpdate, listView_->GetCallback(PString("DoHUpdate")));
    verSlider_->SetCallback(kOnUpdate, listView_->GetCallback(PString("DoVUpdate")));
    verSlider_->SetButtonCallback("Dec", CallBack(this, &Scroller::LineUp));
    verSlider_->SetButtonCallback("Inc", CallBack(this, &Scroller::LineDown));
    hozSlider_->SetButtonCallback("Dec", CallBack(this, &Scroller::ColumnLeft));
    hozSlider_->SetButtonCallback("Inc", CallBack(this, &Scroller::ColumnRight));
    RefreshSliderSettings();
    return Value::Init();
}

bool __cdecl Scroller::GetProperties(ConfigData& data, bool all) const
{
    data(kFramed) << IsFramed();
    data(kAutoResize) << bool(scrollerFlags_ & AutoResize);
    data(kAutoArrange) << IsAutoArrange();
    data(kVertical) << static_cast<unsigned>(GetVerSliderMode());
    data(kHorizontal) << static_cast<unsigned>(GetHozSliderMode());
    data(kIndent) << indent_;
    return Base::GetProperties(data, all);
}

bool __cdecl Scroller::SetProperties(const ConfigData& data, DLTree<Region>* tree)
{
    bool framed = IsFramed(), autoResize = (scrollerFlags_ & AutoResize) != 0, autoArrange = IsAutoArrange();
    unsigned vertical = GetVerSliderMode(), horizontal = GetHozSliderMode();
    data(kFramed) >> framed;
    data(kAutoResize) >> autoResize;
    data(kAutoArrange) >> autoArrange;
    data(kVertical) >> vertical;
    data(kHorizontal) >> horizontal;
    data(kIndent) >> indent_;
    SetFramed(framed);
    scrollerFlags_ = (scrollerFlags_ & ~AutoResize) | (autoResize ? AutoResize : 0);
    SetAutoArrange(autoArrange);
    SetVerSliderMode(static_cast<SliderMode>(vertical));
    SetHozSliderMode(static_cast<SliderMode>(horizontal));
    return Base::SetProperties(data, tree);
}

void __cdecl Scroller::RefreshConfig()
{
    Region::RefreshConfig();
    RefreshSliderSettings();
}

void __cdecl Scroller::SetVerSliderMode(SliderMode mode)
{
    sliderModes_ = (sliderModes_ & ~0xf0u) | ((static_cast<unsigned>(mode) & 15) << 4);
}

void __cdecl Scroller::SetHozSliderMode(SliderMode mode)
{
    sliderModes_ = (sliderModes_ & ~0x0fu) | (static_cast<unsigned>(mode) & 15);
}

Scroller::SliderMode __cdecl Scroller::GetVerSliderMode() const
{
    return static_cast<SliderMode>(static_cast<int>(sliderModes_ << 24) >> 28);
}

Scroller::SliderMode __cdecl Scroller::GetHozSliderMode() const
{
    return static_cast<SliderMode>(static_cast<int>(sliderModes_ << 28) >> 28);
}

void __cdecl Scroller::SetFramed(bool value)
{
    scrollerFlags_ = (scrollerFlags_ & ~Framed) | (value ? Framed : 0);
}

void __cdecl Scroller::SetKeepBottomBased(bool value)
{
    scrollerFlags_ = (scrollerFlags_ & ~KeepBottomBased) | (value ? KeepBottomBased : 0);
}

void __cdecl Scroller::SetAutoArrange(bool value)
{
    scrollerFlags_ = (scrollerFlags_ & ~AutoArrange) | (value ? AutoArrange : 0);
}

bool __cdecl Scroller::IsFramed() const { return (scrollerFlags_ & Framed) != 0; }
bool __cdecl Scroller::IsAutoArrange() const { return (scrollerFlags_ & AutoArrange) != 0; }
bool __cdecl Scroller::IsAutoSize() const { return listView_->IsAutoSize(); }
void __cdecl Scroller::SetAutoSize() { listView_->SetAutoSize(true); }
void __cdecl Scroller::SetAutoSize(bool value) { listView_->SetAutoSize(value); }
void __cdecl Scroller::SetModeFixed(bool value) { listView_->SetModeFixed(value); }
void __cdecl Scroller::SetLockedView(bool value) { listView_->SetLockedView(value); }
void __cdecl Scroller::SetArrangement(Group::Arrange value) { listView_->SetArrangement(value); }

void __cdecl Scroller::RefreshSliderSettings()
{
    if (!verSlider_ || !hozSlider_) return;
    const bool movable = !IsAutoArrange();
    verSlider_->SetSubMovable(movable);
    hozSlider_->SetSubMovable(movable);
    const SliderMode vertical = GetVerSliderMode();
    if (vertical == SliderHidden || vertical == SliderVisible) verSlider_->SetVisible(vertical == SliderVisible);
    const SliderMode horizontal = GetHozSliderMode();
    if (horizontal == SliderHidden || horizontal == SliderVisible) hozSlider_->SetVisible(horizontal == SliderVisible);
    if (vertical == SliderAuto || horizontal == SliderAuto) RefreshSliders();
}

void __cdecl Scroller::RefreshSliders()
{
    const Size content = listView_->GetViewSize();
    Size viewport{listView_->w, listView_->h};
    if (GetHozSliderMode() == SliderAuto) {
        const bool show = IsEditMode() || listView_->GetViewPos().x > 0 || content.w > listView_->w;
        if (show != hozSlider_->IsVisible()) {
            if (!show) viewport.h = h;
            hozSlider_->SetVisible(show);
            if (show) viewport.h = hozSlider_->y;
        }
    }
    if (GetVerSliderMode() == SliderAuto) {
        const bool show = IsEditMode() || listView_->GetViewPos().y > 0 || content.h > listView_->h;
        if (show != verSlider_->IsVisible()) {
            verSlider_->SetVisible(show);
            viewport.w = show ? verSlider_->x : w;
        }
    }
    if (viewport.h != listView_->h || viewport.w != listView_->w) listView_->ResizeTo(viewport);
    RefreshSliderPositions();

    const Point pos = listView_->GetViewPos();
    verSlider_->SetTotalItems(content.h);
    verSlider_->SetDisplayedItems(listView_->h);
    verSlider_->SetCurrentItem(pos.y);
    hozSlider_->SetTotalItems(content.w);
    hozSlider_->SetDisplayedItems(listView_->w);
    hozSlider_->SetCurrentItem(pos.x);
}

void __cdecl Scroller::RefreshSliderPositions()
{
    if (!IsAutoArrange()) return;
    scrollerFlags_ |= Arranging;
    verSlider_->MoveTo({w - verSlider_->w - indent_.w, indent_.y});
    const int height = h - (hozSlider_->IsVisible() ? hozSlider_->h : 0) - indent_.h - indent_.y + 1;
    verSlider_->ResizeTo({verSlider_->w, height});
    hozSlider_->MoveTo({indent_.x, h - hozSlider_->h - indent_.h});
    const int width = w - (verSlider_->IsVisible() ? verSlider_->w : 0) - indent_.w - indent_.x + 1;
    hozSlider_->ResizeTo({width, hozSlider_->h});
    scrollerFlags_ &= ~Arranging;
}

void __cdecl Scroller::Newsize()
{
    GControl::Newsize();
    if (IsAutoSize()) {
        Size viewport{w + 1 - indent_.w - indent_.x, h + 1 - indent_.h - indent_.y};
        if (viewport.w < 0) viewport.w = 0;
        if (viewport.h < 0) viewport.h = 0;
        const Size content = listView_->GetViewSize();
        const Point pos = listView_->GetViewPos();
        if (content.w + pos.x > viewport.w || content.h + pos.y > viewport.h) {
            if (verSlider_->IsVisible()) viewport.w -= verSlider_->w;
            if (hozSlider_->IsVisible()) viewport.h -= hozSlider_->h;
        }
        if (IsAutoArrange()) {
            scrollerFlags_ |= Arranging;
            listView_->ResizeTo(viewport);
            listView_->MoveTo({indent_.x, indent_.y});
            scrollerFlags_ &= ~Arranging;
        }

        // Resizing may reflow the list. Each axis correction notifies the sliders separately.
        const Size size = listView_->GetViewSize();
        Point offset = listView_->GetViewPos();
        if (size.w - offset.x < listView_->w) {
            offset.x = size.w - listView_->w;
            listView_->SetViewPos({offset.x > 0 ? offset.x : 0, offset.y});
        }
        if (size.h - offset.y < listView_->h) {
            offset.y = size.h - listView_->h;
            listView_->SetViewPos({offset.x, offset.y > 0 ? offset.y : 0});
        }
    }
    RefreshSliders();
}

void __cdecl Scroller::NewsizeSub(Region*) { RefreshSliders(); }
void __cdecl Scroller::NewDialog() { Newsize(); }

const Rect __cdecl Scroller::GetViewRect()
{
    const Size size{listView_->w, listView_->h};
    const Point pos = listView_->GetAbsPos();
    return {pos.x, pos.y, size.w, size.h};
}

Size __cdecl Scroller::GetIdealSize() const
{
    const Size size = listView_->GetViewSize();
    return {size.w + indent_.w, size.h + indent_.h};
}

Size __cdecl Scroller::GetViewSize() const { return listView_->GetViewSize(); }
Point __cdecl Scroller::GetViewPos() const { return listView_->GetViewPos(); }
void __cdecl Scroller::SetViewPos(const Point& pos) { listView_->SetViewPos(pos); }

void __cdecl Scroller::LineUp()
{
    listView_->LineUp();
    verSlider_->SetCurrentItem(listView_->GetViewPos().y);
    SetDirty();
}

void __cdecl Scroller::LineDown()
{
    listView_->LineDown();
    verSlider_->SetCurrentItem(listView_->GetViewPos().y);
    SetDirty();
}

void __cdecl Scroller::ColumnLeft()
{
    listView_->ColumnLeft();
    hozSlider_->SetCurrentItem(listView_->GetViewPos().x);
    SetDirty();
}

void __cdecl Scroller::ColumnRight()
{
    listView_->ColumnRight();
    hozSlider_->SetCurrentItem(listView_->GetViewPos().x);
    SetDirty();
}

void __cdecl Scroller::PageUp() { listView_->PageUp(); }
void __cdecl Scroller::PageDown() { listView_->PageDown(); }

bool __cdecl Scroller::KeyPress(KeyboardEvent event)
{
    if (!(event.data & 0x80)) return false;
    switch ((event.data >> 16) & 0xff) {
    case 0x5f: LineUp(); break;
    case 0x60: PageUp(); break;
    case 0x64: LineDown(); break;
    case 0x65: PageDown(); break;
    default: return false;
    }
    return true;
}

void __cdecl Scroller::SetCallback(const PString& key, const CallBack& callback)
{
    listView_->SetCallback(key, callback);
}

CallBack __cdecl Scroller::GetCallback(const PString& key)
{
    if (key == kLineUp) return CallBack(this, &Scroller::LineUp);
    if (key == kLineDown) return CallBack(this, &Scroller::LineDown);
    return Region::GetCallback(key);
}

bool __cdecl Scroller::GotKeyFocus() { return listView_->GotKeyFocus(); }
bool __cdecl Scroller::LostKeyFocus() { return listView_->LostKeyFocus(); }
bool __cdecl Scroller::DragGotFocus(DNDPack* pack, bool flag) { return listView_->DragGotFocus(pack, flag); }
void __cdecl Scroller::DragLostFocus(DNDPack* pack) { listView_->DragLostFocus(pack); }
void __cdecl Scroller::DoDrop(DNDPack* pack) { listView_->DoDrop(pack); }

bool __cdecl Scroller::GetValueBool() const { return listView_->GetValueBool(); }
int __cdecl Scroller::GetValueInt() const { return listView_->GetValueInt(); }
float __cdecl Scroller::GetValueFloat() const { return listView_->GetValueFloat(); }
const PString __cdecl Scroller::GetValueString() const { return listView_->GetValueString(); }
void __cdecl Scroller::SetValueBool(bool value) { listView_->SetValueBool(value); }
void __cdecl Scroller::SetValueInt(int value) { listView_->SetValueInt(value); }
void __cdecl Scroller::SetValueFloat(float value) { listView_->SetValueFloat(value); }
void __cdecl Scroller::SetValueString(const PString& value) { listView_->SetValueString(value); }

void __cdecl Scroller::AddControl(Region* control) { listView_->AddControl(control); }

void __cdecl Scroller::AddControl(Region* control, Region* parent)
{
    const Size old{listView_->w, listView_->h};
    listView_->AddControl(control, parent);
    if (IsAutoSize()) {
        const Size delta{old.w - listView_->w, old.h - listView_->h};
        if (delta.w || delta.h) Resize(delta);
    }
}

void __cdecl Scroller::UnlinkControl(Region* control)
{
    listView_->UnlinkControl(control);
    RefreshSliders();
}

void __cdecl Scroller::DeleteAll()
{
    listView_->DeleteAll();
    RefreshSliders();
}

ListView* __cdecl Scroller::GetListView() const { return listView_; }
void __cdecl Scroller::AddItem(GControl* item) { AddControl(item); }
GControl* __cdecl Scroller::AddItem(const PString& text) { return listView_->AddItem(text); }
void __cdecl Scroller::AddItemFast(GControl* item) { listView_->AddItemFast(item); }
void __cdecl Scroller::RemoveItem(GControl* item) { listView_->RemoveItem(item); }
void __cdecl Scroller::DeleteItem(GControl* item) { listView_->DeleteItem(item); }
void __cdecl Scroller::DeleteItem(const PString& text) { listView_->DeleteItem(text); }
void __cdecl Scroller::MoveUp(GControl* item) { listView_->MoveUp(item); }
void __cdecl Scroller::MoveDown(GControl* item) { listView_->MoveDown(item); }
void __cdecl Scroller::MoveTop(GControl* item) { listView_->MoveTop(item); }
void __cdecl Scroller::MoveBottom(GControl* item) { listView_->MoveBottom(item); }
void __cdecl Scroller::SelectItem(GControl* item) { listView_->SelectObject(item, false); }
void __cdecl Scroller::ClearSelected() { listView_->ClearSelection(); }
GControl* __cdecl Scroller::GetSelected() const { return listView_->GetSelected(); }
int __cdecl Scroller::GetCount() const { return listView_->GetCount(); }
int __cdecl Scroller::GetSelectedCount() const { return listView_->GetSelectedCount(); }
void __cdecl Scroller::GetList(FastDynamicArray<Region*>& out) { listView_->GetList(out); }
void __cdecl Scroller::GetSelectedList(FastDynamicArray<Region*>& out) { listView_->GetSelectedList(out); }
void __cdecl Scroller::SetupTree() { listView_->SetupTree(); }
void __cdecl Scroller::AddTreeNode(GControl* item) { listView_->AddTreeNode(item); }
void __cdecl Scroller::AddTreeNode(GControl* parent, GControl* item) { listView_->AddTreeNode(parent, item); }

void __cdecl Scroller::Sort(const PString& first, const PString& second, bool descending)
{
    listView_->Sort(first, second, descending);
}

void __cdecl Scroller::Sort(bool first, bool second) { listView_->Sort(first, second); }

}  // namespace Jet::UI
