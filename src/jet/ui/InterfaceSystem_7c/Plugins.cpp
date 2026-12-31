#include "Base.h"
#include "ControlLayout.h"
#include "Button.h"
#include "Desktop.h"
#include "DialogFiles.h"
#include "DialogResource.h"
#include "DialogUtils.h"
#include "DropDown.h"
#include "FactoryLookup.h"
#include "ListView.h"
#include "Menu.h"
#include "OSDFontPlugin.h"
#include "Row.h"
#include "Scroller.h"
#include "Slider.h"
#include "Tab.h"
#include "Tree.h"
#include "Window.h"

#include <jet/Config.h>

namespace Jet {

namespace {
template<class T>
T* CompleteControl(void (*constructor)())
{
    auto* storage = static_cast<T*>(Alloc::New(sizeof(T) + 8));
    try {
        return reinterpret_cast<T*(__thiscall*)(void*, int)>(constructor)(storage, 1);
    } catch (...) {
        Alloc::Delete(storage);
        throw;
    }
}
}

#define COMPLETE_CONTROL(T, size)                                                                                 \
    static_assert(sizeof(UI::T) + 8 == size);                                                                     \
    extern "C" void Ui##T##Construct();                                                                           \
    UI::T* UI::New##T() { return CompleteControl<UI::T>(Ui##T##Construct); }                                      \
    template<> UI::Region* __cdecl PluginFactoryOf<UI::T, UI::Region>::CreateInstance() const                     \
    {                                                                                                             \
        auto* instance = UI::New##T();                                                                             \
        this->AssignFactory(instance);                                                                             \
        return instance;                                                                                          \
    }

COMPLETE_CONTROL(Button, 0x18c)
COMPLETE_CONTROL(EditBox, 0x160)
COMPLETE_CONTROL(Static, 0x164)
COMPLETE_CONTROL(Switch, 0x200)
#undef COMPLETE_CONTROL

}  // namespace Jet

