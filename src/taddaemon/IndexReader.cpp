#include "IndexReader.h"
#include "AssetIndex.h"
#include "Stream.h"

#include <algorithm>
#include <bit>
#include <climits>
#include <fstream>
#include <stdexcept>

namespace Trainz {
namespace {
class IndexStream final : public TStream {
public:
    explicit IndexStream(const std::filesystem::path& path) : file(path, std::ios::binary | std::ios::ate)
    {
        const std::streamoff size = file.tellg();
        if (size > INT_MAX) throw std::length_error("TDX exceeds the supported stream size");
        if (size < 12) return;
        length = static_cast<unsigned>(size);
        file.seekg(0);
        unsigned header[3];
        if (!file.read(reinterpret_cast<char*>(header), 12) || header[0] != 0xceeba2db || header[2] != length) return;
        offset = 12;
        if (header[1] > 33) {
            if (length < 16) return;
            if (!file.read(reinterpret_cast<char*>(&seed), 4)) return;
            offset += 4;
        }
        // 44CD51: UINT_MAX is the failed-read sentinel, not a newer format.
        if (header[1] >= 20 && header[1] != 37 && header[1] != UINT_MAX) version = header[1];
    }

    bool IsOpen() const override { return version != 0; }
    bool ReadError() const { return file.fail(); }
    unsigned Position() const override { return offset - unread; }
    unsigned Size() override { return length; }
    bool AtEnd() const override { return Position() == length; }
    unsigned version = 0;

private:
    std::ifstream file;
    unsigned length = 0, offset = 0, seed = 0;

    unsigned ReadRaw(void* dst, unsigned count) override
    {
        count = std::min(count, length - offset);
        if (!file.read(static_cast<char*>(dst), count)) {
            Fail(4);
            return 0;
        }
        // 576D60 / 576BD0: the position includes the outer header, not just the record data.
        if (version > 33) {
            auto* bytes = static_cast<uint8_t*>(dst);
            for (unsigned i = 0; i < count; ++i) {
                const unsigned pos = offset + i;
                const auto mask = std::rotr(uint8_t(seed), int(pos / 3));
                bytes[i] = std::rotl(uint8_t(bytes[i] ^ pos ^ mask), int((pos + seed) & 7));
            }
        }
        offset += count;
        return count;
    }
    unsigned WriteRaw(const void*, unsigned) override { Fail(2); return 0; }
    void SeekRaw(int delta, Origin from) override
    {
        const int64_t base = from == Origin::Start ? 0 : from == Origin::End ? length : Position();
        const auto pos = base + delta;
        if (pos < 0 || pos > length || !file.seekg(pos)) Fail(4);
        else offset = static_cast<unsigned>(pos);
    }
};

bool Decode(IndexStream& in, AssetIndex& index)
{
    if (!in.IsOpen()) return false;
    const unsigned count = in.Read32();
    // Even v20 has two KUIDs, eleven string lengths, 17 flags and 25 scalar bytes.
    if (in.Failed() || !count || count > (in.Size() - in.Position()) / 102) return false;
    AssetIndex staged;
    staged.records.resize(count);
    for (auto& r : staged.records) if (!ReadAssetRecord(in, in.version, r)) return false;
    if (!ReadIndexTables(in, in.version, staged)) return false;
    staged.RefreshGenerator();
    staged.Rebuild();
    index = std::move(staged);
    return true;
}

// Only absence or a structural rejection permits replacing a candidate with a fallback.
IndexSource Candidate(const std::filesystem::path& path, AssetIndex* index, IndexSource source)
{
    if (path.empty() || path.native().find(L'\0') != std::wstring::npos) return IndexSource::Unavailable;
    try {
        IndexStream in(path);
        // Stock rejects versions above 50 at 44CE62. Do not recover over a newer database.
        if (in.version > 50) return IndexSource::Unavailable;
        if (index && Decode(in, *index)) return source;
        if (!in.ReadError()) return IndexSource::None;
        std::error_code ec;
        if (!std::filesystem::exists(path, ec) && !ec) return IndexSource::None;
    } catch (const std::bad_alloc&) {
        return IndexSource::Unavailable;
    } catch (const std::length_error&) {
        return IndexSource::Unavailable;
    }
    return IndexSource::Unavailable;
}
}  // namespace

bool ReadIndex(const std::filesystem::path& path, AssetIndex& index)
{
    return Candidate(path, &index, IndexSource::Primary) == IndexSource::Primary;
}

bool CanReplaceIndex(const std::filesystem::path& path)
{
    return Candidate(path, nullptr, IndexSource::None) != IndexSource::Unavailable;
}

IndexSource LoadIndex(const std::filesystem::path& userData, const std::filesystem::path& prebuilt, AssetIndex& index)
{
    auto result = Candidate(userData / "assets.tdx", &index, IndexSource::Primary);
    if (result == IndexSource::None) result = Candidate(userData / "cache/assets.tdx", &index, IndexSource::Temporary);
    if (result == IndexSource::None) result = Candidate(userData / "cache/assets.bku", &index, IndexSource::Backup);
    if (result == IndexSource::None) result = Candidate(prebuilt / "assets.tdx", &index, IndexSource::Prebuilt);
    return result;
}

}  // namespace Trainz
