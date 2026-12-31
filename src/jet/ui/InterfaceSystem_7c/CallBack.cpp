#include "CallBack.h"
#include "Region.h"

namespace Jet::UI {

JET_LAYOUT32(sizeof(CallCpp<Region>) == 0x30);

void HotKeyList::InsertBefore(DLListNode* next, HotKey* binding)
{
    binding->next = next;
    binding->prev = next->prev;
    next->prev->next = binding;
    next->prev = binding;
    ++count;
}

void HotKeyList::Bind(KeyboardEvent key, const CallBack& callback, bool flag)
{
    InsertBefore(root.next, new HotKey(key, callback, flag));
}

void HotKeyList::Append(KeyboardEvent key, const CallBack& callback)
{
    InsertBefore(&root, new HotKey(key, callback));
}

HotKey* HotKeyList::Find(KeyboardEvent key) const
{
    for (auto* node = root.next; node != &root; node = node->next) {
        auto* binding = static_cast<HotKey*>(node);
        if (binding->Matches(key)) return binding;
    }
    return nullptr;
}

bool HotKeyList::Check(KeyboardEvent key) const
{
    auto* binding = Find(key);
    if (!binding) return false;
    binding->callback();
    return true;  // A saved key consumes the event even with no callback.
}

void HotKeyList::Remove(HotKey* binding)
{
    binding->prev->next = binding->next;
    binding->next->prev = binding->prev;
    binding->prev = binding->next = nullptr;
    --count;
    delete binding;
}

void HotKeyList::Clear()
{
    while (count) Remove(static_cast<HotKey*>(root.next));
}

void __cdecl Region::BindKey(KeyboardEvent key, const CallBack& callback)
{
    hotKeys.Bind(key, callback);
}

void __cdecl Region::UnbindKey(KeyboardEvent key)
{
    auto* node = hotKeys.root.next;
    while (node != &hotKeys.root) {
        auto* binding = static_cast<HotKey*>(node);
        node = node->next;
        if (binding->Matches(key)) hotKeys.Remove(binding);
    }
}

void __cdecl Region::DumpCallback(Console& console, const PString& name, const CallBack&) const
{
    console.Printf(" - Callback  : %s -> %s\n", name.Text(), "");
}

}  // namespace Jet::UI