namespace Jet::UI {

namespace {
const UId regions("7653E000-BFD3-11d4-9AD7-0001025364B8");
const UId controls("7653E001-BFD3-11d4-9AD7-0001025364B8");
}

Region* __cdecl Region::CreateInstance(const PString& name)
{
    const char* text = name.Text();
    PString type = text[0] == 'I' ? PString(text + 1) : name;
    if (type == PString("Edit")) type = PString("EditBox");
    else if (type == PString("Aux")) type = PString("Auxiliary");

    FactoryLookup<Region> lookup(regions, type);
    if (lookup.factory) return lookup.factory->CreateInstance();
    FactoryLookup<Region> fallback(regions, PString("Custom"));
    return fallback.factory ? fallback.factory->CreateInstance() : nullptr;
}

Region* __cdecl Region::CreateInstance(const PString& name, bool) { return CreateInstance(name); }

Region* __cdecl Region::CreateInstance(const ConfigData& data, bool dialog)
{
    PString type;
    data >> type;
    if (!type.Length()) return nullptr;
    Region* root = CreateInstance(dialog ? PString("IDialog") : type);
    if (root) {
        DLTree<Region> tree;
        tree.Add(root);
        root->SetProperties(data, &tree);
        tree.Unlink(root);
    }
    return root;
}

// Registration order matters: Cluster and Custom share an ID. These are the actual factories
// at 0x26f90, not the larger set of historical names still present in plugins.ini.
extern "C" void __cdecl JetGetPluginsInterfaceSystem()
{
#define REGISTER(type, id, group) new PluginFactoryOf<type, Region>(PString(#type), UId(id), group)
    REGISTER(ListView, "7653E012-BFD3-11d4-9AD7-0001025364B8", regions);
    REGISTER(Auxiliary, "7653E023-BFD3-11d4-9AD7-0001025364B8", regions);
    REGISTER(Dialog, "7653E005-BFD3-11d4-9AD7-0001025364B8", regions);
    REGISTER(DialogFiles, "7653E006-BFD3-11d4-9AD7-0001025364B8", regions);
    REGISTER(DialogMessage, "7653E007-BFD3-11d4-9AD7-0001025364B8", regions);
    REGISTER(DialogOpenFile, "7653E008-BFD3-11d4-9AD7-0001025364B8", regions);
    REGISTER(DialogPopup, "7653E009-BFD3-11d4-9AD7-0001025364B8", regions);
    REGISTER(DialogQuery, "7653E00A-BFD3-11d4-9AD7-0001025364B8", regions);
    REGISTER(DialogToolTip, "7653E00B-BFD3-11d4-9AD7-0001025364B8", regions);
    REGISTER(DragnDrop, "7653E00C-BFD3-11d4-9AD7-0001025364B8", regions);
    REGISTER(Group, "7653E00F-BFD3-11d4-9AD7-0001025364B8", regions);
    REGISTER(Button, "7653E002-BFD3-11d4-9AD7-0001025364B8", controls);
    REGISTER(Check, "7653E003-BFD3-11d4-9AD7-0001025364B8", controls);
    REGISTER(Cluster, "7653E004-BFD3-11d4-9AD7-0001025364B8", controls);
    REGISTER(Custom, "7653E004-BFD3-11d4-9AD7-0001025364B8", controls);
    REGISTER(DropDown, "7653E00D-BFD3-11d4-9AD7-0001025364B8", controls);
    REGISTER(EditBox, "7653E00E-BFD3-11d4-9AD7-0001025364B8", controls);
    REGISTER(Menu, "7653E013-BFD3-11d4-9AD7-0001025364B8", controls);
    REGISTER(MenuItem, "7653E014-BFD3-11d4-9AD7-0001025364B8", controls);
    REGISTER(Radio, "7653E015-BFD3-11d4-9AD7-0001025364B8", controls);
    REGISTER(Progress, "7653E017-BFD3-11d4-9AD7-0001025364B8", controls);
    REGISTER(RollUp, "7653E018-BFD3-11d4-9AD7-0001025364B8", controls);
    REGISTER(Row, "7653E019-BFD3-11d4-9AD7-0001025364B8", controls);
    REGISTER(Scroller, "7653E01A-BFD3-11d4-9AD7-0001025364B8", controls);
    REGISTER(Sep, "7653E01B-BFD3-11d4-9AD7-0001025364B8", controls);
    REGISTER(Slider, "7653E01C-BFD3-11d4-9AD7-0001025364B8", controls);
    REGISTER(Switch, "7653E01D-BFD3-11d4-9AD7-0001025364B8", controls);
    REGISTER(Static, "7653E01E-BFD3-11d4-9AD7-0001025364B8", controls);
    REGISTER(Spin, "7653E01F-BFD3-11d4-9AD7-0001025364B8", controls);
    REGISTER(Tab, "7653E020-BFD3-11d4-9AD7-0001025364B8", controls);
    REGISTER(Window, "7653E022-BFD3-11d4-9AD7-0001025364B8", controls);
    REGISTER(SplitWin, "18BC56EE-3956-45a3-B928-95EAAD9ED26E", controls);
#undef REGISTER
    new PluginFactoryOf<OSDFont8a, OSDFontPlugin>(PString("font8a"), UId("EDD11B60-23DF-4fe1-8F9C-DF06C073672D"),
                                                  UId("33D63B2A-1D47-4cd2-99CB-7282252D65F9"));
    new ResourceType<DialogResource>(PString("dialog.txt"), UId("4C414E90-BBDA-11d4-9AD7-0001025364B8"),
                                     UId("4C414E80-BBDA-11d4-9AD7-0001025364B8"));
    new PluginFactoryOf<Desktop, InterfaceSystem>(PString("InterfaceSystem"), InterfaceSystem::uid,
                                                  UId("6504EEE0-EAFB-11d4-9AD8-0001025364B8"));
}

}  // namespace Jet::UI
