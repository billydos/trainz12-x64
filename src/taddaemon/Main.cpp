#include "AssetStore.h"
#include "LocalScript.h"
#include "RpcServer.h"

#include <windows.h>
#include <cstdio>
#include <future>
#include <fstream>
#include <vector>

namespace {
using namespace Trainz;
namespace fs = std::filesystem;

#ifdef TAD_PORTABLE
bool SupportedGame(const fs::path& exe)
{
    if (GetFileAttributesW(exe.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT) return false;
    const DWORD size = GetFileVersionInfoSizeW(exe.c_str(), nullptr);
    if (!size) return false;
    std::vector<BYTE> data(size);
    void* root = nullptr;
    UINT bytes = 0;
    if (!GetFileVersionInfoW(exe.c_str(), 0, size, data.data()) ||
        !VerQueryValueW(data.data(), L"\\", &root, &bytes) || bytes < sizeof(VS_FIXEDFILEINFO)) return false;
    const auto& version = *static_cast<const VS_FIXEDFILEINFO*>(root);
    return version.dwSignature == VS_FFI_SIGNATURE && version.dwFileVersionMS == MAKELONG(5, 1) &&
           version.dwFileVersionLS == MAKELONG(61388, 0);
}
#endif

bool GameRoot(fs::path& game)
{
    wchar_t image[MAX_PATH];
    const DWORD size = GetModuleFileNameW(nullptr, image, MAX_PATH);
    if (!size || size >= MAX_PATH) return false;
    const fs::path executable(image);
    if (_wcsicmp(executable.filename().c_str(), L"TADDaemon.exe")) return false;
    const auto bin = executable.parent_path();
    game = bin.parent_path();
    if (!game.is_absolute() || game.root_name().native().size() != 2 || _wcsicmp(bin.filename().c_str(), L"bin"))
        return false;
    for (auto p = executable; p != p.root_path(); p = p.parent_path())
        if (GetFileAttributesW(p.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT) return false;
#ifdef TAD_PORTABLE
    if (!SupportedGame(bin / "trainz.exe")) return false;
#else
    wchar_t expected[MAX_PATH];
    const DWORD length = GetEnvironmentVariableW(L"TRAINZ_TAD_LAB", expected, MAX_PATH);
    if (!length || length >= MAX_PATH || _wcsicmp(expected, game.c_str()) ||
        game.filename() != "game" || game.parent_path().filename() != "game61388" ||
        game.parent_path().parent_path().filename() != ".scratch") return false;
#endif
    const auto flags = GetFileAttributesW((game / "prebuilt").c_str());
    return (flags & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)) == FILE_ATTRIBUTE_DIRECTORY;
}

HANDLE StartUtil(const fs::path& game, std::wstring arguments, const fs::path& cwd, int hostShow = -1)
{
    const auto exe = game / "bin/TrainzUtil.exe";
    if (GetFileAttributesW(exe.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT) return nullptr;
    std::wstring command = L"\"" + exe.native() + L"\" " + arguments + L" -notadclient -nostarttaddaemon";
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    if (hostShow >= 0) {
        startup.dwFlags = STARTF_USESHOWWINDOW;
        startup.wShowWindow = static_cast<WORD>(hostShow);
    }
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, FALSE,
                        hostShow >= 0 ? CREATE_NEW_CONSOLE : CREATE_NO_WINDOW,
                        nullptr, cwd.c_str(), &startup, &process)) return nullptr;
    CloseHandle(process.hThread);
    return process.hProcess;
}

bool FinishUtil(HANDLE process, DWORD timeout)
{
    if (!process) return false;
    DWORD code;
    const auto wait = WaitForSingleObject(process, timeout);
    if (wait == WAIT_TIMEOUT && TerminateProcess(process, ERROR_TIMEOUT))
        WaitForSingleObject(process, INFINITE);
    const bool success = wait == WAIT_OBJECT_0 && GetExitCodeProcess(process, &code) && !code;
    CloseHandle(process);
    return success;
}

HANDLE host;

bool StartHost(const fs::path& game, bool minimized)
{
    // The idle disconnect may still be unwinding when the next request arrives.
    if (host) {
        const bool closed = FinishUtil(host, 10000);
        host = nullptr;
        if (!closed) return false;
    }
    // 459F22 -> 47B3B5: launch flags 3 and 1 select hidden and minimized without activation.
    const int show = minimized ? SW_SHOWMINNOACTIVE : SW_HIDE;
    host = StartUtil(game, L"tadcommandhost -jetlog", game, show);
    if (host) std::fprintf(stderr, "command host pid=%lu show=%d\n", GetProcessId(host), show);
    return host != nullptr;
}

bool Compile(const fs::path& root, std::span<const ScriptSource> sources, LocalConfig& config)
{
    // Compile by leaf: TrainzUtil embeds its argument in the bytecode.
    const auto work = root / "cache" / ("compile-" + std::to_string(GetCurrentProcessId()));
    std::error_code ec;
    if (!fs::create_directory(work, ec)) {
        config.errors.emplace_back("Cannot create script workspace");
        return false;
    }
    const auto run = [&] {
        for (const auto& source : sources) {
            const auto path = work / source.filename;
            if (path.parent_path() != work || path.native().size() >= MAX_PATH) return false;
            std::ofstream out(path, std::ios::binary);
            out.write(source.bytes.data(), static_cast<std::streamsize>(source.bytes.size()));
            out.close();
            if (!out) return false;
        }
        const fs::path leaf(sources.front().filename);
        auto output = work / leaf;
        output.replace_extension(".gsl");
        const auto args = L"compile \"" + leaf.native() + L"\" \"-i" + work.native() +
                          L"\" \"-o" + output.native() + L"\"";
        if (!FinishUtil(StartUtil(root.parent_path(), args, work), 180000)) return false;
        // 4C37FE: the compiler records both CRCs at +12. Use the same key as the retail reader.
        std::ifstream file(output, std::ios::binary);
        unsigned header[5];
        if (!file.read(reinterpret_cast<char*>(header), sizeof(header)) ||
            fs::file_size(output, ec) != header[0] || ec) return false;
        file.close();
        char name[21];
        std::snprintf(name, sizeof(name), "%08x%08x.gsl", header[3], header[4]);
        auto cache = root / "cache";
        for (const auto& part : {std::string("libraries"), PackageLeaf(config.record.id)}) {
            cache /= part;
            fs::create_directory(cache, ec);
            if (ec || (GetFileAttributesW(cache.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT)) return false;
        }
        return MoveFileExW(output.c_str(), (cache / name).c_str(), MOVEFILE_REPLACE_EXISTING) != FALSE;
    };
    const bool compiled = run();
    fs::remove_all(work, ec);
    if (!compiled) config.errors.emplace_back("TrainzUtil script compilation failed");
    if (ec) config.errors.emplace_back("Cannot remove script workspace");
    std::fprintf(stderr, "script compile sources=%zu success=%d\n", sources.size(), compiled);
    return compiled && !ec;
}

void AcceptClients(std::stop_token token, AssetStore& store, RpcServer& server)
{
    std::vector<std::future<size_t>> clients;
    while (!token.stop_requested()) {
        if (auto client = store.Endpoint().Accept(10)) {
            clients.emplace_back(std::async(std::launch::async, &RpcServer::Serve, &server, std::move(client)));
            std::fprintf(stderr, "connected clients=%zu\n", clients.size());
        }
        std::erase_if(clients, [](auto& task) {
            if (task.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return false;
            std::fprintf(stderr, "disconnected cancelled=%zu\n", task.get());
            return true;
        });
    }
    server.Shutdown();
    for (auto& task : clients) task.get();
}

void Serve(AssetStore& store, RpcServer& server)
{
    std::jthread worker([&](std::stop_token stop) { server.RunWorker(stop); });
    const auto start = GetTickCount64();
    auto lastActive = start;
    std::fprintf(stderr, "ready port=%u records=%zu\n", store.Endpoint().Port(), store.Index().records.size());
    server.Ready();
    std::jthread validation([&] { server.RunValidation(); });
    while (!server.Stopping()) {
        const auto now = GetTickCount64();
        if (server.HasClients()) lastActive = now;
        else if (now - lastActive > 10000) break;
        if (!server.PumpMain()) Sleep(10);
        server.Tick(static_cast<float>(now - start) / 1000);
    }
    server.Shutdown();
}
} // namespace

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int)
{
    fs::path game;
    if (!GameRoot(game)) return 2;
    // PIDs are reused. Keep exclusive creation and identify this run to the lab.
    FILETIME created, exited, kernel, user;
    if (!GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user)) return 3;
    const auto start = (uint64_t(created.dwHighDateTime) << 32) | created.dwLowDateTime;
    const auto log = game / "bin" / ("tad-" + std::to_string(GetCurrentProcessId()) +
                                     "-" + std::to_string(start) + ".log");
    FILE* file;
    if (_wfreopen_s(&file, log.c_str(), L"wx", stderr)) return 3;
    std::setvbuf(file, nullptr, _IONBF, 0);
    AssetStore store(game / "UserData");
    SetLocalScriptCompiler(Compile);
    RpcServer server(store, StartHost);
    std::jthread listener;
    // Even -notadclient requests language (102). Accept before cold package validation.
    if (!store.Open(game / "prebuilt", [&] {
        listener = std::jthread(AcceptClients, std::ref(store), std::ref(server));
    })) return 4;
    Serve(store, server);
    listener.request_stop();
    listener.join();
    const bool hostClosed = !host || FinishUtil(host, 10000);
    if (!store.Close()) {
        std::fputs("save failed\n", stderr);
        return 5;
    }
    if (!hostClosed) {
        std::fputs("command host failed\n", stderr);
        return 6;
    }
    std::fputs("database closed\n", stderr);
    return 0;
}
