// Win32: run in the isolated fixture. The explicit-tree overloads do not need a Desktop.
#include <jet/KernelStandard.h>
#include <jet/Math.h>
#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>

namespace {
using Jet::Console;
using Jet::Point;
using Jet::PString;
using Jet::Rect;

// Storage for the complete retail objects, including the virtual base at +0xa0.
struct Region {
    void** table;
    Rect rect;
    unsigned count;
    unsigned char rest[0xa0 - 0x18];
    void** pluginTable;
    int refs;
};
struct Tree { Region *first, *last; unsigned count; };
static_assert(sizeof(Region) == 0xa8 && sizeof(Tree) == 0xc);

const char* scenario;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "%s:%d: %s\n", scenario, __LINE__, #x); std::exit(1); } } while (0)

template<class F> F Get(HMODULE dll, const char* name)
{
    auto proc = GetProcAddress(dll, name);
    if (!proc) {
        std::fprintf(stderr, "%s: missing %s\n", scenario, name);
        std::exit(2);
    }
    return reinterpret_cast<F>(proc);
}

void Run(HMODULE dll, Console& output)
{
    using Change = void(__cdecl*)(Region*, Region*, Tree*);
    using Link = Region*(__cdecl*)(const Region*);
    using Flag = void(__cdecl*)(Region*, bool);
    using Text = void(__cdecl*)(Region*, const PString&);
    auto ctor = Get<Region*(__thiscall*)(Region*, int)>(dll, "??0Region@UI@Jet@@QAE@XZ");
    auto destroy = Get<void(__thiscall*)(Region*)>(dll, "??_DRegion@UI@Jet@@QAEXXZ");
    auto table = Get<void**>(dll, "??_7Region@UI@Jet@@6B012@@");
    auto pluginTable = Get<void**>(dll, "??_7Region@UI@Jet@@6BPluginInstance@2@@");
    auto add = Get<Change>(dll, "?Add@Region@UI@Jet@@QAAXPAV123@PAV?$DLTree@VRegion@UI@Jet@@@3@@Z");
    auto push = Get<Change>(dll, "?Push@Region@UI@Jet@@QAAXPAV123@PAV?$DLTree@VRegion@UI@Jet@@@3@@Z");
    auto insert = Get<Change>(dll, "?AddExisting@Region@UI@Jet@@QAAXPAV123@PAV?$DLTree@VRegion@UI@Jet@@@3@@Z");
    auto del = Get<Change>(dll, "?Del@Region@UI@Jet@@QAAXPAV123@PAV?$DLTree@VRegion@UI@Jet@@@3@@Z");
    auto id = Get<unsigned long(__cdecl*)(const Region*)>(dll, "?GetId@Region@UI@Jet@@QBAKXZ");
    auto setId = Get<void(__cdecl*)(const Region*, unsigned long)>(dll, "?SetId@Region@UI@Jet@@QBAXK@Z");
    auto unique = Get<unsigned long(__cdecl*)(Region*)>(dll, "?GetUniqueId@Region@UI@Jet@@QAAKXZ");
    auto renumber = Get<void(__cdecl*)(const Region*)>(dll, "?ReassignChildIds@Region@UI@Jet@@QBAXXZ");
    auto first = Get<Link>(dll, "?FirstChild@Region@UI@Jet@@QBAPAV123@XZ");
    auto last = Get<Link>(dll, "?LastChild@Region@UI@Jet@@QBAPAV123@XZ");
    auto parent = Get<Link>(dll, "?Parent@Region@UI@Jet@@QBAPAV123@XZ");
    auto next = Get<Link>(dll, "?Next@Region@UI@Jet@@QBAPAV123@XZ");
    auto prev = Get<Link>(dll, "?Prev@Region@UI@Jet@@QBAPAV123@XZ");
    auto walk = Get<Link>(dll, "?Walk@Region@UI@Jet@@QBAPAV123@XZ");
    auto forward = Get<Link>(dll, "?WalkNext@Region@UI@Jet@@QBAPAV123@XZ");
    auto backward = Get<Link>(dll, "?WalkPrev@Region@UI@Jet@@QBAPAV123@XZ");
    auto firstLive = Get<Link>(dll, "?FirstNonDeletedChild@Region@UI@Jet@@QBAPAV123@XZ");
    auto nextLive = Get<Link>(dll, "?NextNonDeleted@Region@UI@Jet@@QBAPAV123@XZ");
    auto deleted = Get<Flag>(dll, "?SetDeleted@Region@UI@Jet@@QAAX_N@Z");
    auto name = Get<Text>(dll, "?SetName@Region@UI@Jet@@QAAXABVPString@3@@Z");
    auto byId = Get<Region*(__cdecl*)(Region*, unsigned long)>(dll, "?FindChild@Region@UI@Jet@@QAAPAV123@K@Z");
    auto byName = Get<Region*(__cdecl*)(Region*, const PString&, bool)>(dll,
        "?FindChild@Region@UI@Jet@@QAAPAV123@ABVPString@3@_N@Z");
    auto childOf = Get<bool(__cdecl*)(const Region*, Region*)>(dll, "?IsChildOf@Region@UI@Jet@@QBA_NPAV123@@Z");

    Region nodes[6]{};
    for (auto& node : nodes) {
        CHECK(ctor(&node, 1) == &node);
        CHECK(node.table == table && node.pluginTable == pluginTable && node.refs == 1);
    }
    auto& [root, head, panel, top, leaf, peer] = nodes;
    Tree tree{&root, &root, 1};
    CHECK(!first(&root) && !last(&root) && unique(&root) == 1);
    add(&root, &panel, &tree);
    add(&root, &top, &tree);
    push(&root, &head, &tree);
    CHECK(first(&root) == &head && last(&root) == &top && next(&head) == &panel);
    CHECK(id(&head) == 3 && id(&panel) == 1 && id(&top) == 2);
    deleted(&head, true);
    setId(&head, 0x80000000ul);
    CHECK(unique(&root) == 0x80000001ul);
    setId(&head, 0xfffffffful);
    CHECK(unique(&root) == 0);
    renumber(&root);
    CHECK(id(&head) == 1 && id(&panel) == 2 && id(&top) == 3);
    setId(&peer, 2);
    insert(&root, &peer, &tree);
    CHECK(next(&head) == &peer && next(&peer) == &panel && prev(&panel) == &peer);
    CHECK(byId(&root, 2) == &peer && !byId(&root, 4));
    deleted(&peer, true);
    CHECK(firstLive(&root) == &panel && nextLive(&head) == &panel && !nextLive(&top));
    CHECK(forward(&top) == &panel && backward(&panel) == &top);
    deleted(&peer, false);
    deleted(&head, false);
    CHECK(forward(&top) == &head && backward(&head) == &top);

    add(&panel, &leaf, &tree);
    CHECK(tree.count == 6 && root.count == 4 && panel.count == 1);
    CHECK(walk(&root) == &head && walk(&panel) == &leaf && walk(&leaf) == &top && !walk(&top));
    CHECK(parent(&leaf) == &panel && childOf(&leaf, &root) && !childOf(&leaf, &leaf) && !childOf(&panel, &top));
    CHECK(forward(&leaf) == &leaf && backward(&leaf) == &leaf);
    const PString key("region-tree-leaf");
    CHECK(key.node);
    const int refs = key.node->refs;
    name(&leaf, key);
    CHECK(!byName(&root, key, false) && byName(&root, key, true) == &leaf);
    CHECK(byName(&panel, key, false) == &leaf && !byName(&root, PString(), true));
    CHECK(byId(&panel, 1) == &leaf && byId(&root, 1) == &head);

    auto hit = Get<Region*(__cdecl*)(Region*, const Point&, const Rect&, const Rect&, unsigned long)>(dll,
        "?FindRegionAt@Region@UI@Jet@@QAAPAV123@ABUPoint@3@ABURect@3@1K@Z");
    auto events = Get<Flag>(dll, "?SetEvents@Region@UI@Jet@@QAAX_N@Z");
    auto drop = Get<Flag>(dll, "?SetDroppable@Region@UI@Jet@@QAAX_N@Z");
    auto visible = Get<Flag>(dll, "?SetVisibleFlag@Region@UI@Jet@@QAAX_N@Z");
    auto shadow = Get<Flag>(dll, "?SetShadow@Region@UI@Jet@@QAAX_N@Z");
    auto dragging = Get<Flag>(dll, "?SetDragging@Region@UI@Jet@@QAAX_N@Z");
    auto disabled = Get<Flag>(dll, "?SetDisabled@Region@UI@Jet@@UAAX_N@Z");
    root.rect = {10, 20, 100, 100};
    panel.rect = {4, 6, 40, 30};
    leaf.rect = {5, 3, 10, 9};
    top.rect = {6, 7, 30, 20};
    const Rect screen{0, 0, 200, 200};
    const Point overlap{19, 29};
    CHECK(hit(&root, overlap, screen, screen, 0) == &top);
    CHECK(!hit(&root, overlap, screen, {20, 0, 100, 100}, 0));
    CHECK(!hit(&root, {110, 30}, screen, screen, 0));
    events(&top, false);
    CHECK(hit(&root, overlap, screen, screen, 1) == &leaf);
    CHECK(!hit(&root, overlap, screen, screen, 2));
    drop(&panel, true);
    CHECK(hit(&root, overlap, screen, screen, 3) == &panel);
    visible(&top, false);
    CHECK(hit(&root, {28, 37}, screen, screen, 0) == &leaf);
    CHECK(hit(&root, {29, 37}, screen, screen, 0) == &panel);
    for (Flag skip : {shadow, dragging, deleted}) {
        skip(&panel, true);
        CHECK(hit(&root, overlap, screen, screen, 0) == &root);
        skip(&panel, false);
    }
    disabled(&leaf, true);
    CHECK(hit(&root, overlap, screen, screen, 0) == &leaf);
    Get<Text>(dll, "?SetToolTip@Region@UI@Jet@@QAAXABVPString@3@@Z")(&leaf, key);
    output.Init({64, 8});
    Get<void(__cdecl*)(const Region*, Console&)>(dll, "?Dump@Region@UI@Jet@@UBAXAAVConsole@3@@Z")(&leaf, output);

    del(&panel, &leaf, &tree);
    CHECK(!id(&leaf) && !parent(&leaf) && !first(&panel) && !last(&panel));
    del(&root, &peer, &tree);
    CHECK(next(&head) == &panel && prev(&panel) == &head && !prev(&peer) && !next(&peer));
    setId(&peer, 9);
    insert(&root, &peer, &tree);
    CHECK(last(&root) == &peer && id(&peer) == 9 && unique(&root) == 10);
    del(&root, &head, &tree);
    del(&root, &peer, &tree);
    CHECK(first(&root) == &panel && !prev(&panel) && last(&root) == &top && !next(&top));
    del(&root, &panel, &tree);
    del(&root, &top, &tree);
    CHECK(!first(&root) && !last(&root) && !root.count && tree.count == 1);
    CHECK(tree.first == &root && tree.last == &root);
    for (auto& node : nodes) destroy(&node);
    CHECK(key.node->refs == refs);
}
}  // namespace

int main()
{
    scenario = "Region tree";
    HMODULE retail = LoadLibraryA("InterfaceSystem_7c_orig.dll");
    HMODULE local = LoadLibraryA("InterfaceSystem_7c.dll");
    CHECK(retail && local && retail != local);
    Console expected, actual;
    scenario = "retail";
    Run(retail, expected);
    scenario = "rebuilt";
    Run(local, actual);
    CHECK(!std::memcmp(expected.buffer, actual.buffer, 64 * 8));
    FreeLibrary(local);
    FreeLibrary(retail);
    std::puts("Region: tree order, IDs, search, walking, hit tests, dump and teardown passed");
}
