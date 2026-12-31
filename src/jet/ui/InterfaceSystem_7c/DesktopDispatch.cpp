#include "Desktop.h"
#include "ControlLayout.h"
#include "DialogUtils.h"
#include "DragNDropState.h"
#include "Menu.h"

#include <jet/KernelStandard.h>

#include <cstring>
#include <typeinfo>

namespace Jet::UI {

DesktopContext* __cdecl Desktop::GetContext() const { return context; }
const AutoReference<InputUIExtension>& __cdecl Desktop::GetInput() const { return context->input; }
void __cdecl Desktop::SetStringTable(void* table) { stringTable = table; }
void* __cdecl Desktop::GetStringTable() const { return stringTable; }
void __cdecl Desktop::SetEditMode(bool edit) { editMode = edit; }
bool __cdecl Desktop::IsEditMode() const { return editMode; }

Dialog* __cdecl Desktop::LoadDialogResource(const PString& name, const ResourceDatabase* db, LoadOptions options)
{
    return LoadDialog(name, db, options);
}

Region* __cdecl Desktop::CreateRegion(const PString& type) { return CreateControl(type); }

void __cdecl Desktop::SetKeyFocus(Region* region)
{
    if (context->state) context->state->SetKeyFocus(region);
}

Region* __cdecl Desktop::GetKeyFocus() const { return context->state->GetKeyFocus(); }
const Mouse& __cdecl Desktop::GetMouse() const { return mouse; }

void __cdecl Desktop::SetCursorVisible(bool visible)
{
    if (context->cursor) context->cursor->SetVisible(visible);
}

bool __cdecl Desktop::IsCursorVisible() const
{
    return context->cursor && context->cursor->IsVisible();
}

void __cdecl Desktop::SetCursorResource(const CursorStack::Value& resource)
{
    context->cursor->Init(resource, nullptr);
}

void __cdecl Desktop::PushCursor() { cursorStack.Push(context->cursor->GetInstance()); }
void __cdecl Desktop::PopCursor() { context->cursor->Init(cursorStack.Pop(), nullptr); }
void __cdecl Desktop::ClosePopups() { context->root->ClosePopups(); }
bool __cdecl Desktop::HasPopups() const { return context->root->HasPopups(); }

GControl* __cdecl Desktop::GetFileType(const char* label, const char* suffix, int type)
{
    auto* item = NewSwitch();
    item->SetDefaults();
    const char* fallback = type == 1 ? "CkDirTypeDefault" : "CkFileTypeDefault";
    if (suffix && *suffix) {
        String icon;
        if (type == 1) icon = "CkDirType";
        else if (type == 2) icon = "CkFileType";
        else if (type == 3) icon = "CkTrueType";
        icon += suffix;
        if (!item->SetIcon(PString(icon))) item->SetIcon(PString(fallback));
    } else {
        item->SetIcon(PString(fallback));
    }
    item->SetBorder(PString(fallback));
    item->SetValueString(PString(label));
    item->Init();
    item->SetAutoSize();
    return item;
}

GControl* __cdecl Desktop::GetMenuFunction(const char* name)
{
    for (const auto& command : callbacks) {
        if (std::strcmp(command.name, name) != 0) continue;
        auto* item = static_cast<GControl*>(CreateControl(PString("MenuItem")));
        item->SetDefaults();
        item->SetCallback(PString("OnSelect"), GetCallback(PString(name)));
        const PString caption(command.description);
        if (auto* toggle = dynamic_cast<Switch*>(item)) {
            toggle->SetOnText(caption);
            toggle->SetOffText(caption);
        } else {
            item->SetValueString(caption);
        }
        item->SetToolTip(caption);
        if (typeid(*item) == typeid(MenuItem)) {
            String icon("CkInterface");
            icon += command.name + 2;
            if (!static_cast<MenuItem*>(item)->SetIcon(PString(icon)))
                static_cast<MenuItem*>(item)->SetIcon(PString("DefaultMenuItem"));
        }
        item->Init();
        item->SetAutoSize();
        return item;
    }
    return context->state->GetMenuFunction(name);
}

CallBack __cdecl Desktop::GetCallback(const PString& name)
{
    return context->state->GetCallback(name);
}

Region* __cdecl Desktop::CreateControl(const PString& type)
{
    Region* region = CreateSubControl(type);
    if (!region) return nullptr;
    region->SetNewDefaults();
    region->InitMissingGraphics();
    region->InitAll();
    region->Newsize();
    region->SetAutoSize();
    return region;
}

Region* __cdecl Desktop::CreateSubControl(const PString& type)
{
    Region* region = Region::CreateInstance(type);
    if (region) region->SetDefaults();
    return region;
}

void __cdecl Desktop::DoCreateControl(const PString& type)
{
    Region* region = CreateControl(type);
    if (!region) return;
    context->regions.Add(region);
    region->ForceDirty();
    region->MoveToAbs({mouse.pos.x - region->w / 2, mouse.pos.y - region->h / 2});
    auto* drag = static_cast<DragNDropState*>(FindState(PString("DragNDrop")));
    drag->ResetDelta();
    drag->Open(region, true);
}

}  // namespace Jet::UI
