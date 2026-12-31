// Win32, isolated DLL fixture. The DLLs construct the Regions, link the tree and perform all traversal.
#include <jet/Bitmap.h>
#include <jet/KernelStandard.h>
#include <windows.h>

#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace {
using namespace Jet;

void Check(bool ok, const char* message)
{
    if (!ok) {
        std::fprintf(stderr, "Region paint: %s\n", message);
        std::exit(1);
    }
}

template<class T> T Get(HMODULE dll, const char* name)
{
    auto proc = GetProcAddress(dll, name);
    Check(proc != nullptr, name);
    return reinterpret_cast<T>(proc);
}

struct Trace {
    std::vector<int> calls;
    std::vector<unsigned> frames;

    void Record(Rect r) { calls.insert(calls.end(), {r.x, r.y, r.w, r.h}); }
};

struct Node;
// CPU side of the display ABI. No Desktop, render layer or update queue is needed to invalidate pixels.
struct Display {
    Bitmap bitmap{{80, 60}, Bitmap::ARGB, nullptr};
    Node* owner;
    Point position;
    Rect clip;
    Point offset;
    void* layer;
    OptimalRects dirty, active;
    unsigned depth, opacity, targetOpacity, flags;

    Rect TakeDirty(Trace& trace)
    {
        const Rect result = dirty.Combine();
        struct Link { Link* next; Link* prev; };
        struct Entry { Rect area; Link link; };
        Entry* entry;
        std::memcpy(&entry, &dirty, sizeof(entry));
        while (entry) {
            trace.Record(entry->area);
            auto next = entry->link.next;
            Alloc::Delete(entry);
            entry = next ? reinterpret_cast<Entry*>(reinterpret_cast<char*>(next) - offsetof(Entry, link)) : nullptr;
        }
        dirty = {};
        trace.Record(result);
        return result;
    }
};
static_assert(sizeof(Display) == 0xac && offsetof(Display, dirty) == 0x6c);

struct Node {
    FARPROC* table;
    Rect bounds;
    char linksAndProperties[0x4c - 0x14];
    Display* display;
    char rest[0xa8 - 0x50];
    int id;
    Point scroll;
    Trace* trace;
};
static_assert(offsetof(Node, id) == 0xa8);

Point* __cdecl Offset(Node* node, Point* out)
{
    node->trace->calls.push_back(-node->id);
    *out = node->scroll;
    return out;
}

template<int Stage>
void __cdecl Draw(Node* node, Bitmap& bitmap, const Rect& area, const Rect& clip)
{
    node->trace->calls.push_back(100 * Stage + node->id);
    node->trace->Record(area);
    node->trace->Record(clip);
    if (clip.w > 0 && clip.h > 0)
        bitmap.Box(area, PackedColor{0xff000000u | unsigned(Stage * 256 + node->id)}, Stage == 3 ? 0 : 1, clip);
}

