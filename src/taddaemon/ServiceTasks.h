#pragma once

#include <string>

namespace Trainz {

class AssetStore;
class TStream;

class ServiceTasks {
public:
    bool Dispatch(unsigned cmd, unsigned connection, AssetStore& store, TStream& input, TStream& output);

private:
    std::string submitted;
};

} // namespace Trainz
