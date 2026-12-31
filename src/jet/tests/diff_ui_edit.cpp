#include "LocalVtable.h"
#include <jet/InputSystem.h>
#include <cstdio>
#include <cstdlib>

namespace {
using Jet::PString;

void Check(bool ok, const char* step)
{
    if (!ok) {
        std::fprintf(stderr, "EditBox: %s\n", step);
        std::exit(1);
    }
}

template<class T> T Get(HMODULE dll, const char* name)
{
    auto proc = GetProcAddress(dll, name);
    Check(proc != nullptr, name);
    return reinterpret_cast<T>(proc);
}

struct Box {
    // Retail factory 10027732 allocates 0x160 and passes the most-derived flag.
    alignas(8) unsigned char storage[0x160]{};
    void** table() { return *reinterpret_cast<void***>(storage); }

    template<class R, class... Args> R call(unsigned slot, Args... args)
    {
        return reinterpret_cast<R(__cdecl*)(void*, Args...)>(table()[slot])(storage, args...);
    }

    PString text(unsigned slot = 81)
    {
        // Win32 __cdecl member sret follows this (1001D611, 1001EB11).
        PString result;
        Check(call<PString*>(slot, &result) == &result, "string return buffer");
        return result;
    }
    void set(const PString& value) { call<void, const PString&>(86, value); }
    bool type(unsigned short ch) { return call<bool>(15, Jet::CharEvent{0, ch}); }
    bool key(unsigned code, unsigned flags = 0x80) { return call<bool>(14, Jet::KeyboardEvent{code << 16 | flags}); }
};

struct Results {
    PString formatted, typed, edited, committed;
    bool trueValue, oneValue;
};

Results Run(HMODULE dll)
{
    // Desktop has no exported constructor. SetEdit bypasses the graphical focus path;
    // ResetEvent (1001216E) and LostKeyFocus (1001C138) need only an empty timer list.
    alignas(4) unsigned char desktop[0x84]{};
    auto bind = Get<void(__cdecl*)(void*)>(dll, "?SetDesktop@Region@UI@Jet@@SAXPAVDesktop@23@@Z");
    void* previous = Get<void*(__cdecl*)()>(dll, "?GetDesktop@Region@UI@Jet@@SAPAVDesktop@23@XZ")();
    bind(desktop);
    Box box;
    void* self = box.storage;
    Get<void*(__thiscall*)(void*, int)>(dll, "??0EditBox@UI@Jet@@QAE@XZ")(self, 1);
    Check(LocalVtableLength(dll, box.table()) == 113, "primary slot count");
    const char* icons[] = {"?SetIcon@EditBox@UI@Jet@@UAA_NAAVResourceDatabase@3@ABVPString@3@@Z",
                           "?SetIcon@EditBox@UI@Jet@@UAA_NHABVPString@3@@Z",
                           "?SetIcon@EditBox@UI@Jet@@UAA_NABVPString@3@@Z"};
    for (unsigned i = 0; i < 3; ++i)
        Check(box.table()[97 + i] == Get<void*>(dll, icons[i]), icons[i]);
    Check(box.call<bool>(24), "initialization");
    using Query = bool(__cdecl*)(const void*);
    using Toggle = void(__cdecl*)(void*, bool);
    auto edit = Get<Toggle>(dll, "?SetEdit@EditBox@UI@Jet@@QAAX_N@Z");
    auto editing = Get<Query>(dll, "?IsEdit@EditBox@UI@Jet@@QBA_NXZ");
    auto visible = Get<Query>(dll, "?IsCursorVisible@EditBox@UI@Jet@@IBA_NXZ");
    auto readOnly = Get<Query>(dll, "?IsReadOnly@EditBox@UI@Jet@@QBA_NXZ");
    auto setReadOnly = Get<Toggle>(dll, "?SetReadOnly@EditBox@UI@Jet@@QAAX_N@Z");
    auto multiline = Get<Query>(dll, "?IsMultiline@EditBox@UI@Jet@@QBA_NXZ");
    auto wrap = Get<Query>(dll, "?IsWordWrap@EditBox@UI@Jet@@QBA_NXZ");
    auto setWrap = Get<Toggle>(dll, "?SetWordWrap@EditBox@UI@Jet@@QAAX_N@Z");
    auto setMulti = Get<Toggle>(dll, "?SetMultiline@EditBox@UI@Jet@@QAAX_N@Z");
    auto division = Get<Query>(dll, "?IsWordDivision@EditBox@UI@Jet@@QBA_NXZ");
    auto setDivision = Get<Toggle>(dll, "?SetWordDivision@EditBox@UI@Jet@@QAAX_N@Z");
    auto limit = Get<void(__thiscall*)(void*, int)>(dll, "?SetMaxLength@EditBox@UI@Jet@@QAEXH@Z");
    auto filter = Get<void(__cdecl*)(void*, const PString&)>(dll, "?SetKeyLookupTable@EditBox@UI@Jet@@QAAXABVPString@3@@Z");
    Check(!editing(self) && !readOnly(self) && !multiline(self) && !wrap(self) && !division(self), "initial flags");
    Check(!box.text().Length() && !box.type('a') && !box.key(0x61) && box.call<bool>(31), "inactive input");
    setDivision(self, true);
    setWrap(self, true);
    Check(multiline(self) && wrap(self) && division(self), "wrap enables multiline");
    setWrap(self, false);
    Check(multiline(self) && !wrap(self), "unwrapping preserves multiline");
    setWrap(self, true);
    setMulti(self, false);
    Check(!multiline(self) && !wrap(self) && division(self), "single line cancels wrap only");
    setDivision(self, false);

    Results result{};
    box.call<void>(84, -312);
    Check(box.text() == PString("-312") && box.call<int>(79) == -312, "signed integer");
    box.call<void>(85, 12.25f);
    result.formatted = box.text();
    Check(box.call<float>(80) == 12.25f && box.call<int>(79) == 12, "float and integer parsing");
    box.set(PString("true"));
    result.trueValue = box.call<bool>(78);
    box.set(PString("1"));
    result.oneValue = box.call<bool>(78);
    setReadOnly(self, true);
    box.set(PString("ab"));
    Check(readOnly(self) && !box.type('!') && box.text() == PString("ab"), "read-only programmatic text");
    edit(self, true);
    Check(editing(self) && readOnly(self) && box.type('x') && box.text() == PString("xab"), "explicit edit while read-only");
    setReadOnly(self, false);
    Check(!readOnly(self) && editing(self) && visible(self), "typing shows caret");
    Check(!box.call<bool>(31) && !visible(self) && !box.key(0x61, 0), "blink and key release");
    Check(box.key(0x62) && visible(self) && box.type('y') && box.text() == PString("xayb"), "right and insert");
    Check(box.key(0x61) && box.key(0x67) && box.text() == PString("xab"), "left and delete");
    Check(box.key(0x0f) && box.text() == PString("xb"), "backspace");
    Check(box.key(0x5e) && !box.call<bool>(103) && box.type('h') && box.text() == PString("hxb"), "home boundary");
    Check(box.key(0x63) && !box.call<bool>(104) && box.type('e') && box.text() == PString("hxbe"), "end boundary");
    Check(box.key(0x61) && box.key(0x67, 0x82) && box.text() == PString("hxb"), "erase suffix");
    Check(box.key(0x61) && box.key(0x0f, 0x82) && box.text() == PString("b"), "erase prefix");

    filter(self, PString("bc"));
    limit(self, 2);
    Check(!box.type('a') && box.type(0x7f) && box.text() == PString("b"), "filter and DEL");
    Check(box.type('c') && box.type('b') && !box.call<bool>(107, unsigned('b')) && box.text() == PString("cb"),
          "limit consumes input without inserting");
    box.set(PString("longer"));
    Check(box.text() == PString("longer"), "limit does not truncate programmatic value");
    filter(self, PString());
    limit(self, 32);
    box.key(0x63);
    box.set(PString("A"));
    Check(!box.call<bool>(104) && box.type(0x0416) && box.type(0x044f), "shorter value clamps caret; Cyrillic input");
    result.typed = box.text();
    Check(result.typed.Length() > 1 && box.text(100) == result.typed, "active display value");
    Check(box.key(0x61) && box.key(0x0f), "edit Cyrillic");
    result.edited = box.text();
    Check(result.edited != result.typed && box.call<bool>(13) && !editing(self) && !box.type('!'), "focus loss");
    result.committed = box.text();
    Check(box.text(100) == result.committed, "inactive display value");
    const PString owned("edit-box-owned-after-destruction");
    int refs = owned.node->refs;
    box.set(owned);
    PString copy = box.text();
    Check(copy == owned && owned.node->refs == refs + 2, "value and returned copy own references");
    Get<void(__thiscall*)(void*)>(dll, "??_DEditBox@UI@Jet@@QAEXXZ")(self);
    bind(previous);
    Check(copy == owned && owned.node->refs == refs + 1, "destructor releases only the control's reference");
    return result;
}
} // namespace

int main()
{
    auto retail = LoadLibraryA("InterfaceSystem_7c_orig.dll");
    auto local = LoadLibraryA("InterfaceSystem_7c.dll");
    Check(retail && local && retail != local, "load both UI modules");
    auto expected = Run(retail);
    auto actual = Run(local);
    Check(actual.formatted == expected.formatted, "float formatting differs");
    Check(actual.trueValue == expected.trueValue && actual.oneValue == expected.oneValue, "boolean parsing differs");
    Check(actual.typed == expected.typed && actual.edited == expected.edited && actual.committed == expected.committed,
          "Cyrillic typing, deletion or commit differs");
    std::puts("EditBox: values, input, caret, wrapping and string ownership passed");
}
