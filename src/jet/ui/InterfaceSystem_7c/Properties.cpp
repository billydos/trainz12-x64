#include "Properties.h"

#include "Button.h"
#include "Desktop.h"
#include "RegionSelect.h"
#include "Scroller.h"
#include "Window.h"

namespace Jet::UI {
namespace {

Size Extent(const Region& child)
{
    return {child.x + child.w, child.y + child.h};
}

}  // namespace

IPropBase::IPropBase() { SetEvents(false); }

bool __cdecl IPropBase::Init() { return Value::Init(); }

void __cdecl IPropBase::SetDefaults()
{
    label = static_cast<Static*>(GetDesktop()->CreateControl(PString("Static")));
    label->SetSubControl(true);
    label->SetEvents(false);
    Add(label);
}

void __cdecl IPropBase::SetProperty(ConfigData& data, int)
{
    const PString title(data.GetName());
    label->SetValueString(title);
    label->SetAutoSize();
    label->SetSize(Size{50, label->h});
    SetSize(Extent(*label));
}

void __cdecl IPropBase::SetColumn(int column, int pos)
{
    if (column == 0) {
        label->SetPos(Point{pos, label->y});
    } else if (column == 1) {
        const int width = pos - label->x - 2;
        if (width <= 0) {
            label->SetVisible(false);
            return;
        }
        label->ResizeTo(Size{width, label->h});
    } else {
        return;
    }
    SetSize(Extent(*label));
}

void __cdecl IPropValue::SetDefaults()
{
    IPropBase::SetDefaults();
    editor = static_cast<EditBox*>(GetDesktop()->CreateControl(PString("EditBox")));
    Add(editor);
}

void __cdecl IPropValue::SetProperty(ConfigData& data, int depth)
{
    IPropBase::SetProperty(data, depth);
    editor->SetReference(&data);
    editor->Init();
    editor->SetAutoSize();
    editor->SetSize(Size{300, label->y + label->h});
    editor->SetPos(Point{52, 0});
    SetSize(Extent(*editor));
}

void __cdecl IPropValue::SetColumn(int column, int pos)
{
    IPropBase::SetColumn(column, pos);
    if (column != 1 && column != 2) return;

    const int width = column == 1 ? editor->x + editor->w - pos : pos - editor->x - 2;
    if (column == 1) editor->SetPos(Point{pos, editor->y});
    if (width <= 0) {
        editor->SetVisible(false);
        return;
    }
    if (column == 1) editor->ResizeTo(Size{width, editor->h});
    else editor->SetSize(Size{width, editor->h});
    editor->SetVisible(true);
    SetSize(Extent(*editor));
}

IProperties::IProperties()
{
    SetName(PString("IProperties"));
    flags &= ~(Droppable | Editable);
    SetDepth(3000);
    resourceName = PString("AuranJetResources");
}

IProperties::~IProperties() { delete properties; }

void __cdecl IProperties::SetDefaults()
{
    Dialog::SetDefaults();
    auto* window = static_cast<Window*>(GetDesktop()->CreateControl(PString("Window")));
    AddControl(window);
    window->ResizeTo(Size{500, 400});
    window->SetName(PString("Window"));
    window->SetCaption(PString("Interface Kit: Dialog List"));

    tree = static_cast<Scroller*>(GetDesktop()->CreateControl(PString("Scroller")));
    tree->MoveTo(Point{10, 20});
    tree->ResizeTo(Size{window->w - 30, window->h - 50});
    tree->SetName(PString("Tree"));
    tree->SetArrangement(Group::Tree);
    window->AddControl(tree);

    const auto addButton = [window](Button*& button, const char* text, int left) {
        button = static_cast<Button*>(GetDesktop()->CreateControl(PString("Button")));
        button->MoveTo(Point{left, window->h - 25});
        button->ResizeTo(Size{40, 18});
        button->SetName(PString(text));
        button->SetValue(text);
        window->AddControl(button);
    };
    addButton(apply, "Apply", 10);
    addButton(ok, "Ok", 50);
    addButton(cancel, "Cancel", 90);
}

bool __cdecl IProperties::Init()
{
    if (!tree) {
        tree = static_cast<Scroller*>(FindChild(PString("Tree"), false));
        apply = static_cast<Button*>(FindChild(PString("Apply"), false));
        ok = static_cast<Button*>(FindChild(PString("Ok"), false));
        cancel = static_cast<Button*>(FindChild(PString("Cancel"), false));
    }
    auto* window = static_cast<Window*>(FindChild(PString("Window"), false));
    window->SetCallback(PString("OnClose"), GetCallback(PString("DoClose")));
    apply->SetCallback(PString("OnClick"), GetCallback(PString("DoApply")));
    ok->SetCallback(PString("OnClick"), GetCallback(PString("DoOk")));
    cancel->SetCallback(PString("OnClick"), GetCallback(PString("DoCancel")));
    GetDesktop()->callback = GetCallback(PString("DoSelection"));
    BindKey(KeyboardEvent{(KC_ESC << 16) | 0x80}, GetCallback(PString("DoClose")));
    window->Center();
    SetEvents(true);
    return Dialog::Init();
}

CallBack __cdecl IProperties::GetCallback(const PString& key)
{
    if (key.Compare("DoSelection") == 0) return CallBack(this, &IProperties::DoSelection);
    if (key.Compare("DoApply") == 0) return CallBack(this, &IProperties::DoApply);
    if (key.Compare("DoCancel") == 0) return CallBack(this, &IProperties::DoCancel);
    if (key.Compare("DoOk") == 0) return CallBack(this, &IProperties::DoOk);
    return Dialog::GetCallback(key);
}

// 0x3c316 binds the desktop notification to the bare return at 0x8c00, not Refresh.
void __cdecl IProperties::DoSelection() {}

void __cdecl IProperties::DoApply()
{
    if (!properties || !selection) return;
    for (auto* item = selection->First(); item; item = selection->Next(item))
        item->SetProperties(*properties, &GetDesktop()->context->regions);
}

void __cdecl IProperties::DoOk()
{
    DoApply();
    DoClose();
}

void __cdecl IProperties::DoCancel() { DoClose(); }

void __cdecl IProperties::DoClose()
{
    GetDesktop()->callback = CallBack();
    Dialog::DoClose();
}

void __cdecl IProperties::Refresh(const DLList<SelectBase>* items)
{
    selection = items;
    if (selection) {
        // Refresh appends rows; earlier editors still reference their original config nodes.
        properties = new ConfigData(PString(""));
        for (auto* item = selection->First(); item; item = selection->Next(item))
            item->GetProperties(*properties, false);
    }
    if (!properties) return;
    tree->SetDirty();
    AddProperties(*properties, nullptr, 0);
    tree->SetupTree();
}

void IProperties::AddProperties(ConfigData& data, GControl* parent, int depth)
{
    for (int i = 0; i < data.GetChildCount(); ++i) {
        ConfigData& child = data[i];
        const bool branch = child.GetChildCount() != 0;
        IPropBase* row = branch ? new IPropBase : new IPropValue;
        row->SetDefaults();
        row->SetProperty(child, depth);
        row->Init();
        tree->AddTreeNode(parent, row);
        if (branch) AddProperties(child, row, depth + 1);
    }
}

}  // namespace Jet::UI
