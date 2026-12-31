#include "AssetStore.h"
#include "RpcServer.h"

#include <windows.h>
#include <cstdio>
#include <future>

namespace {
using namespace Trainz;
namespace fs = std::filesystem;

// Only the explicit, disposable lab tree may become a writable database owner.
bool LabRoot(fs::path& game)
{
    wchar_t image[MAX_PATH], expected[MAX_PATH];
    const DWORD size = GetModuleFileNameW(nullptr, image, MAX_PATH);
    const DWORD length = GetEnvironmentVariableW(L"TRAINZ_TAD_LAB", expected, MAX_PATH);
    if (!size || size >= MAX_PATH || !length || length >= MAX_PATH) return false;
    game = fs::path(image).parent_path().parent_path();
    if (!game.is_absolute() || game.root_name().native().size() != 2 || _wcsicmp(expected, game.c_str()) ||
        game.filename() != "game" || game.parent_path().filename() != "game61388" ||
        game.parent_path().parent_path().filename() != ".scratch") return false;
    for (fs::path p = image; p != p.root_path(); p = p.parent_path())
        if (GetFileAttributesW(p.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT) return false;
    return !(GetFileAttributesW((game / "prebuilt").c_str()) & FILE_ATTRIBUTE_REPARSE_POINT);
}

void Serve(AssetStore& store)
{
    RpcServer server(store);
    std::jthread worker([&](std::stop_token stop) { server.RunWorker(stop); });
    std::vector<std::future<size_t>> clients;
    const auto start = GetTickCount64();
    auto lastActive = start;
    std::fprintf(stderr, "ready port=%u records=%zu\n", store.Endpoint().Port(), store.Index().records.size());
    while (!server.Stopping()) {
        if (auto client = store.Endpoint().Accept(10)) {
            clients.emplace_back(std::async(std::launch::async, &RpcServer::Serve, &server, std::move(client)));
            std::fprintf(stderr, "connected clients=%zu\n", clients.size());
        }
        const auto now = GetTickCount64();
        if (!clients.empty()) lastActive = now;
        else if (now - lastActive > 10000) break; // 465D8D: ten seconds without clients
        std::erase_if(clients, [](auto& task) {
            if (task.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return false;
            std::fprintf(stderr, "disconnected cancelled=%zu\n", task.get());
            return true;
        });
        server.PumpMain();
        server.Tick(static_cast<float>(now - start) / 1000);
    }
    server.Shutdown();
    for (auto& task : clients) task.get();
}
} // namespace

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int)
{
    fs::path game;
    if (!LabRoot(game)) return 2;
    const auto log = game / "bin" / ("tad-" + std::to_string(GetCurrentProcessId()) + ".log");
    FILE* file;
    if (_wfreopen_s(&file, log.c_str(), L"wx", stderr)) return 3;
    std::setvbuf(file, nullptr, _IONBF, 0);
    AssetStore store(game / "UserData");
    if (!store.Open(game / "prebuilt")) {
        std::fputs("open failed\n", stderr);
        return 4;
    }
    Serve(store);
    if (!store.Close()) {
        std::fputs("save failed\n", stderr);
        return 5;
    }
    std::fputs("database closed\n", stderr);
    return 0;
}
