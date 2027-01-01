#include "DownloadQueue.h"
#include "InfoQueries.h"
#include "Acs.h"
#include "AssetState.h"
#include "AssetStore.h"
#include "Stream.h"

#include <zlib.h>
#include <algorithm>
#include <bit>
#include <cstdio>
#include <cstring>
#include <fstream>

namespace Trainz {
namespace {
using View = std::string_view;
namespace fs = std::filesystem;
constexpr KUID invalid{-1, -1, 127};
constexpr unsigned maxTasks = 4096, maxAssets = 1u << 18;

bool End(TStream& input)
{
    return !input.Failed() && input.AtEnd();
}

// 4D1680: use only the private cache, never an arbitrary local or network file.
bool CacheFile(const AssetStore& store, View name, unsigned expected = 0)
{
    fs::path path;
    if (name.size() > 254 || LocalAsset::Lower(name.substr(0, 6)) != "cache/" || !store.PrivatePath(name, path))
        return false;
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    const std::streamoff size = file.tellg();
    return size > 0 && (!expected || size == expected);
}

// 4D2A50 / 4D5720: completed cache records only. Never fetch, purge or repair a caller's files.
std::string Cached(const AssetStore& store, View url, unsigned flags)
{
    constexpr View local = "file://trainz/";
    if (LocalAsset::Lower(url.substr(0, local.size())) == local) {
        url.remove_prefix(local.size());
        url = url.substr(0, url.find('?'));
        return CacheFile(store, url) ? std::string(url) : std::string{};
    }
    if ((flags & 3) || url.empty() || url.size() > 254 || url.find_first_of("?@") != url.npos) return {};
    const auto key = LocalAsset::Lower(url);
    if (!key.starts_with("http://") && !key.starts_with("https://") && !key.starts_with("ftp://")) return {};
    constexpr auto table = "cache/internet/cachefile.txt";
    std::string text, tags;
    if (!CacheFile(store, table) || !LocalAsset::ReadFileBytes(store.Root() / table, text) ||
        !LocalAsset::ParseText(text, tags)) return {};
    View rows = tags;
    Acs::Tag row;
    while (Acs::TakeTag(rows, row)) {
        if (row.type || row.name != key) continue;
        Acs::Tag field;
        std::string name;
        unsigned state = 0, size = 0, downloaded = 0;
        while (Acs::TakeTag(row.data, field)) {
            if (field.name == "cachefilename") name = Acs::TagText(field);
            if (field.name == "cachefilesize") size = Acs::TagWord(field, 0);
            if (field.name == "cachestate") state = Acs::TagWord(field, 0);
            if (field.name == "datedownloaded") downloaded = Acs::TagWord(field, 0);
        }
        const auto now = Jet::Time::TimeStamp();
        const auto age = now > downloaded ? now - downloaded : 0;
        if (!size || !state || state == 1 || age > 30 * 86400 ||
            (age > 86400 && (state == 2 || size > 0x1000000))) return {};
        name.insert(0, "cache/internet/");
        return CacheFile(store, name, size) ? name : std::string{};
    }
    return {};
}

// 452150: each saved URL names a gzip-compressed text listing, not an asset package.
bool ReadListing(const fs::path& path, std::string& tags)
{
    std::string bytes;
    if (!LocalAsset::ReadFileBytes(path, bytes) || bytes.size() < 18) return false;
    unsigned size;
    std::memcpy(&size, bytes.data() + bytes.size() - 4, 4); // gzip ISIZE, also checked by inflate
    if (!size || size > 16 * 1024 * 1024) return false;
    std::string text(size, '\0');
    z_stream stream{};
    stream.next_in = reinterpret_cast<Bytef*>(bytes.data());
    stream.avail_in = static_cast<unsigned>(bytes.size());
    stream.next_out = reinterpret_cast<Bytef*>(text.data());
    stream.avail_out = size;
    if (inflateInit2(&stream, 16 + MAX_WBITS) != Z_OK) return false;
    const bool valid = inflate(&stream, Z_FINISH) == Z_STREAM_END && !stream.avail_in && !stream.avail_out;
    inflateEnd(&stream);
    return valid && LocalAsset::ParseText(text, tags, true);
}

// 450A50: update DLS metadata only. In particular a listing must not replace an installed name.
bool ApplyListing(AssetStore& store, View url)
{
    const auto path = Cached(store, url, 0);
    std::string tags;
    if (path.empty() || !ReadListing(store.Root() / path, tags)) return false;
    struct Entry {
        std::string name, category;
        unsigned time = 0, size = 0;
        float version = 0;
        bool remove = false;
    };
    std::map<KUID, Entry, KUIDLess> changes;
    View rows = tags;
    Acs::Tag row, field;
    while (Acs::TakeTag(rows, row)) {
        if (row.type) return false;
        KUID id = invalid;
        Entry entry;
        while (Acs::TakeTag(row.data, field)) {
            if (field.name == "kuid" && field.type == 13) id = Acs::TagKUID(field.data);
            else if (field.name == "catg") entry.category = Acs::TagText(field);
            else if (field.name == "name") entry.name = Acs::TagText(field);
            else if (field.name == "list") entry.remove = Acs::TagText(field) == "REM";
            else if (field.name == "time") entry.time = Acs::TagWord(field, 0);
            else if (field.name == "size") entry.size = Acs::TagWord(field, 0);
            else if (field.name == "vers") {
                if (field.type == 2 && field.data.size() == 4) std::memcpy(&entry.version, field.data.data(), 4);
                else entry.version = float(Acs::TagWord(field, 0));
            }
        }
        if (id == invalid || entry.name.size() > 0xfffe || entry.category.size() > 0xfffe) return false;
        if (entry.category == "NONE") entry.category.clear();
        const auto first = entry.name.find_first_not_of(" \t\r\n");
        if (first == View::npos) entry.name.clear();
        else {
            entry.name.erase(entry.name.find_last_not_of(" \t\r\n") + 1);
            entry.name.erase(0, first);
        }
        changes.insert_or_assign(id, std::move(entry));
    }
    if (changes.empty() || !store.MarkDirty(1)) return false;
    auto& index = store.MutableIndex();
    for (auto& [id, entry] : changes) {
        auto* record = const_cast<AssetRecord*>(index.Find(id));
        if (entry.remove) {
            if (record) record->flags[4] &= 0xdf;
            continue;
        }
        if (!record) {
            record = &index.records.emplace_back();
            record->id = id;
            record->flags[4] = 0x11;
            record->flags[5] = double(entry.version) * 100 <= 370;
            record->flags[6] = 2;
            record->flags[12] = 0x1c;
            record->build = entry.version;
            record->word0c = entry.size;
        }
        record->flags[4] |= 0x20;
        record->value40 = entry.time;
        if (!IsInstalled(*record)) {
            record->text50 = std::move(entry.name);
            if (!entry.category.empty()) record->text6c = std::move(entry.category);
        }
    }
    index.Rebuild();
    return true;
}

// 47E3F0: the first rejection for each asset wins; any errors prevent the upload.
const char* UploadError(const AssetIndex& index, KUID id)
{
    const auto* row = index.Find(id);
    if (!row || !IsInstalled(*row)) return "$tad_asset_not_local";
    if (row->flags[4] & 0x80) return "$tad_asset_not_built_in";
    if (row->flags[12] & 0x20) return "$tad_asset_payware";
    if (row->flags[4] & 0x20) return "$tad_asset_already_on_dls";
    if (!row->text5c.empty()) return "$tad_already_open_for_edit";
    if (static_cast<double>(row->build) * 100 < 290) return "$tad_upload_asset_obsolete";
    if (IsFaulty(index, *row)) return "$tad_upload_asset_faulty";
    if (id.author != index.generatorAuthor) return "$tad_upload_asset_not_local";
    return nullptr;
}

// 59C8C0 / 573C70: severity, message, optional TrainzPropertyAssetID.
bool UploadLog(TStream& output, const char* message, const KUID* id)
{
    if (output.Write32(3) != 4 || !output.WriteString(message)) return false;
    if (!id) return output.Write32(0) == 4;
    const unsigned words[]{(unsigned(id->author) & 0x1ffffff) | (unsigned(id->revision) << 25), unsigned(id->asset)};
    return output.Write32(8) == 4 && output.WriteString("") &&
           output.WriteString(Acs::TagText({{}, {reinterpret_cast<const char*>(words), sizeof(words)}, 13}));
}
} // namespace

// 461850 / 4D0CF0: received and total count socket bytes. Neither advances on a cache hit.
bool DownloadQueue::Request::Write(TStream& output) const
{
    const uint8_t complete = done;
    return output.Write(&complete, 1) == 1 && output.Write32(0) == 4 &&
           output.Write32(error) == 4 && output.Write32(0) == 4 &&
           output.WriteString(path) && (base.empty() ? output.Write32(0) == 4 : output.WriteString(base));
}

bool DownloadQueue::Start(unsigned connection, AssetStore& store, TStream& input, TStream& output)
{
    uint8_t post;
    std::string url;
    if (input.Read(&post, 1) != 1 || !Acs::ReadText(input, url)) return false;
    const auto flags = input.Read32();
    const auto expiry = input.Read32();
    IndexTree body;
    if (input.Failed() || !Acs::ReadTree(input, body) || !End(input) || requests.size() >= maxTasks) return false;

    // 469960: high word is the owning connection. 4D3740 rejects negative values other than -1.
    uint64_t handle;
    do {
        if (!++nextRequest) ++nextRequest;
        handle = (uint64_t(connection) << 32) | nextRequest;
    } while (requests.contains(handle));
    if (output.Write(&handle, 8) != 8) return false;
    if (!post && int(expiry) < -1) return true;
    Request request;
    request.path = Cached(store, url, post ? 1 : flags);
    constexpr View local = "file://trainz/";
    if (request.path.empty() && url.starts_with(local)) {
        auto resource = View(url).substr(local.size());
        info.Resource(store, resource.substr(0, resource.find('?')), request.path, request.base);
    }
    if (!request.path.empty()) request.done = true;
    else if (LocalAsset::Lower(View(url).substr(0, 7)) == "file://") {
        request.error = LocalAsset::Lower(View(url).substr(0, local.size())) == local ? 4 : 2;
        request.done = true;
    } else pending = true;
    if (!request.Write(output)) return false;
    requests.emplace(handle, std::move(request));
    return true;
}

// 480D00: upload IDs belong to the daemon, unlike transfer handles.
bool DownloadQueue::UploadCommand(TStream& input, TStream& output)
{
    uint8_t op;
    if (input.Read(&op, 1) != 1) return false;
    const auto value = input.Read32();
    if (input.Failed()) return false;
    if (op == 1) {
        if (uploads.size() >= maxTasks || value > maxAssets - assetCount ||
            input.Size() - input.Position() != 8 * value + 1) return false;
        Upload upload;
        // 48129E prepends each KUID. Fill backwards once instead of shifting the prefix.
        upload.assets.resize(value);
        for (unsigned i = value; i; --i) upload.assets[i - 1] = input.ReadKUID();
        uint8_t preview;
        if (input.Read(&preview, 1) != 1 || !End(input)) return false;
        do { ++nextUpload; } while (!nextUpload || uploads.contains(nextUpload));
        if (output.Write32(nextUpload) != 4) return false;
        uploads.emplace(nextUpload, std::move(upload));
        assetCount += value;
        pending = true;
        return true;
    }
    if (!End(input)) return false;
    auto it = uploads.find(value);
    if (op == 2) {
        if (it != uploads.end()) {
            assetCount -= static_cast<unsigned>(it->second.assets.size());
            uploads.erase(it);
        }
        return true;
    }
    if (it == uploads.end()) return false;
    const auto& job = it->second;
    if (op == 3) return output.Write32(std::bit_cast<unsigned>(job.done ? 1.0f : 0.0f)) == 4 && output.Write32(0) == 4;
    if (op != 4 || output.Write32(0) != 4) return false;
    if (!job.done) return output.Write32(0) == 4;
    const auto count = static_cast<unsigned>(std::count_if(job.errors.begin(), job.errors.end(), [](auto e) { return e; }));
    if (!count) return output.Write32(1) == 4 && UploadLog(output, "$tad_upload_failed_network", nullptr);
    if (output.Write32(count) != 4) return false;
    for (size_t i = 0; i < job.errors.size(); ++i)
        if (job.errors[i] && !UploadLog(output, job.errors[i], &job.assets[i])) return false;
    return true;
}

void DownloadQueue::Disconnect(unsigned connection)
{
    const auto prefix = uint64_t(connection) << 32;
    requests.erase(requests.lower_bound(prefix), requests.upper_bound(prefix | UINT32_MAX));
}

std::vector<DownloadQueue::Notice> DownloadQueue::Tick(AssetStore& store)
{
    std::vector<Notice> notices;
    if (pending) {
        pending = false;
        for (auto& [handle, request] : requests) {
            if (request.done) continue;
            // No resolver or live transport: 4D358F / 4D5407 leave the task's network error at 2.
            request.error = 2;
            request.done = true;
            // 4695CD: snapshot the handle and status together; send after releasing the store lock.
            Jet::DynamicBuffer bytes;
            TBuffer out(bytes);
            if (out.Write(&handle, 8) == 8 && request.Write(out))
                notices.push_back({unsigned(handle >> 32), {bytes.data, bytes.data + bytes.size}});
        }
        for (auto& [id, upload] : uploads) {
            if (upload.done) continue;
            upload.errors.reserve(upload.assets.size());
            for (const auto& asset : upload.assets) upload.errors.push_back(UploadError(store.Index(), asset));
            upload.done = true;
        }
    }

    auto& t = store.MutableIndex().tables;
    if (!refresh && t.downloadEntries.empty()) return notices;
    const auto now = Jet::Time::TimeStamp();
    if (now < retryAt) return notices;
    // 46EFB0 / 46FB10: a stale manifest needs a live request (cache bypass flag 2).
    // Offline, keep the refresh pending for the same retry interval instead of claiming success.
    if (refresh) {
        if (t.downloadTime <= now && now - t.downloadTime < 21600) refresh = false;
        else retryAt = now + 60;
    }
    if (t.downloadEntries.empty()) return notices;
    if (ApplyListing(store, t.downloadEntries.front())) {
        t.downloadEntries.erase(t.downloadEntries.begin());
    } else if (++retries <= 3) {
        retryAt = now + 120;
    } else if (store.MarkDirty(1)) {
        // 4701B0 resets the listing cursor, not the ticket or installed assets.
        t.downloadEntries.clear();
        t.downloadName = "0";
        t.downloadTime = 0;
        retries = 0;
        refresh = false;
    }
    return notices;
}

bool DownloadQueue::Dispatch(unsigned cmd, unsigned connection, AssetStore& store, TStream& input, TStream& output)
{
    auto& t = store.MutableIndex().tables;
    switch (cmd) {
    case 57: return UploadCommand(input, output);
    case 135: {
        std::string first, second;
        uint8_t flag;
        if (!Acs::ReadText(input, first) || !Acs::ReadText(input, second) || input.Read(&flag, 1) != 1 ||
            !End(input)) return false;
        // 470859 / 4708A0: inactive (empty pair) vs mismatched session. Never retain the pair.
        return output.Write("", 1) == 1 && output.Write32(!first.empty() || !second.empty()) == 4;
    }
    case 136: {
        const auto value = input.Read32();
        if (!End(input)) return false;
        if (value <= 2) mode = value;
        return true;
    }
    case 150: {
        const auto transaction = input.Read32();
        input.Read32();
        if (!End(input)) return false;
        // 47118B: an unsolicited reply is logged and acknowledged, never saved for a later prompt.
        std::fprintf(stderr, "Unexpected prompt reply: connection %u transaction %u\n", connection, transaction);
        return true;
    }
    // 460B70 / 460BC0 read no request fields, including no end-of-stream check.
    case 160: return output.Write32(t.status) == 4;
    case 161: return output.Write(&t.statusValue, 4) == 4;
    case 230: return Start(connection, store, input, output);
    case 231:
    case 232: {
        uint64_t handle;
        uint8_t cancel;
        if (input.Read(&handle, 8) != 8 || (cmd == 231 && input.Read(&cancel, 1) != 1) || !End(input)) return false;
        const bool owner = handle >> 32 == connection;
        if (cmd == 231) {
            // 469690: either flag releases the handle. No owned socket or ephemeral file to cancel.
            if (owner) requests.erase(handle);
            return true;
        }
        const auto it = requests.find(handle);
        return owner && it != requests.end() && it->second.Write(output);
    }
    case 235:
        if (!End(input)) return false;
        refresh = true;
        retryAt = retries = 0;
        return true;
    case 236: {
        const uint8_t idle = !refresh && t.downloadEntries.empty();
        return End(input) && output.Write(&idle, 1) == 1;
    }
    case 240: {
        // 461D40: three AnsiStrings, then two (PString, u16) proxy pairs. No account or proxies.
        const uint16_t port = 0;
        return End(input) && output.WriteString("") && output.WriteString("") && output.WriteString("") &&
               output.WriteString({}) && output.Write(&port, 2) == 2 && output.WriteString({}) && output.Write(&port, 2) == 2;
    }
    case 241:
        if (!End(input)) return false;
        // 477C10 / 46F603: a refresh without a session gives an empty ticket set.
        if (!t.status && !t.statusValue) return true;
        if (!store.MarkDirty(1)) return false;
        t.status = 0;
        t.statusValue = 0;
        return true;
    case 245: {
        // 4DDDC0 only invalidates a matching active session. Offline there is none to invalidate.
        std::string value;
        return Acs::ReadText(input, value) && End(input);
    }
    default: return false;
    }
}

} // namespace Trainz
