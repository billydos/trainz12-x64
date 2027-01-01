#undef NDEBUG
#include "../Acs.h"
#include "../AssetStore.h"
#include "../IndexWriter.h"
#include "../ServiceTasks.h"
#include "Stream.h"

#include <windows.h>
#include <cassert>
#include <cstdio>

namespace {
using namespace Trainz;
using namespace std::string_view_literals;
namespace fs = std::filesystem;

void Word(std::string& data, std::string_view key, unsigned value)
{
    assert(Acs::SetTag(data, {key, {reinterpret_cast<const char*>(&value), 4}, 1}));
}

void Patch(IndexTree& tree, unsigned n, unsigned from, unsigned to)
{
    std::string fields;
    Word(fields, "patch-from", from);
    Word(fields, "patch-to", to);
    assert(Acs::SetTag(tree.data, {"patch-" + std::to_string(n), fields, 0}));
}

auto Caller(AssetStore& store, ServiceTasks& tasks)
{
    return [&](unsigned cmd, auto encode, std::string_view reply = {}, bool valid = true) {
        Jet::DynamicBuffer request, response;
        TBuffer in(request), out(response);
        encode(in);
        in.Seek(0);
        assert(tasks.Dispatch(cmd, 1, store, in, out) == valid);
        if (valid) assert(in.AtEnd() && !in.Failed());
        assert(!out.Failed() && response.size == reply.size());
        if (!reply.empty()) assert(std::string_view(reinterpret_cast<const char*>(response.data), response.size) == reply);
    };
}

void Exercise(AssetStore& store)
{
    ServiceTasks tasks;
    const auto call = Caller(store, tasks);
    const auto empty = [](TStream&) {};
    const auto zero = [](TStream& s) { s.Write32(0); };
    const auto on = [](TStream& s) { s.Write("\1", 1); };
    const auto name = [](TStream& s) { s.WriteString("local"); };
    call(252, zero, "\xff\xff\xff\xff"sv);
    call(250, [](TStream& s) { s.Write32(7); s.Write32(61349); });
    call(253, empty, "\x07\0\0\0" "61388,\0"sv);
    call(250, [](TStream& s) { s.Write32(0); s.Write32(61388); });
    call(250, zero, {}, false);
    call(251, [](TStream& s) { s.Write32(0); s.Write32(1); }, {}, false);
    call(252, [](TStream& s) { s.Write32(0); s.Write32(1); }, {}, false);
    call(253, zero, {}, false);
    call(252, zero, "\xcc\xef\0\0"sv);
    call(253, empty, "\x0d\0\0\0" "61388,61349,\0"sv);
    call(250, [](TStream& s) { s.Write32(3); s.Write32(40000); });
    call(250, [](TStream& s) { s.Write32(7); s.Write32(61350); });
    call(253, empty, "\x13\0\0\0" "61388,40000,61350,\0"sv);
    call(251, [](TStream& s) { s.Write32(7); });
    call(252, [](TStream& s) { s.Write32(7); }, "\xff\xff\xff\xff"sv);
    call(253, empty, "\x0d\0\0\0" "61388,40000,\0"sv);
    assert(store.Dirty() && !store.TakeChanges() && store.Flush());

    call(255, empty, "\0"sv);
    call(257, empty, "\0"sv);
    IndexTree tree;
    Patch(tree, 2, 200, 201);
    Patch(tree, 0, 100, 100);
    const auto patches = [&](TStream& s) { assert(Acs::WriteTree(s, tree)); };
    call(254, [&](TStream& s) { patches(s); s.Write32(1); }, {}, false);
    call(254, [](TStream& s) {
        s.Write32(0x24534341); s.Write32(1); s.Write32(0); s.Write32(4); s.Write32(100);
    }, {}, false);
    call(257, empty, "\0"sv);
    assert(!store.Dirty());
    call(254, patches);
    assert(store.TakeChanges() == 0x80);
    call(255, empty, "\0"sv); // patch-2 is past the first gap.
    call(257, empty, "\1"sv);
    call(255, on, {}, false);
    call(257, on, {}, false);
    call(256, on, {}, false);
    call(257, empty, "\1"sv);
    call(256, empty);
    call(257, empty, "\0"sv);
    call(254, patches); // An unchanged list must not reset the local prompt.
    assert(!store.TakeChanges());
    call(257, empty, "\0"sv);
    Word(tree.data, "patch-1", 42); // A scalar fills the gap but cannot retain a prompted field.
    call(254, patches);
    assert(store.TakeChanges() == 0x80);
    call(255, empty, "\1"sv);
    call(256, empty);
    call(257, empty, "\1"sv);
    assert(!store.TakeChanges());
    Patch(tree, 1, 150, 150);
    call(254, patches);
    call(255, empty, "\1"sv);
    call(257, empty, "\1"sv);
    call(256, empty);
    call(257, empty, "\0"sv);
    assert(store.TakeChanges() == 0x80);
    Patch(tree, 2, 200, 200);
    Word(tree.data, "version", 2);
    call(254, patches);
    assert(store.TakeChanges() == 0x80); // Unknown version signals a change but keeps the old list.
    call(255, empty, "\1"sv);
    Word(tree.data, "version", 0);
    call(254, patches);
    call(255, empty, "\0"sv);
    call(257, empty, "\1"sv);
    assert(store.TakeChanges() == 0x80 && store.Flush());

    call(280, name, "\0\0\0\0\0\0\0\0"sv);
    call(280, [](TStream& s) { s.Write32(4); s.Write("xx", 2); }, {}, false);
    call(281, [](TStream& s) { s.Write32(77); });
    call(281, empty, {}, false);
    call(282, empty, {}, false);
    call(283, empty, {}, false);
    call(282, zero, {}, false);
    call(283, name, {}, false);
    call(290, name, {}, false);
    call(290, [&](TStream& s) { name(s); s.WriteString("absent"); }, "\0"sv);
    call(303, empty);
    call(303, on, {}, false);
    call(304, [&](TStream& s) { name(s); name(s); }, {}, false);
    call(304, [&](TStream& s) { name(s); name(s); name(s); }, "\xfd\xff\xff\xff"sv);
    call(305, on, "\0"sv);
    call(305, [](TStream& s) { s.Write("\0", 1); }, "\0"sv);
    call(305, zero, {}, false);
    call(305, empty, {}, false);
    call(306, name, "\0"sv);
    call(307, name, "\0"sv);
    call(306, empty, {}, false);
    call(307, empty, {}, false);
    call(308, empty, "\0\0\0\0"sv);
    call(309, empty, "\0\0\0\0"sv);
    call(311, name);
    call(311, [](TStream& s) { s.Write32(3); s.Write("abc", 3); }, {}, false);
    call(310, empty, "\1\0\0\0\0"sv);
    call(308, on, {}, false);
    call(309, on, {}, false);
    call(310, on, {}, false);
    assert(!store.Dirty() && !store.TakeChanges());
}
} // namespace

