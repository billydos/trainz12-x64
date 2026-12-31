#pragma once

#include "KUID.h"

#include <cstdint>
#include <unordered_map>
#include <memory>

namespace Trainz {
class AssetStore;
class TStream;

// Called with the profile lock held. Handles do not own the underlying on-disk edits.
class PackageTasks {
public:
    PackageTasks();
    ~PackageTasks();
    bool Dispatch(unsigned cmd, unsigned connection, AssetStore& store, TStream& input, TStream& output);
    void Tick(AssetStore& store);
    void Disconnect(unsigned connection);

private:
    struct Handle { KUID id; bool editing; };
    std::unordered_map<uint64_t, Handle> handles;
    unsigned serial = 0;
    struct Repair;
    std::unique_ptr<Repair> repair;
};

} // namespace Trainz