Trace Exercise(HMODULE dll)
{
    using Link = void(__cdecl*)(Node*, Node*, void*);
    using Paint = void(__cdecl*)(Node*, Bitmap&, const Point&, const Rect&);
    using Set = void(__cdecl*)(Node*, bool);
    using Test = bool(__cdecl*)(Node*);
    using Action = void(__cdecl*)(Node*);
    const auto init = Get<Node*(__thiscall*)(Node*, int)>(dll, "??0Region@UI@Jet@@QAE@XZ");
    const auto drop = Get<void(__thiscall*)(Node*)>(dll, "??_DRegion@UI@Jet@@QAEXXZ");
    const auto add = Get<Link>(dll, "?Add@Region@UI@Jet@@QAAXPAV123@PAV?$DLTree@VRegion@UI@Jet@@@3@@Z");
    const auto del = Get<Link>(dll, "?Del@Region@UI@Jet@@QAAXPAV123@PAV?$DLTree@VRegion@UI@Jet@@@3@@Z");
    const auto paint = Get<Paint>(dll, "?Paint@Region@UI@Jet@@UAAXAAVBitmap@3@ABUPoint@3@ABURect@3@@Z");
    const auto children = Get<Paint>(dll, "?PaintChildren@Region@UI@Jet@@UAAXAAVBitmap@3@ABUPoint@3@ABURect@3@@Z");
    const auto repaint = Get<Paint>(dll, "?PaintDirtyChildren@Region@UI@Jet@@UAAXAAVBitmap@3@ABUPoint@3@ABURect@3@@Z");
    const auto visible = Get<Set>(dll, "?SetVisibleFlag@Region@UI@Jet@@QAAX_N@Z");
    const auto busy = Get<Set>(dll, "?SetBusy@Region@UI@Jet@@QAAX_N@Z");
    const auto redraw = Get<Set>(dll, "?SetRedraw@Region@UI@Jet@@QAAX_N@Z");
    const auto drawn = Get<Test>(dll, "?IsDrawn@Region@UI@Jet@@QBA_NXZ");
    const auto dirty = Get<Test>(dll, "?IsDirty@Region@UI@Jet@@QBA_NXZ");
    const auto invalidate = Get<void(__cdecl*)(Node*, const Rect&)>(dll, "?SetDirty@Region@UI@Jet@@QAAXABURect@3@@Z");
    const auto mark = Get<Action>(dll, "?SetRegionDirty@Region@UI@Jet@@AAAXXZ");
    const auto markChildren = Get<Action>(dll, "?SetChildrenDirty@Region@UI@Jet@@QAAXXZ");
    const auto position = Get<Point*(__cdecl*)(Node*, Point*)>(dll, "?GetAbsPos@Region@UI@Jet@@QBA?BUPoint@3@XZ");
    const auto parentRect = Get<Rect*(__thiscall*)(Node*, Rect*)>(dll, "?GetAbsParentRect@Region@UI@Jet@@QBE?BURect@3@XZ");

    Trace trace;
    Display display{};
    Node nodes[8]{};
    auto& [root, pane, item, badge, title, edge, hidden, empty] = nodes;
    const Rect layout[] = {{7,5,60,44}, {4,6,28,20}, {-3,2,18,14}, {21,15,12,16},
                           {37,3,14,9}, {60,4,8,7}, {2,7,10,8}, {30,7,0,9}};
    Node* parents[] = {nullptr, &root, &pane, &pane, &root, &root, &root, &root};
    struct { Node* first; Node* last; unsigned count; } tree{&root, &root, 1};
    FARPROC slots[1 + 74];
    for (int i = 0; i < 8; ++i) {
        Node& node = nodes[i];
        init(&node, 1);
        if (!i) {
            // Retain RTTI and every virtual method except the three drawing hooks and scroll offset.
            std::memcpy(slots, node.table - 1, sizeof(slots));
            slots[1 + 47] = reinterpret_cast<FARPROC>(Offset);
            slots[1 + 51] = reinterpret_cast<FARPROC>(Draw<1>);
            slots[1 + 52] = reinterpret_cast<FARPROC>(Draw<2>);
            slots[1 + 53] = reinterpret_cast<FARPROC>(Draw<3>);
        }
        node.table = slots + 1;
        node.bounds = layout[i];
        node.id = i + 1;
        node.trace = &trace;
        if (i) add(parents[i], &node, &tree);
    }
    root.scroll = {2, -1};
    pane.scroll = {-4, 3};
    Point pos;
    Rect parent;
    position(&item, &pos);
    parentRect(&item, &parent);
    Check(pos.x == 6 && pos.y == 15 && parent.x == 13 && parent.y == 10 && parent.w == 28 && parent.h == 20,
          "absolute position and scrolled parent");
    invalidate(&item, parent);  // unattached tree
    root.display = &display;
    display.owner = &root;
    display.position = {7, 5};
    mark(&item);
    auto damage = display.TakeDirty(trace);
    Check(damage.x == 6 && damage.y == 10 && damage.w == 12 && damage.h == 14, "clipped, even-aligned damage");
    invalidate(&item, {10, 11, 52, 30});
    damage = display.TakeDirty(trace);
    Check(damage.x == 6 && damage.y == 6 && damage.w == 28 && damage.h == 20, "ancestor but not self clipping");
    invalidate(&badge, {48, 36, 8, 8});
    Check(!display.TakeDirty(trace).w, "entirely outside parent");
    invalidate(&root, {72, 10, 3, 5});
    Check(display.TakeDirty(trace).x == 64, "canvas accepts damage outside its own bounds");

    Bitmap& bitmap = display.bitmap;
    auto frame = [&](Paint draw, Rect clip) {
        bitmap.Clear(0u);
        draw(&root, bitmap, {2, 3}, clip);
        for (auto& node : nodes) trace.calls.push_back(drawn(&node) * 2 + dirty(&node));
        const auto* pixels = reinterpret_cast<const unsigned*>(bitmap.GetPtr());
        trace.frames.insert(trace.frames.end(), pixels, pixels + bitmap.width * bitmap.height);
    };
    const Rect full{0, 0, 80, 60}, narrow{14, 16, 5, 4};
    visible(&hidden, false);
    frame(paint, full);
    Check(drawn(&item) && drawn(&empty) && !dirty(&pane) && dirty(&edge) && !drawn(&hidden), "initial traversal");
    Check(bitmap.Pixel({15, 17}).argb == 0xff000203, "nested item fills visible interior");
    markChildren(&pane);
    display.TakeDirty(trace);
    redraw(&badge, true);
    markChildren(&pane);
    display.TakeDirty(trace);
    frame(children, narrow);
    Check(!dirty(&badge) && dirty(&edge), "dirty child outside clip, sibling outside bounds");
    visible(&pane, false);
    redraw(&item, true);
    frame(repaint, narrow);
    Check(!dirty(&item) && !dirty(&edge) && dirty(&hidden), "dirty traversal through clean hidden parent");
    visible(&pane, true);
    busy(&pane, true);
    redraw(&item, true);
    frame(paint, full);
    Check(dirty(&item), "busy pane skips its subtree");
    busy(&pane, false);
    frame(children, {69, 0, 4, 30});
    frame(repaint, {72, 0, 3, 24});
    frame(paint, {0, 55, 30, 2});
    frame(paint, {9, 8, 1, 1});
    markChildren(&root);
    display.TakeDirty(trace);

    root.display = nullptr;
    for (int i = 7; i >= 0; --i) {
        if (i) del(parents[i], &nodes[i], &tree);
        drop(&nodes[i]);
    }
    return trace;
}
}  // namespace

int main()
{
    HMODULE retail = LoadLibraryA("InterfaceSystem_7c_orig.dll");
    HMODULE local = LoadLibraryA("InterfaceSystem_7c.dll");
    Check(retail && local && retail != local, "load both modules");
    const auto expected = Exercise(retail);
    const auto actual = Exercise(local);
    Check(actual.calls == expected.calls, "paint order, rectangles, invalidations or flags differ");
    Check(actual.frames == expected.frames, "clipped bitmap pixels differ");
    std::printf("Region paint: %zu trace values and %zu pixels matched\n", actual.calls.size(), actual.frames.size());
}
