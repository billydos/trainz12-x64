#pragma once

#include <functional>
#include <vector>

namespace Jet { class DynamicBuffer; }

namespace Trainz {
class AssetStore;
class TStream;

class ArchiveTasks {
public:
    ArchiveTasks();
    ~ArchiveTasks();
    ArchiveTasks(const ArchiveTasks&) = delete;
    ArchiveTasks& operator=(const ArchiveTasks&) = delete;

    // Archive handlers read the raw notice reply, including the diagnostic prefix.
    using Host = std::function<bool(unsigned connection, unsigned transaction, Jet::DynamicBuffer&, Jet::DynamicBuffer&)>;
    Host host;
    bool Dispatch(unsigned cmd, unsigned connection, AssetStore& store, TStream& input, TStream& output,
                  unsigned transaction = 0);
    void Disconnect(unsigned connection);

private:
    struct Edit;
    std::vector<Edit> edits;
};

} // namespace Trainz
