#pragma once

#include <string>

namespace Trainz {

class AssetStore;
class TStream;

class ServiceTasks {
public:
    bool Dispatch(unsigned cmd, unsigned connection, AssetStore& store, TStream& input, TStream& output);
    bool HostEnabled() const { return hostEnabled; }

private:
    bool hostEnabled = false;
    std::string submitted;
};

} // namespace Trainz
