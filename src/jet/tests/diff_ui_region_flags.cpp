// Win32: run with the two InterfaceSystem DLLs in the isolated fixture.
#include "../ui/InterfaceSystem_7c/Region.h"
#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {
using namespace Jet;
using UI::Region;
using Relative = Region::Relative;
static_assert(sizeof(Region) == 0xa8 && sizeof(Relative) == 0x18);

void Require(bool ok, const char* what)
{
    if (!ok) {
        std::printf("Region: %s\n", what);
        std::exit(1);
    }
}

struct Api {
    HMODULE dll;

    template<class F>
    F get(const char* name) const
    {
        const auto fn = GetProcAddress(dll, name);
        Require(fn != nullptr, name);
        return reinterpret_cast<F>(fn);
    }

    template<class F>
    F method(const std::string& name, const char* signature) const
    {
        return get<F>(("?" + name + "@Region@UI@Jet@@" + signature).c_str());
    }

    using Query = bool(__cdecl*)(const Region*);
    using Toggle = void(__cdecl*)(Region*, bool);
    using Action = void(__cdecl*)(Region*);
    Query query(const std::string& name) const { return method<Query>("Is" + name, "QBA_NXZ"); }
    Toggle toggle(const std::string& name) const { return method<Toggle>("Set" + name, "QAAX_N@Z"); }
    Action action(const std::string& name) const { return method<Action>(name, "QAAXXZ"); }
};

template<class T>
T& At(Region* r, unsigned offset)
{
    return *reinterpret_cast<T*>(reinterpret_cast<unsigned char*>(r) + offset);
}

struct Results {
    std::vector<unsigned> values;
    std::vector<std::string> strings;

    void text(const PString& s) { strings.emplace_back(s.Text() ? s.Text() : "<null>"); }
    void rect(const Rect& r)
    {
        for (int n : {r.x, r.y, r.w, r.h}) values.push_back(n);
    }
    void relative(const Relative& r)
    {
        rect(r.offsets);
        values.push_back(r.fixed);
        values.push_back(r.active);
    }
};

void Flags(const Api& api, Region* r, Results& out)
{
    auto& flags = At<unsigned>(r, 0x74);
    auto& flags2 = At<unsigned>(r, 0x78);
    const auto initial = flags, initial2 = flags2;
    out.values.insert(out.values.end(), {flags, flags2});
    // Rejecting focus on an already focused region calls Desktop::SetKeyFocus(nullptr).
    struct FocusTarget { void** table; Region* target; unsigned calls; };
    void* slots[22]{};
    slots[21] = reinterpret_cast<void*>(+[](FocusTarget* desktop, Region* target) {
        desktop->target = target;
        ++desktop->calls;
    });
    FocusTarget desktop{slots, r, 0};
    auto setDesktop = api.method<void(__cdecl*)(void*)>("SetDesktop", "SAXPAVDesktop@23@@Z");
    auto previous = api.method<void*(__cdecl*)()>("GetDesktop", "SAPAVDesktop@23@XZ")();
    setDesktop(&desktop);
    // Each setter must preserve unrelated bits in both words, including the reserved ones.
    for (const char* name : {"Redraw", "Sticky", "RepeatLeft", "FastLeft", "RepeatRight", "FastRight",
             "KeyFocus", "Focus", "MoveEvents", "DeltaEvents", "VisibleFlag", "LeftClick", "RightClick",
             "TabStop", "Events", "Selected", "Deleted", "Masked", "SubControl", "Draggable", "Droppable",
             "Dragging", "Editable", "Hilited", "ListNode", "ListNodeOpen", "ListSelected", "Transparent",
             "SubMovable", "SubRemovable", "Drawn", "Busy", "NewsizeLock", "Shadow", "AcceptKeyFocus"}) {
        const auto set = api.toggle(name);
        for (unsigned fill : {0u, ~0u}) {
            flags = flags2 = fill;
            for (bool value : {true, false}) {
                set(r, value);
                out.values.insert(out.values.end(), {flags, flags2});
            }
        }
    }
    setDesktop(previous);
    Require(desktop.calls == 1 && !desktop.target, "release key focus");
    for (const char* name : {"Dirty", "Sticky", "RepeatLeft", "FastLeft", "RepeatRight", "FastRight",
             "KeyFocus", "Focus", "MoveEvents", "DeltaEvents", "Visible", "LeftClick", "RightClick",
             "TabStop", "Events", "Selected", "Deleted", "Masked", "Disabled", "SubControl", "Draggable",
             "Droppable", "Dragging", "Editable", "Hilited", "ListNode", "ListNodeOpen", "ListSelected",
             "SubMovable", "SubRemovable", "Stippled", "Drawn", "Busy", "EditHidden", "NewsizeLock",
             "Shadow", "AcceptKeyFocus", "Canvas"}) {
        const auto get = api.query(name);
        for (unsigned bit = 0; bit < 38; ++bit) {
            flags = bit < 32 ? 1u << bit : 0;
            flags2 = bit < 32 ? 0 : 1u << (bit - 32);
            out.values.push_back(get(r));
        }
    }
    flags = initial;
    flags2 = initial2;
    api.toggle("Dirty")(r, false);
    out.values.push_back(flags);
    api.toggle("Drawn")(r, true);
    api.action("SetDirty")(r);
    out.values.push_back(flags);
    api.toggle("Drawn")(r, false);
    api.action("ForceDirty")(r);
    out.values.push_back(flags);
}