int main()
{
    const auto root = fs::temp_directory_path() / ("Trainz-services-" + std::to_string(GetCurrentProcessId()));
    assert(fs::create_directory(root));
    AssetIndex index;
    auto& row = index.records.emplace_back();
    row.id = {1, 21, 0};
    row.text64 = "builtin\\ts12a";
    index.tables.build = 61388;
    assert(WriteIndex(root / "assets.tdx", index));
    DependencyDatabase db;
    assert(db.Open((root / "assets.sql").string().c_str()));
    db.Close();
    {
        AssetStore store(root);
        assert(store.Open(root / "base"));
        Exercise(store);
        assert(store.Close());
    }
    {
        AssetStore reopened(root);
        assert(reopened.Open(root / "base"));
        Jet::DynamicBuffer request, response;
        TBuffer in(request), out(response);
        ServiceTasks tasks;
        assert(tasks.Dispatch(253, 2, reopened, in, out));
        out.Seek(0);
        assert(out.ReadString() == "61388,40000,");
        out.Clean();
        assert(tasks.Dispatch(257, 2, reopened, in, out));
        assert(response.size == 1 && response.data[0] == 1);
        assert(reopened.Close());
    }
    const auto product = [](TStream& s) { s.Write32(7); };
    const auto build = [&](TStream& s) { product(s); s.Write32(40000); };
    const auto empty = [](TStream&) {};
    const auto session = [&](auto run) {
        AssetStore store(root);
        assert(store.Open(root / "base") && !store.Dirty());
        ServiceTasks tasks;
        run(store, Caller(store, tasks));
        assert(!store.TakeChanges() && store.Close());
    };
    session([&](AssetStore& store, auto call) {
        call(250, product, {}, false);
        call(251, product);
        assert(!store.Dirty());
        call(250, build);
        assert(store.Dirty());
    });
    session([&](AssetStore& store, auto call) {
        call(252, product, "\x40\x9c\0\0"sv);
        call(250, build);
        call(251, build, {}, false);
        assert(!store.Dirty());
        call(251, product);
        assert(store.Dirty());
    });
    session([&](AssetStore& store, auto call) {
        call(252, product, "\xff\xff\xff\xff"sv);
        call(257, empty, "\1"sv);
        call(256, product, {}, false);
        assert(!store.Dirty());
        call(256, empty);
        assert(store.Dirty());
    });
    session([&](AssetStore& store, auto call) {
        call(257, empty, "\0"sv);
        call(256, empty);
        assert(!store.Dirty());
    });
    fs::remove_all(root);
    std::puts("Service tasks: product order, patch replacement, offline requests and isolated reopen passed");
}
