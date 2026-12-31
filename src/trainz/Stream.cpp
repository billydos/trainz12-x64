#include "Stream.h"

#include <algorithm>
#include <cstring>
#include <new>

namespace Trainz {

// 4017E0 / 5859E0. Across a full page keep the last 16 bytes for short backward seeks.
unsigned TStream::Read(void* dst, unsigned count)
{
    if (!count) return 0;
    auto* out = static_cast<unsigned char*>(dst);
    unsigned copied = 0;
    if (count > unread) {
        if (unread) {
            copied = unread;
            std::memcpy(out, cache + cursor, copied);
            out += copied;
            count -= copied;
            cursor = sizeof(cache);
        }
        constexpr unsigned history = 16;
        if (count >= sizeof(cache) - history) {
            const unsigned n = ReadRaw(out, count);
            ClearCache();
            return copied + n;
        }
        cursor = cursor == sizeof(cache) ? history : 0;
        if (cursor) std::memcpy(cache, cache + sizeof(cache) - history, history);
        unread = ReadRaw(cache + cursor, sizeof(cache) - cursor);
        count = std::min(count, unread);
    }
    std::memcpy(out, cache + cursor, count);
    cursor += count;
    unread -= count;
    return copied + count;
}

unsigned TStream::Write(const void* src, unsigned count)
{
    if (!count) return 0;
    if (unread) {
        SeekRaw(0, Origin::Current);
        ClearCache();
    }
    return WriteRaw(src, count);
}

// 401890: an in-cache seek doesn't move the underlying buffer.
void TStream::Seek(int offset, Origin from)
{
    if (from != Origin::End) {
        const int delta = from == Origin::Start ? static_cast<int>(offset - Position()) : offset;
        if (delta >= -static_cast<int>(cursor) && delta <= static_cast<int>(unread)) {
            cursor += delta;
            unread -= delta;
            return;
        }
    }
    SeekRaw(offset, from);
    ClearCache();
}

unsigned TStream::Size()
{
    const unsigned saved = Position();
    Seek(0, Origin::End);
    const unsigned size = Position();
    Seek(static_cast<int>(saved));
    return size;
}

unsigned TStream::Read32(unsigned fallback)
{
    unsigned word;
    if (Read(&word, sizeof(word)) == sizeof(word)) return word;
    Fail(4);
    return fallback;
}

// 585970 / 5858F0: fallback is per word, not per KUID. The author is signed 25-bit.
KUID TStream::ReadKUID()
{
    const unsigned asset = Read32(0xffffffff);
    const unsigned packed = Read32(0xffffffff);
    return {static_cast<int>(packed << 7) >> 7, static_cast<int>(asset), static_cast<int>(packed >> 25)};
}

unsigned TStream::WriteKUID(const KUID& id)
{
    Write32(id.asset);
    return Write32((id.author & 0x1ffffffu) | (static_cast<unsigned>(id.revision) << 25));
}

// 585E60 uses a zero-filled destination and a bounded C string. Only a short
// length word sets error 4; a short body yields the available prefix.
std::string TStream::ReadString()
{
    const unsigned length = Read32();
    if (length > 0xffff) {
        Seek(static_cast<int>(length), Origin::Current);
        Fail(3);
        return {};
    }
    if (!length) return {};
    std::string text(length, '\0');
    Read(text.data(), length);
    text.resize(std::min(text.find('\0'), text.size() - 1));
    return text;
}

bool TStream::WriteString(std::string_view text)
{
    if (!text.data()) return Write32(0) == 4;
    const auto n = static_cast<unsigned>(std::min<std::size_t>(text.size(), 0xfffe));
    return Write32(n + 1) == 4 && Write(text.data(), n) == n && Write("", 1) == 1;
}

TBuffer::~TBuffer()
{
    if (owned && buffer) {
        buffer->~DynamicBuffer();
        Jet::Alloc::Delete(buffer);
    }
}

void TBuffer::Clean()
{
    ClearCache();
    buffer->Clean();
}

unsigned TBuffer::ReadRaw(void* dst, unsigned count)
{
    return buffer->Read(dst, count, 1);
}

// 57EDD0 asks Jet for *additional* room, not a new total capacity.
unsigned TBuffer::WriteRaw(const void* src, unsigned count)
{
    try {
        if (buffer->position + count > buffer->capacity && buffer->capacity > 0x4000)
            buffer->AddLength(buffer->capacity + 0x10000);
        return buffer->Write(src, count, 1);
    } catch (const std::bad_alloc&) {
        Fail(3);
        return 0;
    }
}

void TBuffer::SeekRaw(int offset, Origin from)
{
    unsigned target = offset;
    if (from == Origin::Current) target += Position();
    if (from == Origin::End) target = buffer->size - target;
    buffer->Seek(target);
}

}  // namespace Trainz
