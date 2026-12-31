// Win32: compare stdout from isolated runs with each InterfaceSystem_7c.dll under its normal name.
// Composite controls create their children through the process-wide plugins.ini registry.
#include "LocalVtable.h"
#include "UiRenderFixture.h"
#include "../ui/InterfaceSystem_7c/Dialog.h"
#include <jet/InputSystem.h>
#include <jet/Resource.h>
#include <initializer_list>

namespace {
using namespace Jet;
HMODULE dll;

void Require(bool ok, const char* what)
{
    if (!ok) {
        std::fprintf(stderr, "UI scroll: %s\n", what);
        std::exit(1);
    }
}

template<class R, class... A>
auto Proc(const char* name)
{
    auto proc = GetProcAddress(dll, name);
    Require(proc != nullptr, name);
    return reinterpret_cast<R(__cdecl*)(A...)>(proc);
}

void* Create(void* desktop, void* parent, const char* type)
{
    auto create = Proc<void*, void*, const PString&>("?CreateControl@Desktop@UI@Jet@@QAAPAVRegion@23@ABVPString@3@@Z");
    void* control = create(desktop, PString(type));
    // CreateInstance can substitute a different control when the requested plugin is missing.
    char table[80];
    std::snprintf(table, sizeof(table), "??_7%s@UI@Jet@@6BRegion@12@@", type);
    Require(control && *static_cast<void**>(control) == reinterpret_cast<void*>(GetProcAddress(dll, table)), type);
    if (parent) VCall<void>(parent, 0xc8, control); // AddControl
    else VCall<void>(desktop, 0x74, control);       // AddDialog; Done releases the whole tree
    return control;
}

void Resize(void* control, Size size)
{
    VCall<void>(control, 0x9c, &size); // ResizeTo dispatches Newsize on size changes
}

void* First(void* control)
{
    static auto first = Proc<void*, void*>("?FirstChild@Region@UI@Jet@@QBAPAV123@XZ");
    return first(control);
}

void* Next(void* control)
{
    static auto next = Proc<void*, void*>("?Next@Region@UI@Jet@@QBAPAV123@XZ");
    return next(control);
}

void Geometry(void* control)
{
    static auto pos = Proc<void, void*, int&, int&>("?GetPos@Region@UI@Jet@@QBAXAAH0@Z");
    static auto size = Proc<void, void*, int&, int&>("?GetSize@Region@UI@Jet@@QBAXAAH0@Z");
    static auto visible = Proc<bool, void*>("?IsVisible@Region@UI@Jet@@QBA_NXZ");
    Rect r{};
    pos(control, r.x, r.y);
    size(control, r.w, r.h);
    std::printf(" [%d,%d %dx%d v%d]", r.x, r.y, r.w, r.h, visible(control));
}

void Children(void* control)
{
    for (void* child = First(control); child; child = Next(child)) Geometry(child);
    std::puts("");
}

void* List(void* scroller)
{
    static auto list = Proc<void*, void*>("?GetListView@Scroller@UI@Jet@@QBAPAVListView@23@XZ");
    void* view = list(scroller);
    Require(view != nullptr, "scroller list view");
    return view;
}

void Selection(void* scroller)
{
    static auto count = Proc<int, void*>("?GetCount@Scroller@UI@Jet@@QBAHXZ");
    static auto selected = Proc<int, void*>("?GetSelectedCount@Scroller@UI@Jet@@QBAHXZ");
    static auto name = Proc<const PString&, void*>("?GetName@Region@UI@Jet@@QBAABVPString@3@XZ");
    auto item = VCall<void*>(scroller, 0x18c); // GetSelected
    PString value;
    VCall<void>(scroller, 0x144, &value); // GetValueString, hidden result follows this
    std::printf(" items=%d selected=%d:%s value=%d:%s\n", count(scroller), selected(scroller),
                item && name(item).Text() ? name(item).Text() : "-", VCall<int>(scroller, 0x13c),
                value.Text() ? value.Text() : "-");
}

void Scroll(void* control)
{
    const auto add = Proc<void*, void*, const PString&>("?AddItem@Scroller@UI@Jet@@QAAPAVGControl@23@ABVPString@3@@Z");
    const auto select = Proc<void, void*, void*>("?SelectItem@Scroller@UI@Jet@@QAAXPAVGControl@23@@Z");
    const auto position = Proc<void, void*, const Point&>("?SetViewPos@Scroller@UI@Jet@@QAAXABUPoint@3@@Z");
    const auto lock = Proc<void, void*, bool>("?SetLockedView@Scroller@UI@Jet@@QAAX_N@Z");
    const auto page = Proc<void, void*>("?PageDown@Scroller@UI@Jet@@QAAXXZ");
    const auto getPos = Proc<Point*, void*, Point*>("?GetViewPos@Scroller@UI@Jet@@QBA?AUPoint@3@XZ");
    const auto getSize = Proc<Size*, void*, Size*>("?GetViewSize@Scroller@UI@Jet@@QBA?AUSize@3@XZ");
    const auto getRect = Proc<Rect*, void*, Rect*>("?GetViewRect@Scroller@UI@Jet@@QAA?BURect@3@XZ");
    auto view = [&] {
        Point p{};
        Size size{};
        Rect r{};
        getPos(control, &p);
        getSize(control, &size);
        getRect(control, &r);
        std::printf("scroll %d,%d/%dx%d clip=%d,%d %dx%d", p.x, p.y, size.w, size.h, r.x, r.y, r.w, r.h);
        Children(control);
    };
    Resize(control, {125, 73});
    view();
    auto list = List(control);
    auto a = add(control, PString("Amber"));
    auto b = add(control, PString("Blue"));
    auto c = add(control, PString("Copper"));
    Require(a && b && c, "scroll rows");
    VCall<void>(b, 0x8c, 0, 27);
    VCall<void>(c, 0x8c, 81, 69);
    const Size extent{357, 285};
    VCall<void>(list, 0x180, &extent); // ListView::SetViewSize
    position(control, {-3, -9});
    view();
    for (unsigned offset : {0x180, 0x188, 0x184, 0x17c}) { // line down, right, left, up
        VCall<void>(control, offset);
        view();
    }
    position(control, {12, 16});
    lock(control, true);
    page(control);
    view();
    lock(control, false);
    page(control);
    view();
    Proc<void, void*>("?PageUp@Scroller@UI@Jet@@QAAXXZ")(control);
    view();
    select(control, b);
    Require(VCall<void*>(control, 0x18c) == b, "select second row");
    Selection(control);
    VCall<void>(control, 0x150, 2); // SetValueInt
    Selection(control);
    Proc<void, void*>("?ClearSelected@Scroller@UI@Jet@@QAAXXZ")(control);
    Selection(control);
    Proc<void, void*, void*>("?DeleteItem@Scroller@UI@Jet@@QAAXPAVGControl@23@@Z")(control, a);
    Selection(control);
    Proc<void, void*>("?DeleteAll@Scroller@UI@Jet@@QAAXXZ")(control);
    Selection(control);
    view();
}

void Tree(void* dialog)
{
    // TreeView has no registered factory. Construct the root, then follow Desktop::CreateControl.
    using Construct = void*(__thiscall*)(void*, bool, int);
    auto construct = reinterpret_cast<Construct>(GetProcAddress(dll, "??0TreeView@UI@Jet@@QAE@_N@Z"));
    Require(construct != nullptr, "TreeView constructor");
    auto root = construct(Alloc::New(0x144), true, 1); // Win32 CreateNode allocation, root and most-derived flags
    auto table = GetProcAddress(dll, "??_7TreeView@UI@Jet@@6BRegion@12@@");
    Require(root && *static_cast<void**>(root) == reinterpret_cast<void*>(table), "TreeView");
    VCall<void>(root, 0xa8); // SetDefaults creates the tree parts through the registry
    VCall<void>(root, 0xac); // SetNewDefaults
    VCall<void>(root, 0x6c); // InitMissingGraphics
    Require(VCall<bool>(root, 0x64), "TreeView InitAll");
    VCall<void>(root, 0x80); // Newsize
    VCall<void>(root, 0x108); // SetAutoSize
    VCall<void>(dialog, 0xc8, root);

    auto create = Proc<void*>("?CreateNode@TreeView@UI@Jet@@SAPAV123@XZ");
    auto add = Proc<void, void*, void*>("?AddChild@TreeView@UI@Jet@@QAAXPAV123@@Z");
    auto text = Proc<void, void*, const char*>("?SetText@TreeView@UI@Jet@@QAAXPBD@Z");
    auto cluster = Proc<void*, void*>("?GetMainCluster@TreeView@UI@Jet@@QAAPAVCluster@23@XZ");
    auto row = Proc<void*, void*>("?GetNodeRow@TreeView@UI@Jet@@QAAPAVRow@23@XZ");
    auto getRoot = Proc<void*, void*>("?GetRootNode@TreeView@UI@Jet@@QAAPAV123@XZ");
    auto last = Proc<bool, void*>("?IsLastTreeNode@TreeView@UI@Jet@@QAA_NXZ");
    auto collapsed = Proc<bool, void*>("?IsCollapsed@TreeView@UI@Jet@@QAA_NXZ");
    auto expanded = Proc<bool, void*>("?IsExpanded@TreeView@UI@Jet@@QAA_NXZ");
    auto collapse = Proc<void, void*>("?Collapse@TreeView@UI@Jet@@QAAXXZ");
    auto expand = Proc<void, void*, bool>("?Expand@TreeView@UI@Jet@@QAAX_N@Z");
    Require(cluster(root) && row(root), "tree root parts");
    Resize(root, {174, 85});
    auto append = [&](void* parent, const char* label) {
        auto node = create();
        Require(node && cluster(node) && row(node), label);
        text(node, label);
        add(parent, node);
        Require(getRoot(node) == root, "tree ancestor");
        return node;
    };
    auto branch = append(root, "Branch");
    auto leaf = append(branch, "Leaf");
    append(root, "Sibling");
    auto snapshot = [&] {
        VCall<void>(root, 0x80); // Newsize updates icon state and lays out visible nodes
        std::printf("tree");
        for (void* node : {root, branch, leaf}) {
            std::printf(" c%d/e%d/last%d", collapsed(node), expanded(node), last(node));
            Geometry(node);
            Geometry(row(node));
        }
        Children(cluster(root));
    };
    snapshot();
    collapse(branch);
    snapshot();
    collapse(root);
    snapshot();
    expand(branch, false);
    snapshot();
    collapse(branch);
    expand(leaf, true);
    snapshot();
    Proc<void, void*, void*, bool>("?RemoveChild@TreeView@UI@Jet@@QAAXPAV123@_N@Z")(branch, leaf, false);
    std::printf("after leaf removal c%d/e%d", collapsed(branch), expanded(branch));
    Children(cluster(branch));
}

void Tab(void* tab)
{
    auto sheet = Proc<void*, void*>("?GetTabSheet@Tab@UI@Jet@@QBAPAVScroller@23@XZ")(tab);
    Require(sheet && List(sheet), "tab sheet");
    auto caption = Proc<PString*, void*, PString*>("?GetCaption@Tab@UI@Jet@@QBA?AVPString@3@XZ");
    auto size = Proc<Size*, void*, Size*>("?GetTabButtonSize@Tab@UI@Jet@@QBA?BUSize@3@XZ");
    auto visible = Proc<bool, void*>("?IsTabVisible@Tab@UI@Jet@@QBA_NXZ");
    auto snapshot = [&] {
        Size button{};
        size(tab, &button);
        PString label;
        caption(tab, &label);
        std::printf("tab %s %dx%d on=%d visible=%d", label.Text() ? label.Text() : "-", button.w, button.h,
                    VCall<bool>(tab, 0x174), visible(tab));
        Children(tab);
    };
    Resize(tab, {206, 120});
    Proc<void, void*, const PString&>("?SetCaption@Tab@UI@Jet@@QAAXABVPString@3@@Z")(tab, PString("Timetable"));
    Proc<void, void*, const Point&>("?SetTabButtonPos@Tab@UI@Jet@@QAAXABUPoint@3@@Z")(tab, {17, 3});
    VCall<void>(tab, 0x160); // Select
    snapshot();
    auto height = Proc<void, void*, unsigned>("?SetTabHeight@Tab@UI@Jet@@QAAXI@Z");
    for (unsigned h : {33, 160, 4}) {
        height(tab, h);
        snapshot();
    }
    VCall<void>(tab, 0x16c); // Unselect
    snapshot();
    Proc<void, void*, bool>("?SetTabVisible@Tab@UI@Jet@@QAAX_N@Z")(tab, true);
    Resize(tab, {181, 91});
    snapshot();
}

void Split(void* split)
{
    auto orientation = Proc<bool, void*, int>("?SetOrientation@SplitWin@UI@Jet@@QAA_NW4Orientation@123@@Z");
    auto width = Proc<bool, void*, int>("?SetSplitBarWidth@SplitWin@UI@Jet@@QAA_NH@Z");
    auto minimum = Proc<void, void*, int>("?SetMinViewHeight@SplitWin@UI@Jet@@QAAXH@Z");
    auto ratio = Proc<bool, void*, float>("?SetSplitRatio@SplitWin@UI@Jet@@QAA_NM@Z");
    auto getMode = Proc<int, void*>("?GetOrientation@SplitWin@UI@Jet@@QBA?AW4Orientation@123@XZ");
    auto getWidth = Proc<int, void*>("?GetSplitBarWidth@SplitWin@UI@Jet@@QBAHXZ");
    auto getMin = Proc<int, void*>("?GetMinViewHeight@SplitWin@UI@Jet@@QBAHXZ");
    auto getRatio = Proc<float, void*>("?GetSplitRatio@SplitWin@UI@Jet@@QBAMXZ");
    auto snapshot = [&] {
        std::printf("split %d bar=%d min=%d ratio=%a", getMode(split), getWidth(split), getMin(split), getRatio(split));
        Children(split);
    };
    void* path[] = {nullptr, First(split)};
    Require(path[1] && Next(path[1]) && Next(Next(path[1])), "split panes");
    Resize(split, {239, 157});
    for (int mode : {0, 1}) {
        Require(orientation(split, mode) && width(split, -2), "split orientation and width");
        minimum(split, -4);
        snapshot();
        Require(width(split, 9), "split bar");
        minimum(split, 17);
        for (float r : {-0.25f, 1.5f, 0.375f}) {
            Require(ratio(split, r), "split ratio");
            snapshot();
        }
        const Point start{}, delta{23, -11};
        Require(VCall<bool>(split, 0x10, path + 1, &start), "split press");
        Require(VCall<bool>(split, 0x24, path + 1, &delta), "split drag");
        Require(VCall<bool>(split, 0x14, path + 1, &delta, true), "split release");
        snapshot();
    }
    Resize(split, {83, 109});
    snapshot();
}

void DropDown(void* control)
{
    auto scroller = Proc<void*, void*>("?GetScroller@DropDown@UI@Jet@@QAAPAVScroller@23@XZ")(control);
    Require(scroller != nullptr, "drop-down scroller");
    auto add = Proc<void, void*, const PString&>("?AddItem@DropDown@UI@Jet@@QAAXABVPString@3@@Z");
    auto parent = Proc<void*, void*>("?GetParent@Region@UI@Jet@@QBAPAV123@XZ");
    auto snapshot = [&] {
        PString value;
        VCall<void>(control, 0x144, &value);
        std::printf("drop %s attached=%d", value.Text() ? value.Text() : "-", parent(scroller) == control);
        Geometry(scroller);
        Selection(scroller);
    };
    Resize(control, {39, 28});
    Children(control);
    Resize(control, {169, 23});
    Children(control);
    const PString initial("Manual");
    VCall<void>(control, 0x158, &initial);
    Proc<void, void*>("?PopDown@DropDown@UI@Jet@@QAAXXZ")(control);
    snapshot();
    for (auto label : {"Local", "Express", "Freight"}) add(control, PString(label));
    auto first = First(List(scroller));
    Require(first && Next(first), "drop-down choices");
    const Size extent{162, 85};
    VCall<void>(List(scroller), 0x180, &extent);
    Require(VCall<bool>(control, 0x38, KeyboardEvent{0x640081}), "open drop-down");
    snapshot();
    Proc<void, void*, void*>("?SelectItem@Scroller@UI@Jet@@QAAXPAVGControl@23@@Z")(scroller, Next(first));
    snapshot();
    Require(VCall<bool>(control, 0x38, KeyboardEvent{0x5f0081}), "close drop-down");
    snapshot();
    Proc<void, void*, void*>("?DeleteItem@DropDown@UI@Jet@@QAAXPAVGControl@23@@Z")(control, first);
    snapshot();
    Proc<void, void*>("?DeleteAll@DropDown@UI@Jet@@QAAXXZ")(control);
    snapshot();
}
} // namespace

