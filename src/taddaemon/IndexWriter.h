#pragma once

#include <filesystem>
#include <mutex>
#include <string>
#include <vector>

namespace Trainz {

struct AssetIndex;
class TStream;

// The caller owns publication. Never truncate an existing file or reuse a nonempty stream.
bool WriteIndex(const std::filesystem::path& output, const AssetIndex& index);
bool WriteIndex(TStream& output, const AssetIndex& index);

// Only the writer touches the image. Edits invalidate batches for the next
// capture without changing the bytes currently being written.
class IndexSnapshot {
public:
    void Invalidate();
    void Invalidate(size_t row);
    std::timed_mutex& EditGate() { return edits; }
    bool Capture(const AssetIndex& index, std::recursive_mutex& mutex);
    bool Write(const std::filesystem::path& output) const;

private:
    static constexpr size_t batch = 256;
    std::vector<std::string> records;
    std::vector<unsigned char> stale;
    size_t next = 0;
    unsigned count = 0;
    bool complete = false;
    std::string maps, metadata;
    std::timed_mutex edits;
};
} // namespace Trainz
