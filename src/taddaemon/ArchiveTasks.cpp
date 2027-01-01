#include "ArchiveTasks.h"
#include "Acs.h"
#include "AssetStore.h"
#include "Stream.h"

#include <windows.h>
#include <algorithm>
#include <fstream>
#include <map>
#include <set>

namespace Trainz {
namespace {
namespace fs = std::filesystem;
using Rows = std::vector<IndexArchive>;
constexpr KUID invalid{-1, -1, 127};
constexpr unsigned maxBytes = 0x7d000000; // 48D0E8
// Bound metadata separately from payloads: zero-byte records still consume memory.
constexpr unsigned maxRows = 4096, maxMembers = 65536, maxTotalMembers = 1u << 20;

auto Find(Rows& rows, unsigned handle)
{
    return std::find_if(rows.begin(), rows.end(), [handle](const auto& r) { return r.word120 == handle; });
}

bool Room(const Rows& rows, size_t count)
{
    for (const auto& r : rows) {
        if (r.assets.size() > maxTotalMembers - count) return false;
        count += r.assets.size();
    }
    return true;
}

bool Flag(TStream& output, bool value)
{
    const uint8_t byte = value;
    return output.Write(&byte, 1) == 1;
}

bool ReadMembers(TStream& input, std::vector<KUID>& ids)
{
    const unsigned count = input.Read32();
    if (input.Failed() || count > maxMembers || input.Size() - input.Position() < count * 8) return false;
    ids.reserve(count);
    for (unsigned i = 0; i < count; ++i) ids.push_back(input.ReadKUID());
    return !input.Failed();
}

bool WriteMembers(TStream& output, const std::vector<KUID>& ids)
{
    if (output.Write32(static_cast<unsigned>(ids.size())) != 4) return false;
    for (const auto id : ids) if (output.WriteKUID(id) != 4) return false;
    return !output.Failed();
}

// 48D270: saved rows may repeat a KUID. List/export keep the first occurrence;
// 48C030 instead counts all entries, including repeats.
std::vector<KUID> Members(const IndexArchive& row)
{
    std::set<KUID, KUIDLess> seen;
    std::vector<KUID> ids;
    ids.reserve(row.assets.size());
    for (const auto id : row.assets) if (seen.insert(id).second) ids.push_back(id);
    return ids;
}

// 445200 repeatedly chooses the first row covering the most still-uncovered input entries.
bool Cover(const Rows& rows, const std::vector<KUID>& ids, TStream& output)
{
    if (ids.empty() || rows.empty()) return output.Write32(0) == 4;
    struct Hits { unsigned count = 0; std::vector<size_t> rows; };
    std::map<KUID, Hits, KUIDLess> wanted;
    for (const auto id : ids) ++wanted[id].count;
    std::vector<unsigned> scores(rows.size()), selected;
    for (size_t i = 0; i < rows.size(); ++i) {
        for (const auto id : rows[i].assets) {
            auto it = wanted.find(id);
            if (it == wanted.end()) continue;
            auto& hits = it->second;
            if (!hits.rows.empty() && hits.rows.back() == i) continue;
            scores[i] += hits.count;
            hits.rows.push_back(i);
        }
    }
    while (!wanted.empty()) {
        const auto best = std::max_element(scores.begin(), scores.end());
        if (best == scores.end() || !*best) break;
        const auto& row = rows[best - scores.begin()];
        selected.push_back(row.word120);
        for (const auto id : row.assets) {
            const auto it = wanted.find(id);
            if (it == wanted.end()) continue;
            for (const auto i : it->second.rows) scores[i] -= it->second.count;
            wanted.erase(it);
        }
    }
    if (output.Write32(static_cast<unsigned>(selected.size())) != 4) return false;
    for (const auto handle : selected) if (output.Write32(handle) != 4) return false;
    return true;
}

// 48BF60: word0c is signed; both unknown KUIDs and unset sizes cost 1 MiB.
uint64_t Estimate(const AssetIndex& index, KUID id)
{
    const auto* asset = index.Find(id);
    return asset && asset->word0c <= INT_MAX ? asset->word0c : 0x100000;
}

uint64_t Total(const AssetIndex& index, const IndexArchive& row)
{
    uint64_t bytes = 0;
    for (const auto id : row.assets) bytes += Estimate(index, id);
    return bytes;
}

void Membership(AssetIndex& index, KUID id, bool present)
{
    if (auto* asset = const_cast<AssetRecord*>(index.Find(id))) {
        if (present) asset->flags[4] |= 0x18;
        else asset->flags[4] &= 0xef;
    }
}

// 444940 checks just the signature, version, physical size and ID. 445450 / 48CE70
// additionally walk absolute next-record offsets, ending with a null KUID at EOF.
unsigned ReadFileIndex(const fs::path& path, std::vector<KUID>* members)
{
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    const std::streamoff size = file.tellg();
    if (size < 16 || size > INT_MAX || !file.seekg(0)) return 0;
    unsigned magic, version, length, handle;
    const auto word = [&](unsigned& value) { return bool(file.read(reinterpret_cast<char*>(&value), 4)); };
    if (!word(magic) || magic != 0x6b617263 || !word(version) || version > 1) return 0;
    if (version) file.seekg(4, std::ios::cur); // v1 adds the creator's build float.
    if (!word(length) || length != size || !word(handle) || !handle) return 0;
    if (!members) return handle;

    char packed[8];
    Jet::DynamicBuffer buffer(packed, sizeof(packed), true);
    unsigned pos = 16 + 4 * version;
    std::set<KUID, KUIDLess> seen;
    while (file.read(packed, sizeof(packed))) {
        buffer.Rewind();
        TBuffer input(buffer);
        const auto id = input.ReadKUID();
        if (input.Failed()) return 0;
        if (id == invalid) return pos + 8 == size ? handle : 0;
        unsigned next;
        if (!word(next) || next < pos + 12 || next > size - 8 ||
            members->size() == maxMembers || !seen.insert(id).second) return 0;
        members->push_back(id);
        if (!file.seekg(next)) return 0;
        pos = next;
    }
    return 0;
}

unsigned Location(const fs::path& path)
{
    const auto drive = GetDriveTypeW(path.root_path().c_str());
    return drive == DRIVE_REMOVABLE || drive == DRIVE_CDROM ? 2 : 1;
}

// 445A70 registers an existing archive by its embedded ID, not its filename.
bool OpenArchive(AssetStore& store, const std::string& name, TStream& output)
{
    fs::path path;
    IndexArchive file{};
    if (!store.PrivatePath(name, path) || !(file.word120 = ReadFileIndex(path, &file.assets)))
        return output.Write32(0) == 4;
    auto& index = store.MutableIndex();
    auto& rows = index.tables.archives;
    auto row = Find(rows, file.word120);
    if (row == rows.end()) {
        if (rows.size() >= maxRows || !Room(rows, file.assets.size())) return output.Write32(0) == 4;
        if (!store.MarkDirty(1)) return false;
        // 48CEA1 / 44E730: only importing the index creates missing asset records.
        const auto oldSize = index.records.size();
        for (const auto id : file.assets) {
            if (index.Find(id)) Membership(index, id, true);
            else {
                auto& r = index.records.emplace_back();
                r.id = id;
                r.text50 = "New Asset";
                r.text6c = "?";
                r.flags[4] = 0x19;
                r.flags[5] = 1;
                r.flags[6] = 2;
                r.flags[12] = 0x1c;
            }
        }
        if (oldSize != index.records.size()) index.Rebuild();
        rows.push_back(std::move(file));
        row = rows.end() - 1;
    } else {
        if (row->flag) return output.Write32(0) == 4;
        if (!store.MarkDirty(1)) return false;
    }
    row->word08 = Location(path);
    row->path = name;
    row->label = path.stem().string();
    return output.Write32(row->word120) == 4;
}

// 49EEA0 / 445D30: fill the gap from the same block, affecting later coverage ties.
// shortcut: the flat tables assume packed blocks; fragmented multi-block edits can differ.
template<class T>
void RemoveMember(std::vector<T>& entries, typename std::vector<T>::iterator it, size_t capacity)
{
    const size_t pos = it - entries.begin();
    const size_t last = std::min(entries.size(), (pos / capacity + 1) * capacity) - 1;
    if (pos != last) *it = std::move(entries[last]);
    entries.erase(entries.begin() + last);
}

// 4648D0 / 464FC0: the host gets (op, id, path, counted KUIDs). Its caller releases
// the store lock while waiting; retain no archive references across that wait.
bool RunHost(const ArchiveTasks::Host& host, unsigned connection, unsigned transaction, unsigned op,
             unsigned handle, const fs::path& path, std::vector<KUID> ids, TStream& output)
{
    Jet::DynamicBuffer request(static_cast<unsigned>(ids.size() * 8 + 512)), response;
    TBuffer body(request);
    const auto name = path.string();
    if (name.size() >= MAX_PATH || body.Write32(op) != 4 || body.Write32(handle) != 4 ||
        !body.WriteString(name) || !WriteMembers(body, ids)) return false;
    request.Rewind();
    if (!host || !host(connection, transaction, request, response)) {
        // 464CFF leaves the entire selection outstanding; 465341 leaves the export flag clear.
        return op == 3 ? WriteMembers(output, ids) : Flag(output, false);
    }
    response.Rewind();
    TBuffer result(response);
    if (op == 3) {
        // 464DBB: a completed host call with no full count clears the selection.
        if (response.size < 4) return output.Write32(0) == 4;
        ids.clear();
        return ReadMembers(result, ids) && WriteMembers(output, ids);
    }
    // 4653AB / 453EC6: read the first byte even if the host also wrote a result word.
    if (result.AtEnd()) return Flag(output, false);
    uint8_t done;
    return result.Read(&done, 1) == 1 && Flag(output, done != 0);
}
} // namespace

struct ArchiveTasks::Edit {
    unsigned connection;
    AssetStore* store;
    unsigned handle;
};

ArchiveTasks::ArchiveTasks() = default;
ArchiveTasks::~ArchiveTasks() = default;

void ArchiveTasks::Disconnect(unsigned connection)
{
    std::erase_if(edits, [&](Edit& edit) {
        if (edit.connection != connection) return false;
        auto& tables = edit.store->MutableIndex().tables;
        auto row = Find(tables.archives, edit.handle);
        if (row != tables.archives.end()) *row = std::move(tables.archiveOriginals.at(edit.handle));
        tables.archiveOriginals.erase(edit.handle);
        return true;
    });
}

bool ArchiveTasks::Dispatch(unsigned cmd, unsigned connection, AssetStore& store, TStream& input, TStream& output,
                            unsigned transaction)
{
    auto& index = store.MutableIndex();
    auto& rows = index.tables.archives;
    auto& originals = index.tables.archiveOriginals;
    std::string text;
    if (cmd == 192) {
        if (input.Failed() || !input.AtEnd()) return false;
        if (rows.size() >= maxRows) return output.Write32(0) == 4;
        // 48C050 / 5774D0: positive 31-bit handles; zero is the lookup failure sentinel.
        static thread_local Jet::Rand random;
        if (!random.GetSeed()) random.Randomise();
        unsigned id = random.NextInt(0, INT_MAX);
        while (!id || Find(rows, id) != rows.end()) id = (id + 1) & INT_MAX;
        if (!store.MarkDirty(1)) return false;
        rows.emplace_back().word120 = id;
        return output.Write32(id) == 4;
    }
    if (cmd == 193)
        return Acs::ReadText(input, text) && input.AtEnd() && OpenArchive(store, text, output);
    if (cmd == 194) {
        std::vector<KUID> ids;
        return ReadMembers(input, ids) && input.AtEnd() && Cover(rows, ids, output);
    }
    if (cmd == 206) {
        const auto id = input.ReadKUID();
        if (input.Failed() || !input.AtEnd()) return false;
        store.Touch();
        const auto bytes = Estimate(index, id);
        return output.Write(&bytes, 8) == 8;
    }

    const unsigned handle = input.Read32();
    if (input.Failed()) return false;
    auto row = Find(rows, handle);
    const bool found = row != rows.end();
    // 46176B / 46504A return before reading a path on a handle miss.
    if (!found && (cmd == 210 || cmd == 211)) return true;
    unsigned location = 0;
    KUID id = invalid;
    std::vector<KUID> ids;
    if (cmd == 199) location = input.Read32();
    if (cmd == 197 || cmd == 199 || cmd == 210 || cmd == 211) {
        if (!Acs::ReadText(input, text)) return false;
    } else if (cmd == 202 || cmd == 203) id = input.ReadKUID();
    else if (cmd == 195 && !ReadMembers(input, ids)) return false;
    if (input.Failed() || !input.AtEnd()) return false;

    auto edit = std::find_if(edits.begin(), edits.end(), [&](const auto& e) {
        return e.store == &store && e.handle == handle;
    });
    const bool owned = edit != edits.end() && edit->connection == connection;
    const bool writable = found && (!row->flag || owned);
    fs::path path;
    switch (cmd) {
    case 195:
        if (!found) return false;
        if (!store.PrivatePath(row->path, path)) return WriteMembers(output, ids);
        return RunHost(host, connection, transaction, 3, handle, path, std::move(ids), output);
    case 196:
        if (!found) return true;
        if (!writable || !store.MarkDirty(1)) return false;
        for (const auto key : owned ? originals.at(handle).assets : row->assets) Membership(index, key, false);
        if (owned) {
            originals.erase(handle);
            edits.erase(edit);
        }
        RemoveMember(rows, row, 13);
        return true;
    case 197:
    case 199:
        if (!found) return true;
        if (!writable || (cmd == 199 && !text.empty() && !store.PrivatePath(text, path))) return false;
        if (!owned && !store.MarkDirty(1)) return false;
        if (cmd == 197) row->label = std::move(text);
        else {
            row->word08 = location;
            row->path = std::move(text);
        }
        return true;
    case 202:
    case 203: {
        if (!writable || id == invalid) return cmd == 202 ? Flag(output, false) : !found || writable;
        auto it = std::find(row->assets.begin(), row->assets.end(), id);
        if (cmd == 202) {
            if (it != row->assets.end() || row->assets.size() >= maxMembers || !Room(rows, 1) ||
                Total(index, *row) + Estimate(index, id) > maxBytes) return Flag(output, false);
        } else if (it == row->assets.end()) return true;
        if (!owned && !store.MarkDirty(1)) return false;
        if (cmd == 202) row->assets.push_back(id);
        else {
            RemoveMember(row->assets, it, 128);
            row->emptySlots.clear();
        }
        if (!owned) Membership(index, id, cmd == 202);
        return cmd == 203 || Flag(output, true);
    }
    case 204:
        return found ? WriteMembers(output, Members(*row)) : output.Write32(0) == 4;
    case 205:
        return output.Write32(found ? static_cast<unsigned>(row->assets.size()) : 0) == 4;
    case 207: {
        const uint64_t bytes = found ? Total(index, *row) : 0;
        return output.Write(&bytes, 8) == 8;
    }
    case 208:
        if (!found) return true;
        if (row->flag) return Flag(output, false);
        originals.emplace(handle, *row);
        edits.push_back({connection, &store, handle});
        row->flag = 1;
        return Flag(output, true);
    case 209:
        // 48C010 takes no commit flag. A disconnected editor abandons its changes.
        if (!found) return true;
        if (!writable || !store.MarkDirty(1)) return false;
        if (owned) {
            for (const auto key : originals.at(handle).assets) Membership(index, key, false);
            originals.erase(handle);
            for (const auto key : row->assets) Membership(index, key, true);
            row->flag = 0;
            edits.erase(edit);
        }
        return true;
    case 210:
        return Flag(output, handle && store.PrivatePath(text, path) && ReadFileIndex(path, nullptr) == handle);
    case 211:
        if (!writable || !store.PrivatePath(text, path) || _wcsicmp(path.extension().c_str(), L".cmpa"))
            return Flag(output, false);
        if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) {
            if (GetLastError() != ERROR_FILE_NOT_FOUND) return Flag(output, false);
        } else if (ReadFileIndex(path, nullptr) != handle) return Flag(output, false);
        if (!owned && !store.MarkDirty(1)) return false;
        row->word08 = Location(path);
        row->path = std::move(text);
        return RunHost(host, connection, transaction, 2, handle, path, Members(*row), output);
    default:
        return false;
    }
}

} // namespace Trainz
