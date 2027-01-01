#undef NDEBUG
#include "../Acs.h"
#include "../AssetState.h"
#include "../AssetStore.h"
#include "../IndexWriter.h"
#include "../RpcServer.h"
#include "Commands.h"
#include "Stream.h"
#include "TestRepair.h"

#include <windows.h>
#include <sqlite3.h>
#include <algorithm>
#include <cstdlib>
#include <cassert>
#include <cstdio>
#include <fstream>
#include <future>

namespace {
using namespace Trainz;
namespace fs = std::filesystem;
constexpr KUID asset{1, 21, 0};

void Seed(const fs::path& path, const char* text)
{
    AssetIndex index;
    auto& r = index.records.emplace_back();
    r.id = asset;
    r.text50 = text;
    r.text60 = "hash-14\\kuid 1 21";
    r.text64 = "builtin\\ts12a";
    auto& other = index.records.emplace_back();
    other.id = {2, 87, 0};
    other.text50 = "Middle";
    index.tables.build = 61388;
    index.tables.state = 0;
    assert(WriteIndex(path, index));
}

std::string Bytes(const fs::path& path)
{
    std::ifstream file(path, std::ios::binary);
    assert(file);
    return {std::istreambuf_iterator<char>(file), {}};
}

bool Change(AssetStore& store, unsigned command, auto encode)
{
    Jet::DynamicBuffer message, output;
    TBuffer in(message), out(output);
    encode(in);
    in.Seek(0);
    return store.Update(command, in, out);
}

void Rating(AssetStore& store, bool value)
{
    assert(Change(store, 50, [=](TStream& s) { s.WriteKUID(asset); s.Write(&value, 1); }));
}

auto ConnectClient(AssetStore& store, RpcServer& server, const fs::path& primary, unsigned flag)
{
    auto accept = std::async(std::launch::async, [&] { return store.Endpoint().Accept(5000); });
    auto client = Connect(primary.string().c_str(), nullptr, flag);
    auto peer = accept.get();
    assert(peer && client && client.SetTimeout(5000));
    return std::pair(std::move(client), std::async(std::launch::async, &RpcServer::Serve, &server, std::move(peer)));
}

using Body = std::vector<uint8_t>;

Body Wire(auto write)
{
    Jet::DynamicBuffer buffer;
    TBuffer stream(buffer);
    write(stream);
    assert(!stream.Failed());
    return {buffer.data, buffer.data + buffer.size};
}

void ValidationReport(AssetStore& store, const fs::path& primary)
{
    RpcServer server(store);
    auto [client, a] = ConnectClient(store, server, primary, 0);
    auto [host, b] = ConnectClient(store, server, primary, 1);
    Frame reply;
    assert(host.SendRequest({140, 1, {}}) && host.ReadReply(reply));
    const std::vector<uint8_t> key{21, 0, 0, 0, 1, 0, 0, 0};
    const auto& installed = *store.Index().Find(asset);
    const bool draft = !installed.text5c.empty();
    const auto flags = installed.flags;
    const auto info = [&] {
        assert(client.SendRequest({21, 71, Wire([](TStream& s) { s.WriteKUID(asset); s.Write32(8); })}));
        assert(client.ReadReply(reply) && reply.command == ReplyType && reply.id == 71);
        // KUID and three null strings precede the state bytes.
        assert(reply.payload.size() >= 41 && reply.payload[20 + 4] && reply.payload[20 + 9]);
        assert(!reply.payload[20 + 10]);
        return reply.payload;
    };
    const auto before = draft ? info() : Body{};
    for (uint8_t valid = 0; valid <= 1; ++valid) {
        const auto prior = installed.flags[5];
        assert(client.SendRequest({37, 73, key}) && host.ReadReply(reply));
        assert(reply.command == NoticeType && reply.id == 1);
        if (draft) assert(reply.payload == Wire([](TStream& s) {
            s.Write32(0); s.WriteString("editing"); s.WriteString("open builtin");
        }));
        Jet::DynamicBuffer message;
        TBuffer output(message);
        output.Write32(0);
        output.Write32(!valid);
        if (!valid) {
            output.Write32(3);
            output.WriteString("missing mesh");
            output.Write32(0);
        }
        std::vector<uint8_t> result(message.data, message.data + message.size);
        result.push_back(valid);
        assert(host.SendRequest({141, 2, result}) && host.ReadReply(reply));
        std::vector<uint8_t> expected{73, 0, 0, 0};
        expected.insert(expected.end(), result.begin(), result.end() - 1);
        assert(client.ReadReply(reply) && reply.command == NoticeType && reply.id == 3 && reply.payload == expected);
        assert(client.ReadReply(reply) && reply.command == ReplyType && reply.id == 73 &&
               reply.payload == std::vector<uint8_t>{valid});
        if (draft) {
            assert(info() == before && installed.flags == flags && !store.Dirty());
        } else {
            // 476D5C invalidates a contradictory prior verdict, never replaces it in this RPC.
            const bool differs = (prior & 0x18) != (valid ? 0 : 8);
            assert(installed.flags[5] == (differs ? prior & 0x7f : prior));
        }
    }
    assert(client.Disconnect() && host.Disconnect() && !a.get() && !b.get());
}

void WarmBuiltinEdit(const fs::path& root, const fs::path& base)
{
    const auto primary = root / "assets.tdx";
    AssetIndex index;
    auto& row = index.records.emplace_back();
    row.id = asset;
    row.text60 = "hash-14\\kuid 1 21";
    row.text64 = "builtin\\ts12a";
    row.text5c = "editing\\open builtin";
    row.flags[4] = 0xc0;
    row.flags[5] = 0xc5; // valid installed state, missing and faulty dependency caches populated
    row.flags[6] = 6;
    row.flags[12] = 0x0c;
    index.tables.build = 61388;
    const KUID edge{9, 24, 1};
    auto& dependency = index.records.emplace_back();
    dependency.id = edge;
    dependency.text64 = "builtin\\ts12a";
    dependency.text60 = "hash-10\\kuid2 9 24 1";
    dependency.flags[4] = 0xc0;
    dependency.flags[5] = 0xc5;
    dependency.flags[6] = 6;
    const auto edit = root / index.records.front().text5c;
    assert(fs::create_directories(edit));
    std::ofstream(edit / "config.txt") << "kuid <kuid:1:21>\n";
    assert(WriteIndex(primary, index));
    const auto saved = Bytes(primary);
    DependencyDatabase db;
    assert(db.Open((root / "assets.sql").string().c_str()));
    assert(db.Replace(asset, {&edge, 1}));
    db.Close();
    const auto backup = root / "cache/assets.bku", marker = root / "cache/assets.sql.rebuild";
    {
        AssetStore store(root);
        assert(store.Open(base) && store.Source() == IndexSource::Primary && !store.Dirty());
        assert(store.Index().Find(asset)->text5c == "editing\\open builtin");
        ValidationReport(store, primary);
        assert(store.Close() && Bytes(primary) == saved && !fs::exists(backup));
    }
    {
        AssetStore store(root);
        assert(store.Open(base) && !store.Dirty() && store.Index().Find(asset)->text5c == "editing\\open builtin");
        std::vector<KUID> edges;
        assert(store.Index().dependencies->Forward(asset, edges) && edges == std::vector<KUID>{edge});
        auto name = "09731AC6-B611-4e2a-B181-578073F64F24/" + root.generic_string() + "/-ipc2";
        Jet::SharedMemory mapping(name.c_str(), 0x24);
        assert(mapping.ProcessAttach());
        const auto* state = static_cast<const DWORD*>(mapping.Data());
        assert(state[8] == store.Endpoint().Port());
        const auto changes = state[3];
        assert(store.Revert(asset));
        HANDLE file = CreateFileW(marker.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        assert(file != INVALID_HANDLE_VALUE);
        assert(!store.Flush() && !store.Dirty() && fs::exists(marker) && state[3] == changes + 1);
        const auto published = Bytes(primary);
        assert(published != saved && Bytes(backup) == saved);
        CloseHandle(file);
        assert(store.Flush() && !fs::exists(marker) && store.Close());
        assert(state[3] == changes + 1 && Bytes(primary) == published && Bytes(backup) == saved);
    }
    {
        AssetStore store(root);
        assert(store.Open(base) && !store.Dirty() && store.Index().Find(asset)->text5c.empty());
        RpcServer server(store);
        auto [client, done] = ConnectClient(store, server, primary, 0);
        const auto key = Wire([](TStream& s) { s.WriteKUID(asset); });
        Frame reply;
        assert(client.SendRequest({37, 1, key}) && client.ReadReply(reply));
        assert(reply.command == ReplyType && reply.id == 1 && reply.payload == Body{0});
        WriteRepairArchive(base.parent_path() / "builtin/ts12a.ja", "hash-14\\kuid 1 21", asset);
        assert(client.SendRequest({37, 2, key}) && client.ReadReply(reply));
        assert(reply.command == ReplyType && reply.id == 2 && reply.payload == Body{1});
        assert(client.Disconnect() && !done.get() && store.Close());
    }
}

void DependentCaches()
{
    const KUID alias{1, 23, 0}, parent{1, 42, 0}, outer{1, 52, 0};
    AssetIndex index;
    for (auto id : {asset, parent, outer}) {
        auto& row = index.records.emplace_back();
        row.id = id;
        row.flags[5] = 0xc5;
        row.flags[6] = 4;
    }
    index.secondaryMappings[alias] = asset;
    index.Rebuild();
    DependencyDatabase db;
    index.dependencies = &db;
    assert(!InvalidateDependents(index, asset) && index.Find(parent)->flags[5] == 0xc5);
    assert(db.Open(":memory:"));
    const KUID edges[]{alias, outer};
    assert(db.Replace(parent, edges) && db.Replace(outer, {&parent, 1}));
    assert(InvalidateDependents(index, asset));
    assert(index.Find(parent)->flags[5] == 1 && index.Find(outer)->flags[5] == 1);
    assert(index.Find(asset)->flags[5] == 0xc5 && index.Find(asset)->flags[6] == 4);
}

void BackgroundValidation(const fs::path& root, const fs::path& base)
{
    const auto primary = root / "assets.tdx";
    AssetIndex index;
    index.tables.build = 61388;
    const auto add = [&](int number, const char* name, uint8_t flags) {
        auto& row = index.records.emplace_back();
        row.id = {1, number, 0};
        row.text50 = name;
        row.text68 = std::string("local\\") + name;
        row.flags[5] = flags;
        row.flags[6] = 4;
        assert(fs::create_directories(root / row.text68));
        return row.id;
    };
    const auto child = add(10, "Zulu", 1);
    index.records.back().text5c = "editing\\alternate";
    const auto parent = add(11, "Parent", 0xc5);
    const auto outer = add(12, "Outer", 0xc5);
    const auto missing = add(13, "Missing", 0x19);
    const auto other = add(14, "Other", 0xc5);
    index.records.back().flags[12] = 8;
    const auto hidden = add(15, "ZuluHidden", 1);
    index.records.back().flags[12] = 0x20;
    const auto draft = add(16, "ZuluDraft", 1);
    index.records.back().text68.clear();
    index.records.back().text5c = "editing\\only";
    assert(WriteIndex(primary, index));
    DependencyDatabase db;
    assert(db.Open((root / "assets.sql").string().c_str()));
    const KUID absent{1, 999, 0};
    assert(db.Replace(parent, {&child, 1}) && db.Replace(outer, {&parent, 1}) &&
           db.Replace(missing, {&absent, 1}));
    db.Close();

    {
        AssetStore store(root);
        assert(store.Open(base) && !store.Dirty());
        // Shutdown must wake the worker even when the host never answers.
        {
            RpcServer timer(store);
            auto [peer, done] = ConnectClient(store, timer, primary, 1);
            Frame frame;
            assert(peer.SendRequest({140, 1, {}}) && peer.ReadReply(frame));
            auto background = std::async(std::launch::async, &RpcServer::RunValidation, &timer);
            assert(peer.ReadReply(frame) && frame.command == NoticeType && frame.id == 1);
            assert(frame.payload == Wire([](TStream& s) { s.Write32(0); s.WriteString("local"); s.WriteString("zulu"); }));
            std::lock_guard capture(store.EditGate());
            timer.Shutdown();
            assert(background.wait_for(std::chrono::seconds(2)) == std::future_status::ready);
            background.get();
            assert(!done.get() && store.Index().Find(child)->flags[5] == 1 && !store.Dirty());
        }
        RpcServer server(store);
        auto [client, a] = ConnectClient(store, server, primary, 0);
        auto [host, b] = ConnectClient(store, server, primary, 1);
        Frame reply;
        assert(host.SendRequest({140, 1, {}}) && host.ReadReply(reply));
        const auto flags = [&](KUID id) { return store.Index().Find(id)->flags[5]; };
        const auto begin = [&](const char* path) {
            auto task = std::async(std::launch::async, &RpcServer::ValidateNext, &server);
            assert(host.ReadReply(reply) && reply.command == NoticeType && reply.id == 1);
            assert(reply.payload == Wire([&](TStream& s) { s.Write32(0); s.WriteString("local"); s.WriteString(path); }));
            return task;
        };
        const auto finish = [&](bool passed) {
            assert(host.SendRequest({141, 2, Wire([&](TStream& s) {
                s.Write32(0); s.Write32(0); s.Write(&passed, 1);
            })}) && host.ReadReply(reply) && reply.id == 2);
        };
        auto first = begin("zulu");
        assert(client.SendRequest({3, 3, {0, 0, 0, 0, 0}}) && client.ReadReply(reply) && reply.id == 3);
        finish(false);
        assert(!first.get() && !server.ValidateNext() && flags(child) == 1);
        server.Tick(1);
        auto stale = begin("zulu");
        assert(fs::create_directories(root / "editing/second"));
        std::ofstream(root / "editing/second/config.txt") << "kuid <kuid:1:14>\nkind \"library\"\ntrainz-build 3.3\n";
        assert(store.AdoptEdit(other, "editing\\second"));
        finish(true);
        assert(!stale.get() && flags(child) == 1);
        auto broken = begin("zulu");
        assert(host.SendRequest({141, 2, {1}}) && host.ReadReply(reply));
        assert(!broken.get() && flags(child) == 1);
        // The failed row does not starve earlier rows. Missing suppresses the host and clears stale errors.
        assert(server.ValidateNext() && flags(missing) == 0xe7);
        auto second = begin("zulu");
        finish(false);
        assert(second.get() && flags(child) == 0xcd && (store.Dirty() & 2));
        assert(flags(parent) == 1 && flags(outer) == 1 && flags(other) == 0xc5);
        assert(!(store.Index().Find(parent)->flags[6] & 4) && (store.Index().Find(other)->flags[6] & 4));
        const auto info = [&](KUID id) {
            assert(client.SendRequest({21, 4, Wire([&](TStream& s) { s.WriteKUID(id); s.Write32(8); })}));
            assert(client.ReadReply(reply) && reply.command == ReplyType && reply.id == 4 && reply.payload.size() >= 41);
            return reply.payload;
        };
        assert(info(child)[30] && info(parent)[33] && info(outer)[33] && !info(other)[33]);
        for (auto path : {"parent", "outer"}) {
            auto task = begin(path);
            finish(true);
            assert(task.get());
        }
        assert(flags(parent) == 0xe5 && flags(outer) == 0xe5);
        assert(info(missing)[32] && info(missing)[33] && !info(missing)[30]);
        assert(!server.ValidateNext() && flags(hidden) == 1 && flags(draft) == 1);
        assert(host.SendRequest({141, 5, {}}) && host.ReadReply(reply) && reply.command == ReplyType && reply.id == 5);
        assert(client.Disconnect() && host.Disconnect() && !a.get() && !b.get() && store.Close());
    }
    AssetStore reopened(root);
    assert(reopened.Open(base) && !reopened.Dirty());
    const auto& saved = reopened.Index();
    assert(IsFaulty(saved, *saved.Find(child)) && HasFaultyDependencies(saved, *saved.Find(outer)) == true);
    assert(HasMissingDependencies(saved, *saved.Find(missing)) == true && saved.Find(outer)->flags[5] == 0xe5);
    assert(reopened.Close());
}

void IdleValidation(const fs::path& root, const fs::path& base)
{
    assert(fs::create_directories(root));
    AssetIndex index;
    index.tables.build = 61388;
    auto& builtin = index.records.emplace_back();
    builtin.id = asset;
    builtin.text50 = "Alpha";
    builtin.text64 = "builtin\\idle";
    builtin.text60 = "hash-14\\kuid 1 21";
    builtin.flags[5] = 0xc5;
    for (int i = 0; i < 5000; ++i) {
        auto& row = index.records.emplace_back();
        row.id = {2, i + 1, 0};
        row.text50 = "Zulu";
    }
    assert(WriteIndex(root / "assets.tdx", index));
    DependencyDatabase db;
    assert(db.Open((root / "assets.sql").string().c_str()));
    db.Close();
    AssetStore store(root);
    assert(store.Open(base));
    RpcServer server(store);
    assert(!server.ValidateNext());
    Rating(store, true);
    {
        std::lock_guard capture(store.EditGate());
        auto idle = std::async(std::launch::async, &RpcServer::ValidateNext, &server);
        assert(idle.wait_for(std::chrono::seconds(2)) == std::future_status::ready && !idle.get());
    }
    // A stale row behind several batches must wake the worker even with a save already pending.
    auto& row = store.MutableIndex().records.front();
    assert(row.id == asset);
    row.flags[5] &= 0x7f;
    assert(store.MarkRowDirty(row, 2));
    assert(!server.ValidateNext()); // No archive yet. A failed check is not an empty pass.
    WriteRepairArchive(base.parent_path() / "builtin/idle.ja", row.text60, asset);
    assert(server.ValidateNext() && row.flags[5] == 0xc5 && !server.ValidateNext());
    assert(store.FinishRepair(150, true) && row.flags[5] == 0x81);
    assert(server.ValidateNext() && row.flags[5] == 0xc5 && !server.ValidateNext());
    assert(store.Close());
}

void ValidationOrder(const fs::path& root, const fs::path& base)
{
    const auto primary = root / "assets.tdx";
    const KUID parent{1, 23, 0}, child{1, 22, 0};
    assert(fs::create_directories(root / "local/alpha") && fs::create_directories(root / "local/zulu"));
    WriteRepairArchive(base.parent_path() / "builtin/validation.ja", "hash-14\\kuid 1 21", asset);
    AssetIndex index;
    index.tables.build = 61388;
    auto& builtin = index.records.emplace_back();
    builtin.id = asset;
    builtin.text50 = "Middle";
    builtin.text64 = "builtin\\validation";
    builtin.text60 = "hash-14\\kuid 1 21";
    builtin.text5c = "editing\\blocked";
    builtin.flags[5] = 0x45;
    assert(fs::create_directories(root / builtin.text5c));
    auto& first = index.records.emplace_back();
    first.id = parent;
    first.text50 = "Zulu";
    first.text68 = "local\\zulu";
    first.flags[5] = 0x85;
    auto& last = index.records.emplace_back();
    last.id = child;
    last.text50 = "Alpha";
    last.text68 = "local\\alpha";
    last.flags[5] = 0x4d;
    assert(WriteIndex(primary, index));
    DependencyDatabase db;
    assert(db.Open((root / "assets.sql").string().c_str()) && db.Replace(parent, {&child, 1}));
    db.Close();
    {
        AssetStore store(root);
        assert(store.Open(base));
        RpcServer server(store);
        auto [client, a] = ConnectClient(store, server, primary, 0);
        Frame reply;
        assert(client.SendRequest({37, 1, Wire([](TStream& s) { s.WriteKUID(asset); })}));
        assert(client.ReadReply(reply) && reply.command == ReplyType && reply.id == 1 && reply.payload == Body{0});
        assert(server.ValidateNext() && store.Index().Find(parent)->flags[5] == 0xc5);
        assert(server.ValidateNext() && store.Index().Find(asset)->flags[5] == 0xc5);
        assert(store.Index().Find(asset)->text5c == "editing\\blocked");
        auto [host, b] = ConnectClient(store, server, primary, 1);
        assert(host.SendRequest({140, 2, {}}) && host.ReadReply(reply));
        auto task = std::async(std::launch::async, &RpcServer::ValidateNext, &server);
        assert(host.ReadReply(reply) && reply.command == NoticeType && reply.id == 1);
        assert(reply.payload == Wire([](TStream& s) { s.Write32(0); s.WriteString("local"); s.WriteString("alpha"); }));
        assert(host.SendRequest({141, 3, Body(9)}) && host.ReadReply(reply) && task.get());
        assert(store.Index().Find(child)->flags[5] == 0xcd && store.Index().Find(parent)->flags[5] == 0x85);
        assert(server.ValidateNext() && store.Index().Find(parent)->flags[5] == 0xe5);
        assert(!server.ValidateNext() && client.Disconnect() && host.Disconnect() && !a.get() && !b.get());
        assert(store.Close());
    }
    AssetStore store(root);
    assert(store.Open(base) && !store.Dirty());
    RpcServer server(store);
    auto [client, done] = ConnectClient(store, server, primary, 0);
    Frame reply;
    assert(client.SendRequest({21, 4, Wire([&](TStream& s) { s.WriteKUID(parent); s.Write32(8); })}));
    assert(client.ReadReply(reply) && reply.id == 4 && reply.payload.size() >= 41 && reply.payload[33]);
    assert(client.Disconnect() && !done.get() && store.Close());
}

void RequestBoundaries(AssetStore& store, const fs::path& primary)
{
    RpcServer server(store);
    std::jthread worker([&](std::stop_token token) { server.RunWorker(token); });
    // A three-byte tail is neither a complete word nor a valid subcommand.
    for (unsigned flag : {0u, 1u}) for (const auto& [id, name] : commands) {
        auto [client, done] = ConnectClient(store, server, primary, flag);
        assert(client.SendRequest({id, 19, {255, 255, 255}}));
        Frame reply;
        if (id == 0 || id == 141 || id == 160 || id == 161 || id == 190) {
            assert(client.ReadReply(reply) && reply.command == ReplyType && reply.id == 19);
            assert(client.SendRequest({id, 20, {}}));
            Frame clean;
            assert(client.ReadReply(clean) && clean.command == ReplyType && clean.id == 20);
            assert(reply.payload == clean.payload && client.Disconnect());
        } else {
            if (done.wait_for(std::chrono::seconds(3)) != std::future_status::ready) {
                std::fprintf(stderr, "Expected disconnect: %u %s flag %u\n", id, name, flag);
                std::abort();
            }
            assert(!client.ReadReply(reply));
        }
        assert(!done.get() && !server.Stopping());
    }
    std::puts("RPC boundaries: 148 commands x 2 session modes passed");
}

void RemoteNotices(AssetStore& store, const fs::path& primary)
{
    RpcServer server(store);
    auto [client, a] = ConnectClient(store, server, primary, 0);
    auto [host, b] = ConnectClient(store, server, primary, 1);
    Frame reply;
    const auto ack = [&](Connection& peer, unsigned tx, const Body& expected = {}) {
        assert(peer.ReadReply(reply) && reply.command == ReplyType && reply.id == tx && reply.payload == expected);
    };
    const auto notice = [&](unsigned event, const Body& expected) {
        assert(client.ReadReply(reply) && reply.command == NoticeType && reply.id == event && reply.payload == expected);
    };
    assert(host.SendRequest({140, 1, {}}));
    ack(host, 1);
    const auto start = Wire([](TStream& s) {
        s.Write("\0", 1);
        s.WriteString("http://unavailable.invalid/");
        s.Write32(0);
        s.Write32(UINT32_MAX);
        assert(Acs::WriteTree(s, {}));
    });
    auto submit = [&] {
        assert(client.SendRequest({230, 2, start}) && client.ReadReply(reply));
        assert(reply.command == ReplyType && reply.id == 2 && reply.payload.size() == 30 && !reply.payload[8]);
        return Body(reply.payload.begin(), reply.payload.begin() + 8);
    };
    const auto handle = submit();
    auto cancel = submit();
    cancel.push_back(1);
    assert(client.SendRequest({231, 3, cancel}));
    ack(client, 3);
    server.Tick(1);
    const auto terminal = Wire([](TStream& s) {
        s.Write("\1", 1);
        s.Write32(0); s.Write32(2); s.Write32(0);
        s.WriteString(""); s.Write32(0);
    });
    auto update = handle;
    update.insert(update.end(), terminal.begin(), terminal.end());
    notice(4, update);
    server.Tick(2);
    assert(client.SendRequest({232, 4, handle}));
    ack(client, 4, terminal); // No cancelled or duplicate notice.
    assert(host.SendRequest({141, 5, {}}));
    ack(host, 5); // No cross-client notice or stale host response.

    const auto keywords = [&](unsigned command, unsigned tx, const char* path, bool ok, const char* key) {
        assert(client.SendRequest({command, tx, Wire([&](TStream& s) { s.WriteString(path); })}));
        notice(3, Wire([&](TStream& s) {
            s.Write32(tx); s.Write32(0); s.Write32(1);
            s.Write32(ok ? 4 : 3); s.WriteString(key); s.Write32(0);
        }));
        if (tx) ack(client, tx, {uint8_t(ok)});
    };
    keywords(7, 0, "missing.kw", false, "$tadtask_keyw_nobackup");
    keywords(6, 6, "../escape.kw", false, "$tadtask_keyw_save_err");
    keywords(6, 7, "backup.kw", true, "$tadtask_keyw_backedup");
    keywords(7, 8, "backup.kw", true, "$tadtask_keyw_restored");

    assert(client.SendRequest({192, 9, {}}) && client.ReadReply(reply) && reply.id == 9 && reply.payload.size() == 4);
    const Body archive = reply.payload;
    const auto hosted = [&](unsigned cmd, unsigned tx, const Body& args, const Body& response, const Body& expected) {
        Body request = archive;
        request.insert(request.end(), args.begin(), args.end());
        assert(client.SendRequest({cmd, tx, request}) && host.ReadReply(reply));
        assert(reply.command == NoticeType && reply.id == 1 && reply.payload.size() > 8);
        assert(reply.payload[0] == (cmd == 211 ? 2 : 3));
        assert(std::equal(archive.begin(), archive.end(), reply.payload.begin() + 4));
        assert(host.SendRequest({141, 10, response}));
        ack(host, 10);
        notice(3, Wire([&](TStream& s) { s.Write32(tx); s.Write32(0); s.Write32(0); }));
        if (tx) ack(client, tx, expected);
    };
    hosted(211, 11, Wire([](TStream& s) { s.WriteString("host.cmpa"); }), {1}, {1});
    const auto selection = Wire([](TStream& s) { s.Write32(1); s.WriteKUID(asset); });
    hosted(195, 12, selection, selection, selection);
    hosted(195, 0, selection, {}, {});
    // A lost acknowledgement does not mean that the host didn't touch the archive.
    for (unsigned cmd : {195, 211}) {
        auto [standby, done] = ConnectClient(store, server, primary, 1);
        assert(standby.SendRequest({140, 14, {}}));
        ack(standby, 14);
        Body request = archive;
        const auto args = cmd == 195 ? selection : Wire([](TStream& s) { s.WriteString("lost.cmpa"); });
        request.insert(request.end(), args.begin(), args.end());
        assert(client.SendRequest({cmd, 15, request}) && host.ReadReply(reply));
        assert(reply.command == NoticeType && reply.id == 1 && !reply.payload.empty());
        assert(reply.payload.front() == (cmd == 195 ? 3 : 2));
        // Another connection can use the index while the archive operation is outstanding.
        auto [reader, read] = ConnectClient(store, server, primary, 0);
        assert(reader.SendRequest({190, 16, {}}));
        ack(reader, 16, Wire([&](TStream& s) { s.Write32(1); s.Write(archive.data(), 4); }));
        assert(reader.Disconnect() && !read.get());
        assert(host.Disconnect() && !b.get());
        ack(client, 15, cmd == 195 ? selection : Body{0});
        assert(standby.SendRequest({141, 17, {}}));
        ack(standby, 17);
        host = std::move(standby);
        b = std::move(done);
    }
    assert(client.SendRequest({196, 13, archive}));
    ack(client, 13);
    assert(client.Disconnect() && host.Disconnect() && !a.get() && !b.get());
}

void QueuedRead(AssetStore& store, const fs::path& primary)
{
    RpcServer server(store);
    auto [editor, a] = ConnectClient(store, server, primary, 1);
    auto [reader, b] = ConnectClient(store, server, primary, 1);
    // A main-queue acknowledgement proves the edit is already ahead of the read.
    const std::vector<uint8_t> from{22, 0, 0, 0, 1, 0, 0, 0}, to{21, 0, 0, 0, 1, 0, 0, 0};
    auto mapping = from;
    mapping.insert(mapping.end(), to.begin(), to.end());
    assert(editor.SendRequest({47, 1, mapping}) && editor.SendRequest({0, 2, {}}));
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
    while (!server.PumpMain()) {
        assert(std::chrono::steady_clock::now() < deadline);
        std::this_thread::yield();
    }
    Frame reply;
    assert(editor.ReadReply(reply) && reply.id == 2);
    std::unique_lock capture(store.EditGate());
    std::jthread worker([&](std::stop_token token) { server.RunWorker(token); });
    const std::vector<uint8_t> missing(8, 255);
    assert(reader.SendRequest({22, 3, missing}));
    assert(reader.ReadReply(reply) && reply.id == 3 && reply.payload == missing);
    assert(reader.SendRequest({27, 4, from}) && reader.ReadReply(reply) && reply.id == 4 && reply.payload == from);
    assert(reader.SendRequest({70, 5, std::vector<uint8_t>(8)}) && reader.ReadReply(reply) &&
           reply.id == 5 && reply.payload.empty());
    capture.unlock();
    assert(editor.ReadReply(reply) && reply.id == 1 && reply.payload.empty());
    assert(reader.SendRequest({27, 6, from}) && reader.ReadReply(reply) && reply.id == 6 && reply.payload == to);
    assert(editor.Disconnect() && reader.Disconnect() && !a.get() && !b.get());
}

void CancelEdit(AssetStore& store, const fs::path& primary, bool shutdown)
{
    using namespace std::chrono_literals;
    RpcServer server(store);
    auto [editor, a] = ConnectClient(store, server, primary, 1);
    auto [reader, b] = ConnectClient(store, server, primary, 1);
    const auto name = Wire([](TStream& s) { s.WriteKUID(asset); s.WriteString("Cancelled"); });
    const Body missing(8, 255);
    Frame reply;
    // Reader-side 141 fences admission. The editor's own read must stay behind its edit.
    assert(editor.SendRequest({53, 1, name}) && editor.SendRequest({22, 2, missing}));
    assert(editor.SendRequest({141, 3, {}}) && editor.ReadReply(reply) && reply.id == 3);
    std::lock_guard capture(store.EditGate());
    std::stop_source stop;
    auto worker = std::async(std::launch::async, &RpcServer::RunWorker, &server, stop.get_token());
    assert(reader.SendRequest({22, 4, missing}) && reader.ReadReply(reply));
    assert(reply.id == 4 && reply.payload == missing);
    if (shutdown) server.Shutdown();
    else {
        assert(editor.Disconnect() && reader.Disconnect());
        stop.request_stop();
    }
    assert(a.wait_for(2s) == std::future_status::ready && a.get() == 1);
    assert(b.wait_for(2s) == std::future_status::ready && !b.get());
    assert(worker.wait_for(2s) == std::future_status::ready);
    worker.get();
    assert(!server.HasClients() && store.Index().Find(asset)->text54.empty());
}

void Sessions(AssetStore& store, const fs::path& primary)
{
    RpcServer server(store, [](const fs::path&, bool) -> bool { std::abort(); }); // No launch expected.
    auto [helper, a] = ConnectClient(store, server, primary, 0);
    Frame reply;
    assert(helper.SendRequest({102, 1, std::vector<uint8_t>(8)}) && helper.ReadReply(reply));
    assert(!server.HasClients());
    auto [host, b] = ConnectClient(store, server, primary, 1);
    // The compiler can read its language before Ready, even on a counted connection.
    assert(host.SendRequest({102, 5, Body(8)}) && host.ReadReply(reply));
    assert(reply.id == 5 && reply.payload == Body({1, 0, 0, 0, 0}) && server.HasClients());
    assert(host.SendRequest({140, 2, {}}));
    server.Ready();
    assert(host.ReadReply(reply) && reply.id == 2 && server.HasClients());
    assert(helper.SendRequest({220, 3, {1}}) && helper.ReadReply(reply) && reply.id == 3);
    assert(!host.ReadReply(reply) && !b.get() && !server.HasClients());
    assert(helper.SendRequest({220, 4, {0, 0}}) && !helper.ReadReply(reply) && !a.get());
    std::lock_guard validating(store.Mutex());
    for (unsigned i = 0; i != 3; ++i) {
        auto [language, done] = ConnectClient(store, server, primary, 0);
        assert(language.SendRequest({102, 1, std::vector<uint8_t>(8)}) && language.ReadReply(reply));
        assert(language.Disconnect() && done.wait_for(std::chrono::seconds(2)) == std::future_status::ready);
        assert(!done.get());
    }
}

void Settings(AssetStore& store, const fs::path& primary)
{
    RpcServer server(store);
    auto [client, worker] = ConnectClient(store, server, primary, 0);
    unsigned serial = 0;
    auto call = [&](unsigned command, auto encode, auto check) {
        Jet::DynamicBuffer message;
        TBuffer stream(message);
        encode(stream);
        Frame reply;
        assert(client.SendRequest({command, ++serial, {message.data, message.data + message.size}}));
        assert(client.ReadReply(reply) && reply.command == ReplyType && reply.id == serial);
        Jet::DynamicBuffer data(reply.payload.data(), static_cast<unsigned>(reply.payload.size()), true);
        TBuffer input(data);
        check(input);
        assert(input.AtEnd() && !input.Failed());
    };
    const auto empty = [](TStream&) {};
    const auto key = [](TStream& s, const char* name) { s.WriteString("local-settings"); s.WriteString(name); };
    call(103, [&](TStream& s) { key(s, "label"); s.WriteString("green"); }, empty);
    call(105, [&](TStream& s) { key(s, "count"); s.Write32(0); }, empty);
    call(107, [&](TStream& s) { key(s, "id"); s.WriteKUID(asset); }, empty);
    assert(store.Dirty() == 0x40);
    {
        // TrainzUtil needs the language setting while its parent is validating under this lock.
        std::lock_guard validating(store.Mutex());
        call(102, [&](TStream& s) { key(s, "label"); }, [](TStream& s) { assert(s.ReadString() == "green"); });
    }
    call(103, [&](TStream& s) { key(s, "label"); s.WriteString("blue"); }, empty);
    call(102, [&](TStream& s) { key(s, "label"); }, [](TStream& s) { assert(s.ReadString() == "blue"); });
    assert(!server.Tick(10));
    Frame notice;
    assert(client.ReadReply(notice) && notice.command == NoticeType && !notice.id);
    assert((notice.payload == std::vector<uint8_t>{0x40, 0, 0, 0}));
    call(105, [&](TStream& s) { key(s, "counter"); s.Write32(42); }, empty);
    assert(!server.Tick(11));
    call(104, [&](TStream& s) { key(s, "count"); s.Write32(999); }, [](TStream& s) { assert(!s.Read32()); });
    assert(!server.Tick(15) && client.ReadReply(notice) && notice.command == NoticeType && !notice.id);
    assert((notice.payload == std::vector<uint8_t>{0x40, 0, 0, 0}));
    call(106, [&](TStream& s) { key(s, "id"); }, [](TStream& s) { assert(s.ReadKUID() == asset); });
    const auto generator = [](TStream& s) { s.WriteString("kuid-generator"); s.WriteString("base-kuid"); };
    const auto author = [&](KUID id, int expected) {
        call(106, generator, [&](TStream& s) { assert(s.ReadKUID() == id); });
        call(59, empty, [&](TStream& s) { assert(s.Read32() == unsigned(expected)); });
    };
    call(103, [&](TStream& s) { generator(s); s.WriteString("<kuid:31:99>"); }, empty);
    author({31, 99, 0}, 31);
    call(105, [&](TStream& s) { generator(s); s.Write32(73); }, empty);
    author({-1, 73, 127}, -1);
    call(103, [&](TStream& s) { generator(s); s.WriteString("none"); }, empty);
    author({-1, -1, 127}, -2);
    call(103, [&](TStream& s) { generator(s); s.WriteString("<kuid2:19:80:2>"); }, empty);
    author({19, 80, 2}, 19);
    const auto all = [](TStream& s) { s.Write32(0x67727570); s.Write("\0\0", 2); s.Write32(0); };
    for (const char* name : {"Ahead", "", "Again"}) {
        call(53, [&](TStream& s) { s.WriteKUID(asset); s.WriteString(name); }, empty);
        call(2, all, [&](TStream& s) {
            assert(s.Read32() == 2);
            assert((s.ReadKUID() == asset) == (*name != 0));
            assert((s.ReadKUID() == asset) == (*name == 0));
        });
    }
    const auto setByte = [&](unsigned command, uint8_t value) {
        call(command, [&](TStream& s) { s.WriteKUID(asset); s.Write(&value, 1); }, empty);
    };
    const auto* row = store.Index().Find(asset);
    call(53, [](TStream& s) { s.WriteKUID(asset); s.WriteString("Alpha||Beta"); }, empty);
    assert(HasToken(row->text58, "alpha") && HasToken(row->text58, "beta"));
    call(53, [](TStream& s) { s.WriteKUID(asset); s.WriteString("Again"); }, empty);
    const auto flags = row->flags[4];
    setByte(51, 2);
    assert(row->flags[4] == (flags | 1));
    setByte(51, flags & 1);
    assert(row->flags[4] == flags);
    setByte(50, 0);
    assert(row->rating == 255);
    setByte(55, 4);
    setByte(55, 6);
    assert(row->rating == 4);
    call(52, [](TStream& s) { s.WriteKUID(asset); s.WriteString("record"); }, empty);
    call(54, [](TStream& s) { s.WriteKUID(asset); s.WriteString("explicit"); }, empty);
    assert(row->text48 == "record" && row->text4c == "explicit" && row->text58.starts_with("explicit"));
    call(8, [](TStream& s) { s.Write32(150); }, empty);
    call(8, [](TStream& s) { s.Write32(100); }, empty);
    call(5, empty, [](TStream& s) { assert(s.Read32() == 150); });
    call(271, empty, [](TStream& s) { uint8_t ready; assert(s.Read(&ready, 1) == 1 && !ready); });
    assert(client.SendRequest({270, ++serial, {1}}));
    assert(client.ReadReply(notice) && notice.command == NoticeType && !notice.id);
    assert((notice.payload == std::vector<uint8_t>{0, 2, 0, 0}));
    Frame ack;
    assert(client.ReadReply(ack) && ack.command == ReplyType && ack.id == serial && ack.payload.empty());
    assert(client.Disconnect() && !worker.get());
    assert(!server.Stopping());  // Flag-zero helpers are not counted.
    assert(!Change(store, 103, [&](TStream& s) { key(s, "label"); s.Write32(8); s.Write("bad", 3); }));
    assert(!Change(store, 50, [](TStream& s) { s.WriteKUID(asset); }));
    assert(store.Index().settings.at({"local-settings", "label"}) == "blue");
    assert(store.Repair(100) && store.Index().tables.state == 150);
    assert(store.Repair(150) && !store.Index().tables.state);
}

void FutureIndex(const fs::path& root)
{
    const auto cache = root / "cache", base = root / "base";
    const auto primary = root / "assets.tdx", temp = cache / "assets.tdx", backup = cache / "assets.bku";
    assert(fs::create_directories(cache));
    Seed(primary, "Current");
    DependencyDatabase db;
    assert(db.Open((root / "assets.sql").string().c_str()));
    db.Close();
    const auto saved = Bytes(primary);
    auto future = saved;
    future[4] = 51;
    for (const auto& file : {temp, backup}) {
        std::ofstream(file, std::ios::binary).write(future.data(), future.size());
        AssetStore store(root);
        assert(store.Open(base) && store.Source() == IndexSource::Primary && !store.Dirty());
        Rating(store, true);
        assert(!store.Close() && store.Dirty());
        assert(Bytes(file) == future && Bytes(primary) == saved);
        assert(fs::remove(file));
    }
    // The complete temporary file wins, but rescue must not destroy an unreadable newer BKU.
    assert(fs::remove(primary));
    const auto ready = Bytes(temp);
    std::ofstream(backup, std::ios::binary).write(future.data(), future.size());
    {
        AssetStore store(root);
        assert(!store.Open(base) && !fs::exists(primary));
        assert(Bytes(temp) == ready && Bytes(backup) == future);
    }
    assert(fs::remove(backup));
    AssetStore store(root);
    assert(store.Open(base) && store.Source() == IndexSource::Temporary && store.Index().Find(asset)->rating == 5);
    assert(Bytes(backup) == ready && store.Close());
}

void SqlRecovery(const fs::path& root)
{
    const auto base = root / "base", cache = root / "cache", sql = root / "assets.sql";
    const auto primary = root / "assets.tdx", marker = cache / "assets.sql.rebuild";
    const auto rescue = cache / "assets.sql.invalid", seed = cache / "assets.sql.seed";
    assert(fs::create_directories(base) && fs::create_directory(cache));
    Seed(primary, "Primary");
    const auto saved = Bytes(primary);
    sqlite3* db = nullptr;
    const auto path = sql.u8string();
    assert(sqlite3_open(reinterpret_cast<const char*>(path.c_str()), &db) == SQLITE_OK);
    assert(sqlite3_exec(db, "CREATE TABLE TADDatabaseVersion (Version INT); INSERT INTO TADDatabaseVersion VALUES(1);"
                            "CREATE TABLE Dependencies (Parent BIGINT, Dependency BIGINT); INSERT INTO Dependencies VALUES(3,17)",
                        nullptr, nullptr, nullptr) == SQLITE_OK);
    assert(sqlite3_close(db) == SQLITE_OK);
    std::ofstream(rescue) << "previous";
    {
        AssetStore store(root);
        assert(!store.Open(base) && Bytes(rescue) == "previous" && Bytes(primary) == saved && !fs::exists(marker));
    }
    const auto legacy = Bytes(sql);
    assert(fs::remove(rescue));
    DependencyDatabase source;
    const KUID edge{9, 24, 1};
    assert(source.Open((base / "assets.sql").string().c_str()) && source.Replace(asset, {&edge, 1}));
    source.Close();
    const auto original = Bytes(base / "assets.sql");
    // A copy of the main file alone is not a closed snapshot while a WAL exists.
    std::ofstream(base / "assets.sql-wal") << "busy";
    {
        AssetStore store(root);
        assert(!store.Open(base) && !fs::exists(sql) && fs::exists(marker) && Bytes(rescue) == legacy);
        assert(Bytes(primary) == saved && Bytes(base / "assets.sql-wal") == "busy");
    }
    assert(fs::remove(base / "assets.sql-wal"));
    std::ofstream(seed) << "interrupted copy";
    for (bool cold : {true, false}) {
        AssetStore store(root);
        assert(store.Open(base) && !store.Dirty() && store.Index().tables.state == 100);
        assert(!fs::exists(marker) && !fs::exists(seed) && Bytes(rescue) == legacy);
        std::vector<KUID> edges;
        assert(store.Index().dependencies->Forward(asset, edges) && edges == std::vector<KUID>{edge});
        assert(store.Close() && Bytes(base / "assets.sql") == original);
        if (cold) assert(Bytes(cache / "assets.bku") == saved);
    }
}

fs::path InterruptedRoot(DWORD pid)
{
    return fs::temp_directory_path() / ("Trainz-interrupted-" + std::to_string(pid));
}

// Run in a child so neither the store destructor nor SQLite close can mask a lost generation.
void InterruptInstall()
{
    const auto root = InterruptedRoot(GetCurrentProcessId()), source = root / "incoming";
    assert(fs::create_directory(root) && fs::create_directory(source));
    AssetIndex index;
    auto& builtin = index.records.emplace_back();
    builtin.id = asset;
    builtin.text50 = "Before";
    builtin.text60 = "hash-14\\kuid 1 21";
    builtin.text64 = "builtin\\ts12a";
    builtin.flags[4] = 0xc0;
    builtin.flags[12] = 8;
    assert(WriteIndex(root / "assets.tdx", index));
    DependencyDatabase db;
    assert(db.Open((root / "assets.sql").string().c_str()));
    const KUID edge{9, 24, 1};
    assert(db.Replace(asset, {&edge, 1}));
    db.Close();
    std::ofstream(source / "config.txt") << "kuid <kuid:1:22>\nkind \"library\"\ncategory-class \"YL\"\n"
        "trainz-build 3.3\nusername \"Installed\"\nkuid-table { part <kuid:1:21> }\n";
    AssetStore store(root);
    assert(store.Open(root / "base") && !store.Dirty());
    KUID id;
    assert(store.Install(source, id) && (id == KUID{1, 22, 0}) && store.Dirty());
    const auto edit = root / "editing/imported";
    assert(fs::create_directories(edit));
    std::ofstream(edit / "config.txt") << "kuid <kuid:1:21>\nkind \"library\"\ntrainz-build 3.3\n"
        "username \"Draft\"\nkuid-table { part <kuid:1:22> }\n";
    assert(store.AdoptEdit(asset, "editing\\imported"));
    std::_Exit(87);
}

void InterruptedInstall()
{
    wchar_t exe[MAX_PATH];
    const auto size = GetModuleFileNameW(nullptr, exe, MAX_PATH);
    assert(size && size < MAX_PATH);
    auto command = std::wstring(L"\"") + exe + L"\" --interrupt-install";
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    assert(CreateProcessW(exe, command.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
                          nullptr, nullptr, &startup, &process));
    CloseHandle(process.hThread);
    DWORD code;
    assert(WaitForSingleObject(process.hProcess, 15000) == WAIT_OBJECT_0);
    assert(GetExitCodeProcess(process.hProcess, &code) && code == 87);
    CloseHandle(process.hProcess);
    const auto root = InterruptedRoot(process.dwProcessId), marker = root / "cache/assets.sql.rebuild";
    const auto primary = root / "assets.tdx", base = root / "base";
    const KUID installed{1, 22, 0};
    AssetIndex image;
    assert(fs::exists(marker) && ReadIndex(primary, image) && !image.Find(installed));
    assert(image.Find(asset)->text5c.empty());
    auto checkDraft = [&](const AssetIndex& index) {
        const auto* row = index.Find(asset);
        assert(row && row->text5c == "editing\\imported" && row->text50 == "Before" && row->text68.empty());
        assert(row->text64 == "builtin\\ts12a" && row->text60 == "hash-14\\kuid 1 21");
        assert(fs::exists(root / row->text5c / "config.txt"));
        std::vector<KUID> edges;
        assert(index.dependencies->Forward(asset, edges) && (edges == std::vector<KUID>{{9, 24, 1}}));
    };
    const auto old = Bytes(primary);
    {
        AssetStore store(root);
        assert(store.Open(base) && store.Source() == IndexSource::Primary && !store.Dirty());
        checkDraft(store.Index());
        const auto* row = store.Index().Find(installed);
        assert(row && row->text50 == "Installed" && fs::exists(store.Directory(installed) / "config.chump"));
        assert(!fs::exists(marker) && Bytes(root / "cache/assets.bku") == old);
        std::vector<KUID> edges;
        assert(store.Index().dependencies->Forward(installed, edges) && edges == std::vector<KUID>{asset});
        assert(ReadIndex(primary, image) && image.Find(installed)->text50 == row->text50);
        assert(image.Find(asset)->text5c == "editing\\imported");
        // Failure to reserve recovery state must precede any file or SQL mutation.
        assert(fs::create_directory(marker));
        assert(!store.Remove(installed) && fs::exists(store.Directory(installed)) && !store.Dirty());
        assert(fs::remove(marker));
        assert(store.Remove(installed) && fs::exists(marker));
        assert(fs::create_directory(root / "cache/assets.tdx"));
        assert(!store.Close() && store.Dirty() && fs::exists(marker));
        assert(fs::remove(root / "cache/assets.tdx"));
    }
    {
        AssetStore store(root);
        assert(store.Open(base) && !store.Dirty() && !fs::exists(marker));
        checkDraft(store.Index());
        assert(!IsInstalled(*store.Index().Find(installed)));
        std::vector<KUID> edges;
        assert(store.Index().dependencies->Forward(installed, edges) && edges.empty());
        assert(store.Revert(asset) && fs::exists(marker));
        // Inject the disconnected state after an uncertain SQL rollback.
        const_cast<DependencyDatabase*>(store.Index().dependencies)->Close();
        assert(!store.Flush() && fs::exists(marker));
        assert(!store.Close() && fs::exists(marker));
    }
    {
        AssetStore store(root);
        assert(store.Open(base) && !fs::exists(marker) && store.Index().Find(asset)->text5c.empty());
        assert(store.Close());
    }
    fs::remove_all(root);
}

void Exercise(const fs::path& root, const fs::path& base)
{
    const auto primary = root / "assets.tdx", backup = root / "cache/assets.bku", temp = root / "cache/assets.tdx";
    Seed(base / "assets.tdx", "Prebuilt");
    Seed(primary, "Warm");
    WriteRepairArchive(base.parent_path() / "builtin/ts12a.ja", "hash-14\\kuid 1 21", asset);
    DependencyDatabase db;
    assert(db.Open((root / "assets.sql").string().c_str()));
    db.Close();
    auto previous = Bytes(primary);
    {
        // A valid but inaccessible primary must not be replaced by prebuilt data.
        HANDLE file = CreateFileW(primary.c_str(), GENERIC_READ, FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
        assert(file != INVALID_HANDLE_VALUE);
        AssetStore store(root);
        assert(!store.Open(base));
        CloseHandle(file);
        assert(Bytes(primary) == previous && !fs::exists(backup));
    }
    // Cases A and B: save after an edit, reopen and rotate exactly the preceding generation.
    for (bool first : {true, false}) {
        AssetStore store(root);
        assert(store.Open(base) && store.Source() == IndexSource::Primary && !store.Dirty());
        AssetStore duplicate(root);
        assert(!duplicate.Open(base));
        fs::path result;
        assert(store.PrivatePath("cache/incoming.cdp", result) && result == root / "cache/incoming.cdp");
        assert(store.PrivatePath((root / "incoming.cmpa").string(), result) && result == root / "incoming.cmpa");
        for (auto name : {"../outside", "cache/../a", "C:x", "\\\\server\\share", "cache/nul.txt", "a:stream",
                          "cache/AUX", "foo.", "foo ", "assets.TDX", "cache/assets.bku", "assets.sql-wal"})
            assert(!store.PrivatePath(name, result));
        assert(!store.PrivatePath(base.string(), result));
        fs::create_hard_link(primary, root / "other");
        assert(!store.PrivatePath("other", result));
        fs::remove(root / "other");
        assert(!store.Tick(10));
        if (first) Settings(store, primary);
        else {
            assert(store.Index().generatorAuthor == 19 && store.Index().displayOrder.front()->id == asset);
            assert((store.Index().tables.ReadKUID("kuid-generator", "base-kuid") == KUID{19, 80, 2}));
            assert(store.Index().settings.at({"local-settings", "label"}) == "blue");
            assert(store.Index().tables.ReadWord("local-settings", "count", 3) == 0);
            assert(store.Index().tables.ReadKUID("local-settings", "id") == asset);
            assert(Change(store, 105, [](TStream& s) { s.WriteString("local-settings"); s.WriteString("count"); s.Write32(0); }));
            assert(!store.Dirty());
        }
        Rating(store, first);
        assert(Bytes(primary) == previous && !fs::exists(temp));
        assert(Change(store, 55, [](TStream& s) { s.WriteKUID(asset); s.Write("\6", 1); }));
        assert(store.Index().Find(asset)->rating == (first ? 5 : 255));
        if (first) assert(!store.Tick(30) && store.Tick(30.1f) && store.Flush() && !store.Dirty());
        assert(store.Close() && Bytes(backup) == previous && !fs::exists(temp));
        previous = Bytes(primary);
    }
    fs::remove(primary);
    previous = Bytes(backup);
    {
        AssetStore store(root);
        assert(store.Open(base) && store.Source() == IndexSource::Backup);
        assert(Bytes(backup) == previous && fs::exists(primary) && store.Index().tables.state == 100);
        previous = Bytes(primary);
        Rating(store, false);
        assert(store.Close() && Bytes(backup) == previous);
    }
    // Interrupted after unlink, before rename. The fully written cache wins over the older BKU.
    fs::rename(primary, temp);
    previous = Bytes(temp);
    {
        AssetStore store(root);
        assert(store.Open(base) && store.Source() == IndexSource::Temporary);
        assert(store.Index().tables.state == 100);
        assert(store.Index().Find(asset)->rating == 255 && Bytes(backup) == previous && !fs::exists(temp));
        assert(store.Close());
    }
    fs::resize_file(primary, 17);
    std::ofstream(temp, std::ios::binary) << "short write";
    {
        AssetStore store(root);
        assert(store.Open(base) && store.Source() == IndexSource::Backup && Bytes(backup) == previous);
        Rating(store, true);
        assert(fs::create_directory(temp));
        assert(!store.Flush() && store.Dirty() && fs::is_regular_file(backup));
        assert(fs::remove(temp));
        // Force publication failure using a real file lock, then retry after releasing it.
        HANDLE file = CreateFileW(primary.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        assert(file != INVALID_HANDLE_VALUE);
        assert(!store.Flush() && store.Dirty() && fs::exists(temp) && Bytes(backup) == previous);
        CloseHandle(file);
        assert(store.Flush() && !store.Dirty() && store.Close());
        AssetIndex reopened;
        assert(ReadIndex(primary, reopened) && reopened.Find(asset)->rating == 5);
    }
    fs::remove(backup);
    std::fstream(primary, std::ios::in | std::ios::out | std::ios::binary).put('!');
    {
        AssetStore store(root);
        assert(store.Open(base) && store.Source() == IndexSource::Prebuilt);
        assert(store.Index().tables.state == 150);
        assert(store.Index().Find(asset)->text50 == "Prebuilt" && store.Close());
    }
    fs::create_hard_link(primary, backup);
    {
        AssetStore store(root);
        assert(!store.Open(base) && fs::equivalent(primary, backup));
    }
    fs::remove(backup);
    fs::remove(primary);
    fs::remove(base / "assets.tdx");
    assert(fs::remove(base.parent_path() / "builtin/ts12a.ja"));
    {
        AssetStore store(root);
        assert(!store.Open(base) && !fs::exists(primary));
    }
    const auto package = root / "local/hash-14/kuid 1 21";
    fs::create_directories(package);
    std::ofstream(package / "config.txt") << "kuid <kuid:1:21>\nkind \"library\"\ncategory-class \"YL\"\n"
        "trainz-build 3.3\nusername \"Rescue\"\nkuid-table\n{\n  part <kuid:1:23>\n}\n";
    {
        AssetStore store(root);
        assert(store.Open(base) && store.Source() == IndexSource::None && store.Index().Find(asset)->text50 == "Rescue");
        assert(store.Repair(150) && store.Close());
    }
    {
        AssetStore store(root);
        assert(store.Open(base) && !store.Dirty() && store.Index().Find(asset)->text50 == "Rescue");
        fs::path edit;
        assert(store.Edit(asset, edit) && store.Revert(asset) && store.Close());
    }
    // A normal reopen trusts the index; a requested repair still discovers new files.
    const auto external = root / "local/hash-17/kuid 1 22";
    fs::create_directories(external);
    std::ofstream(external / "config.txt") << "kuid <kuid:1:22>\nkind \"library\"\ncategory-class \"YL\"\n"
        "trainz-build 3.3\nusername \"Added outside the service\"\n";
    {
        AssetStore store(root);
        constexpr KUID added{1, 22, 0};
        assert(store.Open(base) && !store.Index().Find(added) && !store.Dirty());
        ValidationReport(store, primary);
        assert(store.Repair(100) && store.Index().Find(added) && store.Close());
    }
    fs::remove(root / "assets.sql");
    const auto failed = root / "local/hash-17/kuid 1 22";
    fs::create_directories(failed);
    std::ofstream(failed / "config.txt") << "kuid <kuid:1:23>\n";
    {
        AssetStore store(root);
        assert(!store.Open(base) && fs::exists(root / "assets.sql") && fs::exists(root / "cache/assets.sql.rebuild"));
    }
    // Force an incomplete schema-v2 database regardless of directory iteration order.
    assert(db.Open((root / "assets.sql").string().c_str()) && db.Replace(asset, {}));
    db.Close();
    fs::remove_all(failed);
    // SQL is writable but the last good primary cannot be rotated after the forced scan.
    const auto beforeRebuild = Bytes(primary);
    const auto marker = root / "cache/assets.sql.rebuild";
    constexpr KUID removed{1, 22, 0};
    {
        AssetStore store(root);
        HANDLE file = CreateFileW(primary.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        assert(file != INVALID_HANDLE_VALUE);
        assert(!store.Open(base) && store.Source() == IndexSource::Primary && store.Dirty());
        CloseHandle(file);
        assert(fs::exists(marker) && Bytes(primary) == beforeRebuild);
        AssetIndex staged;
        assert(ReadIndex(temp, staged) && !IsInstalled(*staged.Find(removed)));
    }
    {
        AssetStore store(root);
        assert(store.Open(base) && store.Source() == IndexSource::Primary && store.Index().tables.state == 100);
        assert(!fs::exists(marker) && !store.Dirty() && !fs::exists(temp) && Bytes(backup) == beforeRebuild);
        AssetIndex published;
        assert(ReadIndex(primary, published) && !IsInstalled(*published.Find(removed)));
        assert(published.tables.state == 100 && !IsInstalled(*store.Index().Find(removed)));
        std::vector<KUID> edges;
        assert(store.Index().dependencies->Forward(asset, edges) && (edges == std::vector<KUID>{{1, 23, 0}}));
        assert(store.Index().Find(asset)->text50 == "Rescue" && store.Close());
    }
    {
        AssetStore store(root);
        assert(store.Open(base) && !store.Dirty() && !IsInstalled(*store.Index().Find(removed)));
        std::vector<KUID> edges;
        assert(store.Index().dependencies->Forward(asset, edges) && (edges == std::vector<KUID>{{1, 23, 0}}));
        assert(store.Close());
    }
    // Failure at shutdown must not acknowledge the mutation or hide the last good primary.
    const auto rescued = Bytes(primary);
    {
        AssetStore store(root);
        assert(store.Open(base));
        Rating(store, true);
        assert(fs::create_directory(temp) && !store.Close() && store.Dirty());
        assert(!store.Invalidate(asset) && Bytes(primary) == rescued);
        fs::remove(temp);
    }
    {
        AssetStore store(root);
        assert(store.Open(base) && store.Source() == IndexSource::Primary);
        Sessions(store, primary);
        QueuedRead(store, primary);
        CancelEdit(store, primary, false);
        CancelEdit(store, primary, true);
        RequestBoundaries(store, primary);
        RemoteNotices(store, primary);
        assert(store.Index().Find(asset)->text50 == "Rescue" && store.Close());
    }
}
// Optional real ENOSPC run. Only use an empty disposable volume smaller than the image.
void DiskFull(const fs::path& volume)
{
    wchar_t label[MAX_PATH + 1];
    assert(volume == volume.root_path() &&
           GetVolumeInformationW(volume.c_str(), label, MAX_PATH + 1, nullptr, nullptr, nullptr, nullptr, 0) &&
           std::wstring_view(label) == L"TrainzTest");
    const auto space = fs::space(volume);
    const auto free = space.available;
    assert(free >= 8 * 1024 * 1024 && space.capacity <= 96 * 1024 * 1024);
    const auto root = volume / ("full-" + std::to_string(GetCurrentProcessId()));
    assert(fs::create_directory(root));
    const auto primary = root / "assets.tdx";
    Seed(primary, "Before");
    DependencyDatabase db;
    assert(db.Open((root / "assets.sql").string().c_str()));
    db.Close();
    const auto before = Bytes(primary);
    {
        AssetStore store(root);
        assert(store.Open(root));
        auto& rows = store.MutableIndex().records;
        const auto count = free / 60000 + 32;
        for (size_t i = 0; i < count; ++i) {
            auto& row = rows.emplace_back();
            row.id = {22, int(i), 0};
            row.text50.assign(60000, 'x');
        }
        assert(store.MarkDirty(1));
        assert(!store.Flush() && store.Dirty() && Bytes(primary) == before);
        assert(!fs::exists(root / "cache/assets.tdx"));
        rows.resize(1);
        Rating(store, true);
        assert(store.Flush() && !store.Dirty() && store.Close());
    }
    AssetIndex recovered;
    assert(ReadIndex(primary, recovered) && recovered.Find(asset)->rating == 5);
    assert(Bytes(root / "cache/assets.bku") == before);
    fs::remove_all(root);
    std::puts("Disk full: previous image retained, retry and reopen passed");
}


// A real profile is read only. Only a copied SQL file is opened for writes.
void Scan(const fs::path& source, const fs::path& work, const fs::path& prebuilt)
{
    AssetIndex index;
    assert(ReadIndex(source / "assets.tdx", index));
    const auto sql = work / "scan.sql";
    assert(fs::copy_file(source / "assets.sql", sql));
    DependencyDatabase db;
    assert(db.Open(sql.string().c_str()));
    LocalPackages files(source, index, db);
    const auto count = index.records.size();
    if (!files.Scan()) {
        for (auto& message : files.Diagnostics().errors) std::fprintf(stderr, "%s\n", message.c_str());
        assert(false);
    }
    std::printf("Scan: %zu records, refreshed: %d\n", index.records.size(), files.Changed());
    assert(index.records.size() == count && files.Scan() && !files.Changed());
    if (prebuilt.empty()) return;
    index = AssetIndex{};
    assert(ReadIndex(prebuilt / "assets.tdx", index));
    db.Close();
    assert(fs::copy_file(prebuilt / "assets.sql", sql, fs::copy_options::overwrite_existing));
    assert(db.Open(sql.string().c_str()));
    if (!files.Scan(true)) {
        for (auto& message : files.Diagnostics().errors) std::fprintf(stderr, "%s\n", message.c_str());
        assert(false);
    }
    unsigned installed = 0;
    for (const auto& row : index.records)
        if (!row.text68.empty() || row.text64 == "original") ++installed;
    std::printf("Cold: %u packages, %zu records\n", installed, index.records.size());
    assert(installed == 2231 && index.records.size() == 288016 && files.Scan() && !files.Changed());
    const auto recovered = work / "cold.tdx";
    assert(WriteIndex(recovered, index));
    index = AssetIndex{};
    assert(ReadIndex(recovered, index) && files.Scan() && !files.Changed());
}
} // namespace

int main(int argc, char** argv)
{
    assert(argc >= 1 && argc <= 3);
    if (argc == 2 && std::string_view(argv[1]) == "--interrupt-install") InterruptInstall();
    if (argc == 3 && std::string_view(argv[1]) == "--full") {
        DiskFull(fs::absolute(argv[2]));
        return 0;
    }
    const auto dir = fs::temp_directory_path() / ("Trainz-store-" + std::to_string(GetCurrentProcessId()));
    assert(fs::create_directory(dir) && fs::create_directory(dir / "private") && fs::create_directory(dir / "base"));
    WarmBuiltinEdit(dir / "draft", dir / "base");
    DependentCaches();
    FutureIndex(dir / "future");
    SqlRecovery(dir / "legacy");
    InterruptedInstall();
    BackgroundValidation(dir / "background", dir / "base");
    ValidationOrder(dir / "order", dir / "base");
    IdleValidation(dir / "idle", dir / "base");
    Exercise(dir / "private", dir / "base");
    if (argc >= 2) Scan(fs::absolute(argv[1]), dir, argc == 3 ? fs::absolute(argv[2]) : fs::path{});
    fs::remove_all(dir);
    std::puts("Store: A/B/C, interrupted replacement, locked files, corrupt index, lost backup, rebuild and restart passed");
}