void Offsets(const Api& api, Region* r, Results& out)
{
    auto& rel = At<Relative>(r, 0x7c);
    auto& offsets = api.method<Rect&(__cdecl*)(Region*)>("GetOffsRect", "QAAAAURect@3@XZ")(r);
    Require(&offsets == &rel.offsets, "offset rectangle reference");
    out.relative(rel);
    api.action("SetFixed")(r);
    out.relative(rel);
    api.action("SetRelative")(r);
    out.relative(rel);
    int offset = -137;
    for (const char* axis : {"X", "Y", "W", "H"}) {
        const std::string name = std::string("Relative") + axis;
        const auto fixed = api.query(std::string("Fixed") + axis);
        const auto active = api.query(name);
        api.action(std::string("SetFixed") + axis)(r);
        out.relative(rel);
        api.action("Clear" + name)(r);
        out.values.push_back(fixed(r));
        out.values.push_back(active(r));
        out.relative(rel);
        api.action("Set" + name)(r);
        out.relative(rel);
        api.method<void(__cdecl*)(Region*, bool, int)>("Set" + name, "QAAX_NH@Z")(r, offset < 0, offset);
        out.values.push_back(fixed(r));
        out.values.push_back(active(r));
        out.relative(rel);
        offset += 83;
    }
    rel.active |= 0x81000000;
    rel.fixed |= 0xb0;
    alignas(Relative) unsigned char storage[sizeof(Relative)];
    std::memset(storage, 0xa5, sizeof(storage));
    auto* dest = reinterpret_cast<Relative*>(storage);
    api.get<void(__thiscall*)(Relative*)>("??0Relative@Region@UI@Jet@@QAE@XZ")(dest);
    out.relative(*dest);
    const auto assign = api.get<Relative&(__thiscall*)(Relative*, const Relative&)>(
        "??4Relative@Region@UI@Jet@@QAEAAU0123@ABU0123@@Z");
    Require(&assign(dest, rel) == dest, "Relative assignment result");
    out.relative(*dest);
    api.action("ClearRelative")(r);
    out.relative(rel);
    api.get<void(__thiscall*)(Relative*, const Relative&)>("??0Relative@Region@UI@Jet@@QAE@ABU0123@@Z")(&rel, *dest);
    out.relative(rel);
    rel.active &= ~15u;
    out.values.push_back(api.query("Relative")(r));
    api.action("ClearRelative")(r);
    out.values.push_back(api.query("Relative")(r));
}

void Properties(const Api& api, Region* r, Results& out)
{
    using Read = const PString&(__cdecl*)(Region*);
    using Write = void(__cdecl*)(Region*, const PString&);
    const auto id = api.method<unsigned long(__cdecl*)(const Region*)>("GetId", "QBAKXZ");
    const auto name = api.method<Read>("GetName", "QBAABVPString@3@XZ");
    const auto tip = api.method<Read>("GetToolTip", "QAAABVPString@3@XZ");
    const auto graphics = api.method<Read>("GetDefaultGraphics", "IBAABVPString@3@XZ");
    out.values.push_back(id(r));
    out.text(name(r));
    out.text(tip(r));
    out.text(graphics(r));
    api.method<void(__cdecl*)(const Region*, unsigned long)>("SetId", "QBAXK@Z")(r, 0xf0123456);
    api.method<Write>("SetName", "QAAXABVPString@3@@Z")(r, PString("region-flag-test"));
    api.method<Write>("SetToolTip", "QAAXABVPString@3@@Z")(r, PString("tip text"));
    const auto setGraphics = api.method<Write>("SetDefaultGraphics", "IAAXABVPString@3@@Z");
    setGraphics(r, PString(".texture"));
    out.values.push_back(id(r));
    out.text(name(r));
    out.text(tip(r));
    out.text(graphics(r));
    setGraphics(r, PString());
    out.text(graphics(r));
    const auto isType = api.method<bool(__cdecl*)(Region*, const type_info&)>("IsClassType", "QBA_NABVtype_info@@@Z");
    out.values.push_back(isType(r, typeid(Region)));
    out.values.push_back(isType(r, typeid(Rect)));
    const auto keys = api.method<const void*(__cdecl*)(Region*)>("GetHotKeys", "QBAABVHotKeyList@23@XZ");
    Require(keys(r) == &At<unsigned char>(r, 0x40), "hot key list reference");

    alignas(UI::Image) unsigned char image[sizeof(UI::Image)];
    api.get<void(__thiscall*)(void*, const PString&)>("??0Image@UI@Jet@@QAE@ABVPString@2@@Z")(image, PString("test-mask"));
    api.method<void(__cdecl*)(Region*, void*)>("SetMask", "QAAXAAVImage@23@@Z")(r, image);
    api.get<void(__thiscall*)(void*)>("??1Image@UI@Jet@@QAE@XZ")(image);
    out.values.push_back(api.query("Masked")(r));
    out.text(api.get<const PString&(__cdecl*)(void*)>("?GetName@Image@UI@Jet@@QBAABVPString@3@XZ")(&At<UI::Image>(r, 0x50)));
}

