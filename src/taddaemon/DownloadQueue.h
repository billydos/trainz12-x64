#pragma once

#include "KUID.h"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace Trainz {
class AssetStore;
class InfoQueries;
class TStream;

// One manager per profile. Dispatch, Tick and Disconnect run under the store lock.
class DownloadQueue {
public:
    explicit DownloadQueue(InfoQueries& files) : info(files) {}
    bool Dispatch(unsigned cmd, unsigned connection, AssetStore& store, TStream& input, TStream& output);
    struct Notice {
        unsigned owner;
        std::vector<uint8_t> body;
    };
    std::vector<Notice> Tick(AssetStore& store);
    void Disconnect(unsigned connection);

private:
    InfoQueries& info;
    struct Request {
        std::string path, base;
        unsigned error = 0;
        bool done = false;
        bool Write(TStream& output) const;
    };
    struct Upload {
        std::vector<KUID> assets;
        std::vector<const char*> errors;
        bool done = false;
    };
    bool UploadCommand(TStream& input, TStream& output);
    bool Start(unsigned connection, AssetStore& store, TStream& input, TStream& output);

    std::map<uint64_t, Request> requests;
    std::map<unsigned, Upload> uploads;
    unsigned nextRequest = 0, nextUpload = 0, assetCount = 0, mode = 0;
    bool pending = false, refresh = false;
    unsigned retries = 0;
    uint64_t retryAt = 0;
};

} // namespace Trainz
