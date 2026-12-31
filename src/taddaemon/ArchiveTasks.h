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

    // The host consumes the notice body and returns the payload after diagnostics.
    using Host = std::function<bool(unsigned, Jet::DynamicBuffer&, Jet::DynamicBuffer&)>;
    Host host;
    bool Dispatch(unsigned cmd, unsigned connection, AssetStore& store, TStream& input, TStream& output);
    void Disconnect(unsigned connection);

private:
    struct Edit;
    std::vector<Edit> edits;
};

} // namespace Trainz