Results Exercise(const char* path)
{
    Api api{LoadLibraryA(path)};
    Require(api.dll != nullptr, path);
    Results out;
    alignas(Region) unsigned char storage[4][sizeof(Region)]{};
    Region* regions[4];
    const auto construct = api.get<Region*(__thiscall*)(void*, int)>("??0Region@UI@Jet@@QAE@XZ");
    for (unsigned i = 0; i < 4; ++i) regions[i] = construct(storage[i], 1); // construct virtual base
    Region* root = regions[0];
    Region* r = regions[1];
    *static_cast<Rect*>(root) = {19, -11, 307, 193};
    *static_cast<Rect*>(r) = {-13, 37, 89, 61};
    Flags(api, r, out);
    Properties(api, r, out);

    // Pass an explicit tree: the other overload requires a running desktop.
    struct Tree { Region* first; Region* last; unsigned count; } tree{root, root, 1};
    using Link = void(__cdecl*)(Region*, Region*, Tree*);
    const char* sig = "QAAXPAV123@PAV?$DLTree@VRegion@UI@Jet@@@3@@Z";
    const auto add = api.method<Link>("Add", sig);
    const auto del = api.method<Link>("Del", sig);
    for (int i = 1; i < 4; ++i) add(root, regions[i], &tree);
    const auto link = [&](const char* name, Region* from, Region* expected) {
        Require(api.method<Region*(__cdecl*)(Region*)>(name, "QBAPAV123@XZ")(from) == expected, name);
    };
    link("FirstChild", root, r);
    link("Child", root, r);
    link("LastChild", root, regions[3]);
    link("Parent", r, root);
    link("GetParent", r, root);
    link("Walk", root, r);
    link("Next", r, regions[2]);
    link("Prev", regions[2], r);
    api.toggle("Deleted")(r, true);
    api.toggle("Deleted")(regions[2], true);
    link("FirstNonDeletedChild", root, regions[3]);
    link("NextNonDeleted", r, regions[3]);
    link("NextNonDeleted", regions[3], nullptr);
    api.action("ResetAnchor")(r);
    out.rect(At<Rect>(r, 0x60));
    using Pos = Point*(__cdecl*)(const Region*, Point*);
    const auto direct = api.method<Pos>("GetPosOffs", "UBA?AUPoint@3@XZ");
    const auto slot = reinterpret_cast<Pos>(At<void**>(r, 0)[47]);
    for (auto call : {direct, slot}) {
        Point point{-1, -2};
        Require(call(r, &point) == &point, "GetPosOffs hidden result");
        out.values.push_back(point.x);
        out.values.push_back(point.y);
    }
    Rect absolute{};
    api.method<Rect*(__cdecl*)(Region*, Rect*)>("GetAbsRect", "QBA?BURect@3@XZ")(r, &absolute);
    out.rect(absolute);
    Offsets(api, r, out);
    for (int i = 3; i > 0; --i) del(root, regions[i], &tree);
    const auto destroy = api.get<void(__thiscall*)(Region*)>("??_DRegion@UI@Jet@@QAEXXZ");
    for (auto* region : regions) destroy(region);
    FreeLibrary(api.dll);
    return out;
}
} // namespace

int main()
{
    const auto expected = Exercise(".\\InterfaceSystem_7c_orig.dll");
    const auto actual = Exercise(".\\InterfaceSystem_7c.dll");
    Require(expected.strings == actual.strings, "name, tooltip, graphics or mask mismatch");
    Require(expected.values.size() == actual.values.size(), "result count mismatch");
    for (size_t i = 0; i < expected.values.size(); ++i) {
        if (expected.values[i] != actual.values[i]) {
            std::printf("Region value %zu: retail %#x, rebuilt %#x\n", i, expected.values[i], actual.values[i]);
            return 1;
        }
    }
    std::printf("Region: %zu values, %zu strings match\n", expected.values.size(), expected.strings.size());
}
