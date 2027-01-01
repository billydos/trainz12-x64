// Optional: <assets.tdx> [<closed assets.sql> <stock capture>]. Only the private SQL copy is opened.
#undef NDEBUG
#include "RpcLab.h"
#include "../DependencyDatabase.h"
#include "../IndexReader.h"
#include "Stream.h"

#include <algorithm>
#include <cstdio>
#include <fstream>

namespace {
using namespace Trainz;
namespace fs = std::filesystem;

void ReplaySession(Lab& lab, RpcServer& server, const fs::path& capture, unsigned flag)
{
    auto [client, peer] = lab.Pair(flag);
    assert(client.SetTimeout(30000) && peer.SetTimeout(30000));
    auto worker = std::async(std::launch::async, [&] { return server.Serve(std::move(peer)); });
    std::ifstream file(capture, std::ios::binary);
    unsigned id = 0, failed = 0;
    while (file.peek() != EOF) {
        unsigned header[3];
        assert(file.read(reinterpret_cast<char*>(header), sizeof(header)));
        assert(header[1] <= 64 * 1024 * 1024 && header[2] <= 64 * 1024 * 1024);
        Frame request{header[0], ++id, {}}, reply;
        request.payload.resize(header[1]);
        std::vector<uint8_t> expected(header[2]);
        assert(file.read(reinterpret_cast<char*>(request.payload.data()), header[1]));
        assert(file.read(reinterpret_cast<char*>(expected.data()), header[2]));
        assert(client.SendRequest(request) && client.ReadReply(reply));
        assert(reply.id == id && reply.command == ReplyType);
        const auto& actual = reply.payload;
        const auto diff = std::mismatch(expected.begin(), expected.end(), actual.begin(), actual.end());
        if (diff.first == expected.end() && diff.second == actual.end()) continue;
        ++failed;
        std::fprintf(stderr, "#%u command %u: expected %zu bytes, received %zu, first difference at %td\n",
                     id, request.command, expected.size(), actual.size(), diff.first - expected.begin());
    }
    assert(file.eof() && id && client.Disconnect() && !worker.get());
    std::printf("Stock replay (session %u): %u/%u matched\n", flag, id - failed, id);
    assert(!failed);
}

void Replay(AssetIndex& index, const fs::path& source, const fs::path& capture)
{
    Lab lab;
    const auto copy = fs::path(lab.directory) / "assets.sql";
    for (auto suffix : {"", "-wal", "-shm", "-journal"}) {
        const auto path = fs::path(source) += suffix;
        if (!*suffix || fs::exists(path)) assert(fs::copy_file(path, fs::path(copy) += suffix));
    }
    DependencyDatabase db;
    const auto utf8 = copy.u8string();
    assert(db.Open(reinterpret_cast<const char*>(utf8.c_str())));
    index.dependencies = &db;
    RpcServer server(index);
    ReplaySession(lab, server, capture, 0);
    {
        std::jthread queue([&](std::stop_token stop) { server.RunWorker(stop); });
        ReplaySession(lab, server, capture, 1);
    }
    index.dependencies = nullptr;
    db.Close();
    for (auto suffix : {"", "-wal", "-shm", "-journal"}) fs::remove(fs::path(copy) += suffix);
}

void Records()
{
    // Uniform, nonzero flag bytes expose every field boundary and the pre-44 rating override.
    for (unsigned v = 20; v <= 50; ++v) {
        if (v == 37) continue;
        Jet::DynamicBuffer data;
        TBuffer io(data);
        constexpr KUID first{4, 17, 3}, second{-2, 17, 127};
        io.WriteKUID(first);
        for (auto text : {"LOCO;ACTV", "Steam", "US", "1930s", "engine", "", "AbC/Def/", "original", ""})
            io.WriteString(text);
        io.WriteKUID(second);
        const unsigned flags = 17 + 2 * (v >= 23) + (v >= 28) + 2 * (v >= 29) + (v >= 33) +
                               (v >= 43) - (v >= 44) + 2 * (v >= 45) + (v >= 46);
        for (unsigned i = 0; i < flags; ++i) io.Write("\3", 1);
        io.Write32(123); io.Write32(0x40600000); io.Write("\2", 1);
        io.Write32(4); io.Write32(0); io.Write32(5); io.Write32(1);
        if (v >= 48) { io.Write32(6); io.Write32(0); }
        io.WriteString("tail"); io.WriteString("Local, Steam (STEAM)");
        if (v >= 21) io.Write32(456);
        if (v == 50) io.Write("", 1);
        io.Seek(0);
        AssetRecord r;
        assert(ReadAssetRecord(io, v, r) && io.AtEnd());
        assert(r.id == first && r.linked == second && r.text60 == "abc\\def");
        assert(r.word0c == 123 && r.build == 3.5f && r.rating == (v < 44 ? 5 : 2));
        assert(r.value30 == 4 && r.value38 == 0x100000005ull && r.value40 == (v >= 48 ? 6 : 0));
        assert(r.word10 == (v >= 21 ? 456u : 0u) && r.text48 == "tail");
        assert(r.flags[4] == 0x7f && (r.flags[5] & 1) == (v < 50) && (r.flags[5] & 0x80));
        assert(r.flags[8] == (v >= 23) && r.flags[13] == (v >= 33));
        r.BuildSearchText();
        assert(r.text58 == "engine;local;steam;interactive;locomotive");
        if (v == 50) {
            for (unsigned n = 0; n < data.size; ++n) {
                Jet::DynamicBuffer prefix(data.data, n, true);
                TBuffer shortInput(prefix);
                AssetRecord partial;
                assert(!ReadAssetRecord(shortInput, v, partial));
            }
        }
    }
}
}  // namespace

int main(int argc, char** argv)
{
    assert(argc == 1 || argc == 2 || argc == 4);
    Records();
    if (argc > 1) {
        AssetIndex index;
        assert(ReadIndex(argv[1], index));
        std::printf("%zu records, %zu/%zu mappings, %zu archives, build %u\n", index.records.size(),
                    index.mappings.size(), index.secondaryMappings.size(), index.tables.archives.size(), index.tables.build);
        if (argc == 4) Replay(index, argv[2], argv[3]);
    }
    std::puts("Index: OK");
}
