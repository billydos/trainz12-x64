#include "State.h"
#include "Desktop.h"
#include "Dialog.h"
#include "Menu.h"
#include "Value.h"

#include <cstring>

namespace Jet::UI {
namespace {

// Named targets keep their interned name immediately after the reference count.
struct NamedCallback : CallBackBase {
    PString name;
};

CallbackEntry* FindCallback(const CallBackSystem& system, const PString& name)
{
    for (auto* entry = system.callbacks; entry; entry = entry->next) {
        auto* target = static_cast<NamedCallback*>(entry->callback.Target());
        if ((target ? target->name : entry->name) == name) return entry;
    }
    return nullptr;
}

EventList* FindEvent(const CallBackSystem& system, const PString& name)
{
    for (auto* entry = system.events; entry; entry = entry->next)
        if (entry->name == name) return entry->list;
    return nullptr;
}

unsigned EventState(InputUIExtensionState state)
{
    // The event map packs the two 2-bit fields above the four-bit field.
    const unsigned bits = state.data;
    return (bits & 0xffff00ff) | ((bits & 0x300) << 6) | ((bits & 0xc00) << 2) | ((bits & 0xf000) >> 4);
}

void PushEvent(EventList& list, InputUIExtensionState state, const CallBack& callback)
{
    auto* entry = new EventBind;
    entry->state = EventState(state);
    entry->callback = callback;
    entry->next = list.root.next;
    entry->prev = &list.root;
    entry->next->prev = entry;
    list.root.next = entry;
    ++list.count;
}

// 0x06a2d and 0x06b7d defer removal of the event currently being dispatched.
EventBind** activeEvent;
bool removeActiveEvent;

void PopEvents(EventList& list, InputUIExtensionState state, bool restore)
{
    const unsigned match = EventState(state);
    auto* node = list.root.next;
    while (node != &list.root) {
        auto* entry = static_cast<EventBind*>(node);
        node = node->next;
        if (entry->state != match) continue;
        const bool marker = !entry->callback;
        if (marker && !restore) break;
        if (!marker && activeEvent && *activeEvent == entry) {
            removeActiveEvent = true;
            continue;
        }
        entry->prev->next = entry->next;
        entry->next->prev = entry->prev;
        entry->next = entry->prev = nullptr;
        --list.count;
        delete entry;
        if (marker) break;
    }
}

KeyboardEvent Key(int key, InputUIExtensionState state)
{
    return {(state.data & 0xff00ffff) | (static_cast<unsigned char>(key) << 16)};
}

void PopKeys(HotKeyList& list, KeyboardEvent key, bool restore)
{
    // Retail 0x48b14/0x48ca4 dereferences null on exhaustion; stop if there is no saved marker.
    while (auto* entry = list.Find(key)) {
        const bool marker = entry->flag;
        if (marker && !restore) break;
        list.Remove(entry);
        if (marker) break;
    }
}

} // namespace

bool __cdecl State::CheckHotKeys(const HotKeyList& list, KeyboardEvent key)
{
    return list.Check(key);
}

bool __cdecl State::CheckDesktopHotKeys(KeyboardEvent key)
{
    return CheckHotKeys(desktop->hotKeys, key);
}

GControl* __cdecl State::GetMenuFunction(const char*)
{
    auto* item = new MenuItem;
    item->SetDefaults();
    item->Init();
    return item;
}

CallBack __cdecl State::GetCallback(const PString& name)
{
    if (callbackSystem) {
        auto* entry = FindCallback(*callbackSystem, name);
        if (entry && entry->callback) return entry->callback;
    }
    auto* entry = FindCallback(*bindings, name);
    if (entry && entry->callback) return entry->callback;
    for (const auto& command : Desktop::callbacks)
        if (std::strcmp(command.name, name.Text()) == 0) return CallBack(desktop, command.method);
    return {};
}

void __cdecl State::SetCallback(const PString& name, const CallBack& callback)
{
    if (name == PString("OnSelection")) desktop->callback = callback;
}

void __cdecl State::RegisterCallbackSystem(CallBackSystem* system)
{
    callbackSystem = system;
}

void __cdecl State::BindEvent(const PString& name, InputUIExtensionState state, const PString& action)
{
    if (auto* entry = FindCallback(*bindings, action))
        if (auto* list = FindEvent(*bindings, name)) PushEvent(*list, state, entry->callback);
}

void __cdecl State::UnbindEvent(const PString& name, InputUIExtensionState state)
{
    if (auto* list = FindEvent(*bindings, name)) PopEvents(*list, state, false);
}

void __cdecl State::SaveEvent(const PString& name, InputUIExtensionState state)
{
    if (auto* list = FindEvent(*bindings, name)) PushEvent(*list, state, {});
}

void __cdecl State::RestoreEvent(const PString& name, InputUIExtensionState state)
{
    if (auto* list = FindEvent(*bindings, name)) PopEvents(*list, state, true);
}

void __cdecl State::BindKey(int key, InputUIExtensionState state, const CallBack& callback)
{
    keys.Bind(Key(key, state), callback);
}

void __cdecl State::BindKey(int key, InputUIExtensionState state, const PString& name)
{
    if (!name.Text()) return;
    auto* entry = FindCallback(*bindings, name);
    if (entry && entry->callback) keys.Bind(Key(key, state), entry->callback);
}

void __cdecl State::UnbindKey(int key, InputUIExtensionState state)
{
    PopKeys(keys, Key(key, state), false);
}

void __cdecl State::SaveKey(int key, InputUIExtensionState state)
{
    keys.Bind(Key(key, state), {}, true);
}

void __cdecl State::RestoreKey(int key, InputUIExtensionState state)
{
    PopKeys(keys, Key(key, state), true);
}

// Desktop command table at 0x95788, initialized by 0x55960. These four commands
// share the empty function at 0x8c00, but still return a callable target.
void __cdecl Desktop::CallbackNull() {}

void __cdecl Desktop::CallbackExit()
{
    flags |= 4;
}

template<unsigned I>
void __cdecl Desktop::CallbackCreate()
{
    const char* type = callbacks[I].name;
    if constexpr (I == 19) type = "IDialog";
    if constexpr (I == 22) type = "Sep";
    if constexpr (I == 29) type = "DragnDrop";
    DoCreateControl(PString(type));
}

const Desktop::CallbackEntry Desktop::callbacks[34] = {
    {"Null", "DoNull", &Desktop::CallbackNull},
    {"Debug Console", "DoDebugConsole", &Desktop::CallbackNull},
    {"Exit", "DoClose", &Desktop::CallbackExit},
    {"Button", "DoCreateButton", &Desktop::CallbackCreate<3>},
    {"Window", "DoCreateWindow", &Desktop::CallbackCreate<4>},
    {"RollUp", "DoCreateRollUp", &Desktop::CallbackCreate<5>},
    {"EditBox", "DoCreateEditBox", &Desktop::CallbackCreate<6>},
    {"Menu", "DoCreateMenu", &Desktop::CallbackCreate<7>},
    {"MenuItem", "DoCreateMenuItem", &Desktop::CallbackCreate<8>},
    {"Progress", "DoCreateProgress", &Desktop::CallbackCreate<9>},
    {"Scroller", "DoCreateScroller", &Desktop::CallbackCreate<10>},
    {"Text", "DoCreateText", &Desktop::CallbackCreate<11>},
    {"Static", "DoCreateStatic", &Desktop::CallbackCreate<12>},
    {"Slider", "DoCreateSlider", &Desktop::CallbackCreate<13>},
    {"Switch", "DoCreateSwitch", &Desktop::CallbackCreate<14>},
    {"Spin", "DoCreateSpin", &Desktop::CallbackCreate<15>},
    {"Cluster", "DoCreateCluster", &Desktop::CallbackCreate<16>},
    {"Custom", "DoCreateCustom", &Desktop::CallbackCreate<17>},
    {"DropDown", "DoCreateDropDown", &Desktop::CallbackCreate<18>},
    {"Dialog", "DoCreateDialog", &Desktop::CallbackCreate<19>},
    {"Radio", "DoCreateRadio", &Desktop::CallbackCreate<20>},
    {"Check", "DoCreateCheck", &Desktop::CallbackCreate<21>},
    {"Seperator", "DoCreateSep", &Desktop::CallbackCreate<22>},
    {"Tab", "DoCreateTab", &Desktop::CallbackCreate<23>},
    {"EditBase", "DoCreateEditBase", &Desktop::CallbackCreate<24>},
    {"ViewPort", "DoCreateViewPort", &Desktop::CallbackCreate<25>},
    {"Compound", "DoCreateCompound", &Desktop::CallbackCreate<26>},
    {"Row", "DoCreateRow", &Desktop::CallbackCreate<27>},
    {"FontTest", "DoCreateFontTest", &Desktop::CallbackNull},
    {"Drop-n-Drag", "DoCreateDragnDrop", &Desktop::CallbackCreate<29>},
    {"Paragraph", "DoCreateParagraph", &Desktop::CallbackCreate<30>},
    {"SplitWin", "DoCreateSplitWin", &Desktop::CallbackCreate<31>},
    {"Create Any", "DoCreateAny", &Desktop::CallbackCreateAny},
    {"ToggleDrawMethod", "DoToggleDrawMethod", &Desktop::CallbackNull},
};

void __cdecl Desktop::CallbackCreateAny()
{
    if (createDialog) return;
    createDialog = LoadDialog("CkInterfaceCreateAny.dialog", false, false);
    SetKeyFocus(createDialog->GetControl(PString("EditBox")));
    auto bind = [this](const char* control, const char* event, CallCpp<Desktop>::Method method) {
        createDialog->GetControl(PString(control))->SetCallback(PString(event), CallBack(this, method));
    };
    bind("Edit", "OnUpdate", &Desktop::CallbackCreateAccept);
    bind("Ok", "OnClick", &Desktop::CallbackCreateAccept);
    bind("Cancel", "OnClick", &Desktop::CallbackCreateCancel);
    bind("Window", "OnClose", &Desktop::CallbackCreateCancel);
}

void __cdecl Desktop::CallbackCreateAccept()
{
    if (!createDialog) return;
    const auto type = static_cast<Value*>(createDialog->GetControl(PString("Edit")))->GetValue();
    if (type.Length()) DoCreateControl(type);
    CallbackCreateCancel();
}

void __cdecl Desktop::CallbackCreateCancel()
{
    if (!createDialog) return;
    createDialog->DoClose();
    createDialog = nullptr;
}

} // namespace Jet::UI
