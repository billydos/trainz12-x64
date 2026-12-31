#include "LocalVtable.h"
#include <cstdio>
#include <cstdlib>

namespace {
struct Event { void** table; void* parent; };

void Check(bool ok, const char* message)
{
    if (!ok) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        std::exit(1);
    }
}

template<class T> T Proc(HMODULE module, const char* name)
{
    auto proc = GetProcAddress(module, name);
    Check(proc != nullptr, name);
    return reinterpret_cast<T>(proc);
}

void Run(HMODULE module)
{
    Event a{nullptr, &a}, b{}, c{};
    auto ctor = Proc<Event*(__thiscall*)(Event*)>(module, "??0Event@UI@Jet@@QAE@XZ");
    auto copy = Proc<Event*(__thiscall*)(Event*, const Event&)>(module, "??0Event@UI@Jet@@QAE@ABV012@@Z");
    auto assign = Proc<Event*(__thiscall*)(Event*, const Event&)>(module, "??4Event@UI@Jet@@QAEAAV012@ABV012@@Z");
    auto set = Proc<void(__cdecl*)(Event*, void*)>(module, "?SetParent@Event@UI@Jet@@AAAXPAVPlugIn@23@@Z");
    auto table = Proc<void**>(module, "??_7Event@UI@Jet@@6B@");
    Check(ctor(&a) == &a && a.table == table && a.parent == &a, "default construction preserves parent bytes");
    set(&a, &c);
    Check(copy(&b, a) == &b && b.parent == &c && b.table == table, "copy parent");
    ctor(&c);
    Check(assign(&c, b) == &c && c.parent == &c && c.table == table, "assign parent");
    set(&a, nullptr);
    Check(!a.parent && b.parent == &c, "independent parent fields");
    Check(LocalVtableLength(module, table) == 24, "24 local event slots");
    auto key = reinterpret_cast<bool(__cdecl*)(Event*, unsigned long)>(b.table[18]);
    auto enabled = reinterpret_cast<bool(__cdecl*)(const Event*)>(b.table[23]);
    Check(!key(&b, 0x001e0001) && enabled(&b), "base key is unhandled but sink is enabled");
}
}  // namespace

int main()
{
    HMODULE retail = LoadLibraryA("InterfaceSystem_7c_orig.dll");
    HMODULE local = LoadLibraryA("InterfaceSystem_7c.dll");
    Check(retail && local && retail != local, "interface modules");
    Run(retail);
    Run(local);
    std::puts("Event: construction, parent, copy, assignment and virtual predicates passed");
}
