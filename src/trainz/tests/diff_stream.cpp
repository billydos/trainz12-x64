// Win32 only. No daemon startup, imports or code changes in the original image.
#undef NDEBUG
#include "../Stream.h"

#include <windows.h>
#include <bcrypt.h>

#include <cassert>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {
using namespace Trainz;
static_assert(sizeof(void*) == 4);

// The EXE has no relocations. Map code anywhere; the direct calls are relative.
// Reserve the few absolute data references inside the test's own fixed-base BSS.
unsigned char stockData[0x130000];
uintptr_t delta;

bool IsStock(HANDLE file)
{
    constexpr unsigned char expected[] = {
        0x7b,0x06,0x6f,0x74,0x5b,0x65,0x19,0xf9,0x25,0xa3,0xd2,0xe8,0x43,0x65,0x0f,0xeb,
        0x92,0xa7,0x45,0xbe,0x71,0x00,0xea,0x48,0xc8,0xd9,0xca,0xef,0x24,0x49,0xcd,0x2d
    };
    LARGE_INTEGER size;
    if (!GetFileSizeEx(file, &size) || size.QuadPart != 0x22a000) return false;
    const HANDLE raw = CreateFileMappingW(file, nullptr, PAGE_READONLY, 0, 0, nullptr);
    if (!raw) return false;
    auto* bytes = static_cast<PUCHAR>(MapViewOfFile(raw, FILE_MAP_READ, 0, 0, 0));
    CloseHandle(raw);
    if (!bytes) return false;
    unsigned char hash[sizeof(expected)];
    const auto status = BCryptHash(BCRYPT_SHA256_ALG_HANDLE, nullptr, 0, bytes, size.LowPart, hash, sizeof(hash));
    UnmapViewOfFile(bytes);
    return status == 0 && !std::memcmp(hash, expected, sizeof(hash));
}

void BindStreamImports(const unsigned char* image)
{
    assert(reinterpret_cast<uintptr_t>(stockData) <= 0x5ca000 &&
           reinterpret_cast<uintptr_t>(stockData + sizeof(stockData)) >= 0x62da2c);
    delta = reinterpret_cast<uintptr_t>(image) - 0x400000;
    std::memcpy(reinterpret_cast<void*>(0x627234), image + 0x227234, sizeof(KUID));
    auto* table = reinterpret_cast<unsigned*>(0x5dc64c);
    for (unsigned i = 0; i < 9; ++i)
        table[i] = reinterpret_cast<const unsigned*>(image + 0x1dc64c)[i] + delta;
    auto* const page = reinterpret_cast<unsigned char*>(0x5ca000);
    const HMODULE jet = GetModuleHandleA("KernelStandard_7c.dll");
    assert(jet);
    for (unsigned offset : {0x200, 0x204, 0x3b0, 0x3cc, 0x4b4, 0x500, 0x504, 0x610, 0x614, 0x61c, 0x620}) {
        auto& slot = *reinterpret_cast<DWORD*>(page + offset);
        const auto rva = *reinterpret_cast<const DWORD*>(image + 0x1ca000 + offset);
        const char* name = reinterpret_cast<const char*>(image) + rva + sizeof(WORD);
        const auto address = GetProcAddress(jet, name);
        assert(address);
        slot = reinterpret_cast<DWORD>(address);
    }
    *reinterpret_cast<decltype(&std::memset)*>(page + 0x864) = &std::memset;
    *reinterpret_cast<decltype(&std::memcpy)*>(page + 0x888) = &std::memcpy;
}

struct Stock {
    const unsigned* slots;
    unsigned unread, cursor;
    unsigned char cache[4096];
    unsigned error;
    Jet::DynamicBuffer* buffer;
    bool owned;

    template<class R, class... Args>
    R Call(unsigned va, Args... args)
    {
        return reinterpret_cast<R(__thiscall*)(Stock*, Args...)>(va + delta)(this, args...);
    }

    template<class R>
    R Virtual(unsigned slot)
    {
        return reinterpret_cast<R(__thiscall*)(Stock*)>(slots[slot])(this);
    }

    explicit Stock(Jet::DynamicBuffer& bytes)
    {
        Call<void>(0x57ef00, &bytes, false);
        assert(slots == reinterpret_cast<const unsigned*>(0x5dc64c) && buffer == &bytes && !owned);
    }
    ~Stock() { Call<void>(0x57ee80); }
};
static_assert(sizeof(Stock) == sizeof(TBuffer));

struct Pair {
    Jet::DynamicBuffer expected, actual;
    Stock stock{expected};
    TBuffer stream{actual};

    explicit Pair(unsigned capacity = 0) : expected(capacity), actual(capacity) {}
    Pair(void* data, unsigned length) : expected(data, length, true), actual(data, length, true) {}

    void Check()
    {
        assert(stock.Virtual<unsigned>(1) == stream.Position());
        assert(stock.Virtual<bool>(2) == stream.IsOpen());
        assert(stock.Virtual<bool>(7) == stream.AtEnd());
        assert(stock.error == stream.Error() && (stock.error != 0) == stream.Failed());
        assert(expected.position == actual.position && expected.size == actual.size);
        assert(expected.capacity == actual.capacity);
        if (expected.size && !expected.external) assert(!std::memcmp(expected.data, actual.data, expected.size));
    }