int main()
{
    using namespace Jet;
    PluginCollection keep(UId(0));
    UiRenderFixture render;
    ResourceSystem resources;
    resources.Init(render.os.GetOptions());
    dll = LoadLibraryA("InterfaceSystem_7c.dll");
    Require(dll != nullptr, "InterfaceSystem_7c.dll");
    struct Registry : PluginBase { using PluginBase::LookupPluginType; };
    PluginType* factory = nullptr;
    Require(!Registry::LookupPluginType(&factory, UId("290B8A20-EAFB-11d4-9AD8-0001025364B8")).code && factory,
            "InterfaceSystem factory");
    auto desktop = VCall<void*>(factory, 0x0c);
    factory->ReleaseReference();
    Require(desktop && VtableOwner(*static_cast<void**>(desktop), dll), "desktop owner");
    // Slot 5 takes a one-word AutoReference<InputUIExtension> by value. No input driver is needed.
    Require(VCall<bool>(desktop, 0x14, &render.os, render.kernel, nullptr), "desktop init");
    auto dialog = Create(desktop, nullptr, "Dialog");
    // DropDown restores keyboard focus to its edit, which resolves Edit.cursor relative to the dialog resource.
    auto db = Proc<const ResourceDatabase*, void*>("?GetResourceDatabase@Region@UI@Jet@@QBAPBVResourceDatabase@3@XZ")(dialog);
    using CreateResource = const Resource*(__cdecl*)(const ResourceDatabase*, const PString&, const PString&, bool);
    auto create = reinterpret_cast<CreateResource>(GetProcAddress(GetModuleHandleA("KernelResource_7c.dll"),
        "?CreateResource@ResourceDatabase@Jet@@ABAPBVResource@2@ABVPString@2@0_N@Z"));
    const PString key("scroll.dialog");
    Require(db && create && create(db, key, key, true), "dialog resource");
    auto& instance = static_cast<UI::Dialog*>(dialog)->resource;
    instance.Init(db, key, false);
    Require(bool(instance), "dialog instance");
    Resize(dialog, {640, 480});
    Scroll(Create(desktop, dialog, "Scroller"));
    Tree(dialog);
    Tab(Create(desktop, dialog, "Tab"));
    Split(Create(desktop, dialog, "SplitWin"));
    DropDown(Create(desktop, dialog, "DropDown"));
    VCall<void>(desktop, 0x30); // Done
    auto plugin = reinterpret_cast<PluginInstance*>(static_cast<char*>(desktop) + 4);
    Require(plugin->ReleaseReference(), "desktop release");
}
