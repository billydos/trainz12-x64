#pragma once

#include <map>
#include <span>
#include <string>
#include <string_view>

namespace Trainz {

class AssetStore;
class TStream;
struct AssetRecord;
struct IndexTree;
struct KUID;

class InfoQueries {
public:
    InfoQueries() = default;
    InfoQueries(const InfoQueries&) = delete;
    InfoQueries& operator=(const InfoQueries&) = delete;
    ~InfoQueries();

    bool Dispatch(unsigned cmd, unsigned connection, AssetStore& store, TStream& input, TStream& output);
    IndexTree ReadConfig(const AssetStore& store, const AssetRecord& record);
    bool CheckOriginal(const AssetStore& store, const AssetRecord& record);
    bool CheckArchive(const AssetStore& store, const std::string& package, std::span<const KUID> registered);
    bool Resource(const AssetStore& store, std::string_view url, std::string& path, std::string& base);

private:
    // Jet substitutes are process-wide. Keep each read-only archive mounted until the server closes.
    std::map<std::string, std::string> mounts;
    std::string Mount(const AssetStore& store, const std::string& package);
    std::string Directory(const AssetStore& store, const AssetRecord& record);
};

} // namespace Trainz
