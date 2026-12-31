#pragma once

#include "../RpcServer.h"

#include <windows.h>
#include <cassert>
#include <future>
#include <utility>

namespace Trainz {

struct Lab {
    std::string directory, path;
    Listener listener;

    Lab()
    {
        char temp[MAX_PATH];
        const auto n = GetTempPathA(MAX_PATH, temp);
        assert(n && n < MAX_PATH);
        directory = std::string(temp) + "Trainz-rpc-" + std::to_string(GetCurrentProcessId());
        path = directory + "/assets.tdx";
        assert(CreateDirectoryA(directory.c_str(), nullptr) && listener.Start(path.c_str()));
    }
    ~Lab() { assert(RemoveDirectoryA(directory.c_str())); }

    std::pair<Connection, Connection> Pair(unsigned flag = 1)
    {
        auto accept = std::async(std::launch::async, [&] { return listener.Accept(5000); });
        auto client = Connect(path.c_str(), nullptr, flag);
        auto peer = accept.get();
        assert(client && peer && client.SetTimeout(5000) && peer.SetTimeout(5000));
        return {std::move(client), std::move(peer)};
    }
};

}  // namespace Trainz
