#include "IndexReader.h"
#include "AssetIndex.h"
#include "Stream.h"

#include <algorithm>
#include <bit>
#include <fstream>

namespace Trainz {
namespace {
class IndexStream final : public TStream {
public:
    explicit IndexStream(const std::filesystem::path& path) : file(path, std::ios::binary | std::ios::ate)
    {
        const std::streamoff size = file.tellg();
        if (size < 12 || size > INT_MAX) return;
        length = static_cast<unsigned>(size);
        file.seekg(0);
        unsigned header[3];
        if (!file.read(reinterpret_cast<char*>(header), 12) || header[0] != 0xceeba2db || header[2] != length) return;
        offset = 12;
        if (header[1] > 33) {
            if (!file.read(reinterpret_cast<char*>(&seed), 4)) return;
            offset += 4;
        }
        if (header[1] >= 20 && header[1] <= 50 && header[1] != 37) version = header[1];
    }

    bool IsOpen() const override { return version != 0; }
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
}  // namespace

bool ReadIndex(const std::filesystem::path& path, AssetIndex& index)
{
    IndexStream in(path);
    if (!in.IsOpen()) return false;
    const unsigned count = in.Read32();
    // Even v20 has two KUIDs, eleven string lengths, 17 flags and 25 scalar bytes.
    if (in.Failed() || !count || count > (in.Size() - in.Position()) / 102) return false;
    AssetIndex staged;
    if (count > staged.records.max_size()) return false;
    try {
        staged.records.resize(count);
        for (auto& r : staged.records) if (!ReadAssetRecord(in, in.version, r)) return false;
        if (!ReadIndexTables(in, in.version, staged)) return false;
        const auto generator = staged.tables.ReadKUID("kuid-generator", "base-kuid");
        if (generator != KUID{-1, -1, 127}) staged.generatorAuthor = generator.author;
        staged.Rebuild();
    } catch (const std::bad_alloc&) {
        return false;
    }
    index = std::move(staged);
    return true;
}

IndexSource LoadIndex(const std::filesystem::path& userData, const std::filesystem::path& prebuilt, AssetIndex& index)
{
    if (ReadIndex(userData / "assets.tdx", index)) return IndexSource::Primary;
    if (ReadIndex(userData / "cache/assets.tdx", index)) return IndexSource::Temporary;
    if (ReadIndex(userData / "cache/assets.bku", index)) return IndexSource::Backup;
    if (ReadIndex(prebuilt / "assets.tdx", index)) return IndexSource::Prebuilt;
    return IndexSource::None;
}

}  // namespace Trainz