    void Seek(int offset, TStream::Origin from)
    {
        stock.Call<void>(0x401890, offset, from);
        stream.Seek(offset, from);
        Check();
    }

    void Read(unsigned count)
    {
        std::vector<unsigned char> a(count, 0xcc), b(count, 0xcc);
        const auto n = stock.Call<unsigned>(0x4017e0, a.data(), count);
        assert(stream.Read(b.data(), count) == n && a == b);
        Check();
    }

    void Write(const void* data, unsigned count)
    {
        const auto n = stock.Call<unsigned>(0x4016d0, data, count);
        assert(stream.Write(data, count) == n);
        Check();
    }

    void ReadString()
    {
        Jet::PString text;
        stock.Call<void>(0x585e60, &text);
        assert(stream.ReadString() == (text.Text() ? text.Text() : ""));
        Check();
    }
};

void KUIDs()
{
    constexpr KUID cases[] = {
        {0, 0, 0}, {0x123456, 0x78563412, 1}, {-2, -1234567, 63},
        {0xffffff, 42, 64}, {-0x1000000, 0x7fffffff, 126}, {-1, -1, 127},
        {0x1000000, -42, 128}, {-0x1000001, 123, -1},
    };
    for (const KUID& id : cases) {
        Pair writer;
        const auto result = writer.stock.Call<unsigned>(0x585d30, &id);
        assert(writer.stream.WriteKUID(id) == result && writer.expected.size == 8);
        writer.Check();
        for (unsigned length = 0; length <= 8; ++length) {
            Pair reader(writer.expected.data, length);
            KUID decoded;
            reader.stock.Call<void>(0x585d00, &decoded);
            assert(reader.stream.ReadKUID() == decoded);
            reader.Check();
        }
    }
}

void Primitives()
{
    using enum TStream::Origin;
    std::vector<unsigned char> bytes(0x4101);
    for (unsigned i = 0; i < bytes.size(); ++i) bytes[i] = static_cast<unsigned char>(i * 13 + i / 256);
    Pair p(0x4100);
    p.Write(bytes.data(), 0);
    p.Write(bytes.data(), 0x4100);
    p.Write(bytes.data(), 1);
    p.Seek(0, Start);
    p.Read(0);
    p.Read(32);
    p.Read(4065);  // straddle the refill
    p.Seek(-16, Current);
    p.Read(32);
    p.Seek(5, Start);
    p.Read(4080);  // direct
    p.Read(4);
    p.Write("xyz", 3);  // discard read-ahead before writing
    p.Seek(9, End);
    p.Read(3);
    assert(p.stock.Virtual<unsigned>(3) == p.stream.Size());
    p.Check();
    p.Read(10);
    unsigned word;
    p.stock.Call<void>(0x401780, &word, 0x1234abcd);
    assert(p.stream.Read32(0x1234abcd) == word);
    p.Check();
    p.stock.Virtual<void>(8);
    p.stream.Clean();
    p.Check();

    Pair readOnly(bytes.data(), 8);
    readOnly.Write("x", 1);
    readOnly.Seek(100, Start);
    readOnly.Read(4);
}

void Strings()
{
    const std::string large(0x10000, 't');
    const std::string_view cases[] = {{}, "", "internet", "language", large};
    for (auto value : cases) {
        Pair writer;
        Jet::PString text(value.data());
        writer.stock.Call<void>(0x586300, &text, true);
        assert(writer.stream.WriteString(value));
        writer.Check();
        for (unsigned n : {3u, 4u, unsigned(writer.expected.size - 1), unsigned(writer.expected.size)}) {
            Pair reader(writer.expected.data, n);
            reader.ReadString();
        }
    }
    unsigned tooLarge = 0x10000;
    Pair bad(&tooLarge, 4);
    bad.ReadString();
    bad.ReadString();  // the first error survives the next short read
}
}  // namespace

int wmain(int argc, wchar_t** argv)
{
    if (argc != 2) return 2;
    const HANDLE file = CreateFileW(argv[1], GENERIC_READ, FILE_SHARE_READ, nullptr,
                                    OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return 2;
    if (!IsStock(file)) {
        CloseHandle(file);
        std::fputs("Expected stock TADDaemon.exe build 61388 (SHA-256 mismatch)\n", stderr);
        return 2;
    }
    const HANDLE mapping = CreateFileMappingW(file, nullptr, PAGE_READONLY | SEC_IMAGE, 0, 0, nullptr);
    CloseHandle(file);
    if (!mapping) return 2;
    const auto* image = static_cast<const unsigned char*>(MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, 0));
    CloseHandle(mapping);
    if (!image) return 2;
    BindStreamImports(image);
    KUIDs();
    Primitives();
    Strings();
    UnmapViewOfFile(image);
    std::puts("TStream/TBuffer, KUID and PString matched TADDaemon 61388");
}
