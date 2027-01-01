#pragma once

#include "KUID.h"

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_map>
#include <memory>

namespace Trainz {
class AssetStore;
struct AssetRecord;
class TStream;

// Called with the profile lock held. Handles do not own the underlying on-disk edits.
class PackageTasks {
public:
    PackageTasks();
    ~PackageTasks();
    bool Dispatch(unsigned cmd, unsigned connection, AssetStore& store, TStream& input, TStream& output);
    void Tick(AssetStore& store);
    bool Repairing() const { return repair != nullptr; }
    void Disconnect(unsigned connection);
    static bool ValidationPath(const AssetStore& store, const AssetRecord& row,
                               std::string& package, std::string& path, bool installed = false);

    // CDP entries and CMPA member trees share this body. The caller owns the new staging directory.
    static bool UnpackMember(const AssetStore& store, const std::filesystem::path& folder,
                             std::string_view body, KUID expected, unsigned& budget);

private:
    struct Handle { KUID id; bool editing; };
    std::unordered_map<uint64_t, Handle> handles;
    unsigned serial = 0;
    struct Repair;
    std::unique_ptr<Repair> repair;
};

} // namespace Trainz
