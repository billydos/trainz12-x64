#include "IndexWriter.h"
#include "Acs.h"
#include "AssetIndex.h"
#include "Stream.h"

#include <algorithm>
#include <bit>
#include <climits>
#include <cstdio>
#include <io.h>
#include <stdexcept>

namespace Trainz {
namespace {
constexpr KUID invalid{-1, -1, 127};

class IndexFile final : public TStream {
public:
    explicit IndexFile(FILE* stream) : file(stream) {}
    bool IsOpen() const override { return file != nullptr; }
    unsigned Position() const override { return offset; }
    unsigned Size() override { return size; }
    bool AtEnd() const override { return offset == size; }

private:
    FILE* file;
    unsigned offset = 0, size = 0;

    unsigned ReadRaw(void*, unsigned) override { Fail(2); return 0; }
    unsigned WriteRaw(const void* data, unsigned count) override
    {
        const auto written = static_cast<unsigned>(std::fwrite(data, 1, count, file));
        if (written != count || std::ferror(file)) Fail(2);
        offset += written;
        size = std::max(offset, size);
        return written;
    }
    void SeekRaw(int delta, Origin from) override
    {
        const int64_t base = from == Origin::Start ? 0 : from == Origin::End ? size : offset;
        const auto target = base + delta;
        if (target < 0 || target > size || std::fseek(file, static_cast<long>(target), SEEK_SET)) Fail(2);
        else offset = static_cast<unsigned>(target);
    }
};

// 576E70 / 576C70: the wrapper uses absolute file positions. Seed zero, observed
// on a 61388 profile, gives a stable representation independent of write boundaries.
class Body final : public TStream {
public:
    explicit Body(TStream& output) : file(&output) {}
    explicit Body(std::string& bytes) : raw(&bytes) { bytes.clear(); }
    bool IsOpen() const override { return raw || file->IsOpen(); }
    unsigned Position() const override { return raw ? static_cast<unsigned>(raw->size()) : file->Position() + used; }
    unsigned Size() override { return Position(); }
    bool AtEnd() const override { return true; }

    bool Flush()
    {
        if (Failed() || file->Write(buffer, used) != used || file->Failed()) {
            Fail(2);
            return false;
        }
        used = 0;
        return true;
    }

    void Count(size_t n)
    {
        if (n > INT_MAX) Fail(3);
        else Write32(static_cast<unsigned>(n));
    }
    void Id(const KUID& id)
    {
        if (id.author < -0x1000000 || id.author >= 0x1000000 || unsigned(id.revision) > 127) Fail(3);
        else WriteKUID(id);
    }
    void Text(const std::string& value)
    {
        if (value.size() > 0xfffe || value.find('\0') != value.npos) Fail(3);
        else WriteString(value);
    }
    bool Tree(const IndexTree& tree)
    {
        return Acs::WriteTree(*this, tree);
    }

private:
    TStream* file = nullptr;
    std::string* raw = nullptr;
    uint8_t buffer[16384];
    unsigned used = 0;

    unsigned ReadRaw(void*, unsigned) override { Fail(2); return 0; }
    void SeekRaw(int, Origin) override { Fail(2); }
    unsigned WriteRaw(const void* src, unsigned count) override
    {
        if (Failed()) return 0;
        if (count > INT_MAX - Position()) { Fail(3); return 0; }
        if (raw) {
            raw->append(static_cast<const char*>(src), count);
            return count;
        }
        const auto* data = static_cast<const uint8_t*>(src);
        unsigned written = 0;
        while (written < count) {
            const unsigned pos = Position();
            const unsigned n = std::min(count - written, unsigned(sizeof(buffer)) - used);
            for (unsigned i = 0; i < n; ++i)
                buffer[used + i] = uint8_t(std::rotr(data[written + i], int(pos + i)) ^ (pos + i));
            written += n;
            used += n;
            if (used == sizeof(buffer) && !Flush()) break;
        }
        return written;
    }
};

// 4588C0: the first 26 booleans precede the scalars; +25 bit zero is the v50 suffix.
bool Record(Body& out, const AssetRecord& r)
{
    // Jet::File::Path rejects 259 bytes despite its 260-byte storage.
    if (r.text5c.size() > 0x102 || r.text60.size() > 0x102 || r.text68.size() > 0x102) return false;
    out.Id(r.id);
    out.Text(r.text6c); out.Text(r.text50); out.Text(r.text70); out.Text(r.text74);
    out.Text(r.text4c); out.Text(r.text5c); out.Text(r.text60); out.Text(r.text64); out.Text(r.text68);
    out.Id(r.linked);
    const auto& f = r.flags;
    constexpr uint8_t masks[] = {0, 0, 0, 0, 0xff, 0xff, 0xe, 0, 1, 0, 0, 0, 0x3f, 1};
    for (size_t i = 0; i < f.size(); ++i) if (f[i] & ~masks[i]) return false;
    uint8_t flags[26];
    unsigned n = 0;
    auto bits = [&](unsigned field, unsigned first, unsigned end) {
        for (auto bit = first; bit < end; ++bit) flags[n++] = (f[field] >> bit) & 1;
    };
    bits(4, 0, 8); bits(5, 1, 8); bits(6, 1, 4); bits(8, 0, 1);
    bits(12, 2, 6); bits(12, 0, 2); bits(13, 0, 1);
    out.Write(flags, n);
    out.Write32(r.word0c);
    out.Write32(std::bit_cast<unsigned>(r.build));
    out.Write(&r.rating, 1);
    out.Write(&r.value30, 8); out.Write(&r.value38, 8); out.Write(&r.value40, 8);
    out.Text(r.text48); out.Text(r.text54);
    out.Write32(r.word10);
    const uint8_t suffix = f[5] & 1;
    out.Write(&suffix, 1);
    return !out.Failed();
}

// 443DA0: retain source traversal order; new keys have no stock hash-table position.
bool Map(Body& out, const auto& resolved, const auto& direct, const std::vector<KUID>& order)
{
    for (const auto& [key, value] : direct)
        if (!resolved.contains(key) || resolved.at(key) == value) return false;
    auto row = [&](const KUID& key, const KUID& target) {
        if (key == invalid || target == invalid || resolved.contains(target)) return false;
        const auto it = direct.find(key);
        out.Id(target); out.Id(key); out.Id(it == direct.end() ? target : it->second);
        return !out.Failed();
    };
    out.Write32(1);
    std::unordered_set<KUID, KUIDHash> seen;
    seen.reserve(order.size());
    for (const auto& key : order) {
        const auto i = resolved.find(key);
        if (i != resolved.end() && (!seen.insert(key).second || !row(key, i->second))) return false;
    }
    if (seen.size() < resolved.size()) {
        std::vector<KUID> added;
        added.reserve(resolved.size() - seen.size());
        for (const auto& [key, value] : resolved) if (!seen.contains(key)) added.push_back(key);
        std::sort(added.begin(), added.end(), KUIDLess{});
        for (const auto& key : added) if (!row(key, resolved.at(key))) return false;
    }
    out.Id(invalid);
    return !out.Failed();
}

bool Settings(Body& out, const IndexTables& t)
{
    IndexTree tree{1, t.settingsRoot.reserved, {}};
    auto& data = tree.data;
    auto append = [&](std::string_view name, std::string_view body) {
        if (name.size() > 254 || name.find('\0') != name.npos ||
            body.size() > INT_MAX - 7 - name.size() || data.size() > INT_MAX - 7 - name.size() - body.size()) return false;
        const auto start = data.size();
        data.append(4, 0);
        data.push_back(static_cast<char>(name.size() + 1));
        data.append(name);
        data.append(2, 0);
        data.append(body);
        Acs::FinishTag(data, start);
        return true;
    };
    std::unordered_set<std::string_view> seen;
    std::string_view root = t.settingsRoot.data;
    while (!root.empty()) {
        Acs::Tag tag;
        const auto before = root;
        if (!Acs::TakeTag(root, tag)) return false;
        const auto section = t.sections.find(tag.name);
        if (!tag.type && section == t.sections.end()) continue;
        if (tag.type || !seen.insert(tag.name).second) {
            data.append(before.substr(0, before.size() - root.size()));
        } else if (!append(tag.name, section->second)) return false;
    }
    for (const auto& [name, body] : t.sections)
        if (!seen.contains(name) && !append(name, body)) return false;
    return out.Tree(tree);
}

bool Archive(Body& out, const IndexArchive& row)
{
    if (row.flag > 1 || row.assets.size() > INT_MAX || row.emptySlots.size() > INT_MAX - row.assets.size()) return false;
    out.Write32(1);
    out.Write(&row.flag, 1);
    out.Write32(row.word08);
    out.Text(row.path); out.Text(row.label);
    out.Write32(row.word120);
    const auto count = row.assets.size() + row.emptySlots.size();
    out.Count(count);
    size_t empty = 0;
    for (unsigned i = 0; i < count; ++i) {
        if (empty < row.emptySlots.size() && row.emptySlots[empty] == i) {
            ++empty;
            out.Id(invalid);
        } else {
            if (i - empty >= row.assets.size() || row.assets[i - empty] == invalid) return false;
            out.Id(row.assets[i - empty]);
        }
    }
    out.Write32(0x41494e65);
    return !out.Failed();
}

bool Maps(Body& out, const AssetIndex& index)
{
    const auto& t = index.tables;
    return Map(out, index.mappings, t.directMappings, t.mappingOrder) &&
           Map(out, index.secondaryMappings, t.directSecondaryMappings, t.secondaryMappingOrder);
}

// 44AC20: dependencies are external in format 2. The remaining tables have their own versions.
bool Metadata(Body& out, const AssetIndex& index)
{
    const auto& t = index.tables;
    out.Write("\2", 2);
    out.Write32(0);
    out.Count(t.authors.size());
    for (const auto& a : t.authors) {
        if (a.id == UINT_MAX || (a.name.empty() && a.secondaryId == UINT_MAX)) return false;
        out.Text(a.name); out.Write32(a.id); out.Write32(a.secondaryId);
    }
    out.Write("", 1);
    out.Count(t.kuidData.size());
    for (const auto& [id, tree] : t.kuidData) {
        out.Id(id);
        if (!out.Tree(tree)) return false;
    }
    out.Write("\0", 2);
    out.Write32(t.messageSerial);
    out.Count(t.messages.size());
    for (const auto& m : t.messages) {
        const uint8_t present = m.id != invalid;
        out.Write(&m.type, 1); out.Write(&present, 1);
        if (present) out.Id(m.id);
        out.Text(m.text); out.Write(&m.flag, 1); out.Write32(m.value);
    }
    if (t.flagC4 > 1) return false;
    out.Write(&t.flagC4, 1);
    if (!out.Tree(t.tree84) || !out.Tree(t.tree88)) return false;
    out.Write(&t.reservedByte, 1);
    if (!out.Tree(t.treeC8)) return false;
    out.Write(&t.reservedTime, 8);
    if (!Settings(out, t) || !out.Tree(t.globalData)) return false;
    out.Write32(0);
    out.Count(t.archives.size());
    for (const auto& row : t.archives) {
        const auto original = t.archiveOriginals.find(row.word120);
        if (!Archive(out, original == t.archiveOriginals.end() ? row : original->second)) return false;
    }
    if (t.marker < INT_MIN || t.marker > INT_MAX || t.downloadVersion < 1 || t.downloadVersion > 3) return false;
    out.Write32(static_cast<unsigned>(t.marker));
    out.Write32(t.downloadVersion);
    out.Text(t.downloadName); out.Write(&t.downloadTime, 8);
    out.Count(t.downloadEntries.size());
    for (const auto& entry : t.downloadEntries) out.Text(entry);
    out.Write32(t.reservedWord); out.Write32(t.status); out.Write(&t.statusValue, 4);
    out.Write32(0xdeadd00d); out.Write(t.identifier, 8);
    out.Write32(t.state); out.Write32(t.build);
    std::vector<KUID> listed(index.listed.begin(), index.listed.end());
    std::sort(listed.begin(), listed.end(), KUIDLess{});
    out.Count(listed.size());
    for (const auto& id : listed) out.Id(id);
    return !out.Failed();
}

bool Encode(TStream& output, size_t count, auto emit)
{
    if (!output.IsOpen() || output.Failed() || output.Position() || output.Size() || output.Failed() ||
        !count || count > INT_MAX / 102) return false;
    const unsigned header[] = {0xceeba2db, 50, 0, 0};
    if (output.Write(header, sizeof(header)) != sizeof(header) || output.Failed()) return false;
    Body body(output);
    body.Count(count);
    try {
        if (!emit(body) || !body.Flush()) return false;
    } catch (const std::bad_alloc&) {
        return false;
    } catch (const std::length_error&) {
        return false;
    }
    const auto size = output.Position();
    output.Seek(8);
    if (output.Failed() || output.Position() != 8 || output.Write32(size) != 4 || output.Failed()) return false;
    output.Seek(static_cast<int>(size));
    return !output.Failed() && output.Position() == size;
}

bool WriteFileImage(const std::filesystem::path& output, auto encode)
{
    if (output.empty() || output.native().find(L'\0') != std::wstring::npos) return false;
    FILE* file = nullptr;
    if (_wfopen_s(&file, output.c_str(), L"wbx")) return false;
    IndexFile stream(file);
    const bool success = encode(stream) && !std::fflush(file) && !_commit(_fileno(file));
    if (std::fclose(file) == 0 && success) return true;
    _wremove(output.c_str());
    return false;
}
} // namespace

bool WriteIndex(TStream& output, const AssetIndex& index)
{
    return Encode(output, index.records.size(), [&](Body& body) {
        for (const auto& record : index.records) if (!Record(body, record)) return false;
        return Maps(body, index) && Metadata(body, index);
    });
}

bool WriteIndex(const std::filesystem::path& output, const AssetIndex& index)
{
    return WriteFileImage(output, [&](TStream& file) { return WriteIndex(file, index); });
}

void IndexSnapshot::Invalidate()
{
    std::fill(stale.begin(), stale.end(), static_cast<unsigned char>(1));
    next = 0;
}

void IndexSnapshot::Invalidate(size_t row)
{
    const size_t block = row / batch;
    if (block < stale.size()) stale[block] = 1;
    next = std::min(next, block);
}

bool IndexSnapshot::Capture(const AssetIndex& index, std::recursive_mutex& mutex)
{
    // Capture reuses the image in place; after any failure it may contain a partial generation.
    complete = false;
    std::vector<AssetRecord> batchRows;
    size_t previous = SIZE_MAX;
    constexpr unsigned char encoding = 2;
    size_t remaining = 0;
    std::unique_lock settle(edits, std::defer_lock);
    for (;;) {
        std::unique_lock lock(mutex);
        const auto size = index.records.size();
        if (!size || size > INT_MAX / 102) return false;
        const size_t blocks = (size + batch - 1) / batch;
        if (count != size) {
            records.resize(blocks);
            stale.resize(blocks);
            Invalidate();
            count = static_cast<unsigned>(size);
        } else if (previous < blocks && stale[previous] == encoding) {
            // Invalidation during encoding changes this back to 1, forcing a recapture.
            stale[previous] = 0;
        }
        while (next < blocks && !stale[next]) ++next;
        if (!settle) {
            // After two passes defer edits for one capture, but never stop readers.
            if (!remaining) remaining = 2 * blocks + 1;
            if ((!--remaining || next == blocks) && !settle.try_lock()) {
                // The gate owner may need the index. Recheck all invalidations after waiting.
                lock.unlock();
                settle.lock();
                continue;
            }
        }
        if (next == blocks) {
            // All batches represent this instant. Protect the two replacement maps
            // until encoded, without holding the index lock or blocking queued reads.
            Body tail(metadata);
            if (!Metadata(tail, index)) return false;
            lock.unlock();
            Body aliases(maps);
            complete = Maps(aliases, index);
            return complete;
        }
        const auto end = std::min(size, (next + 1) * batch);
        // Win32 can hand a critical section straight back to the writer, starving
        // readers for the whole scan. Do real work between acquisitions.
        batchRows.assign(index.records.begin() + next * batch, index.records.begin() + end);
        previous = next;
        stale[previous] = encoding;
        lock.unlock();
        Body block(records[previous]);
        for (const auto& row : batchRows) if (!Record(block, row)) return false;
    }
}

bool IndexSnapshot::Write(const std::filesystem::path& output) const
{
    return complete && WriteFileImage(output, [&](TStream& file) {
        return Encode(file, count, [&](Body& body) {
            auto append = [&](const std::string& bytes) {
                return body.Write(bytes.data(), static_cast<unsigned>(bytes.size())) == bytes.size();
            };
            for (const auto& block : records) if (!append(block)) return false;
            return append(maps) && append(metadata);
        });
    });
}

} // namespace Trainz
