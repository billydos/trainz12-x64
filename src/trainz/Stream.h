#pragma once

#include <jet/KernelStandard.h>

#include <string>
#include <string_view>

namespace Trainz {

struct KUID {
    int author;
    int asset;
    int revision;

    bool operator==(const KUID&) const = default;
};
static_assert(sizeof(KUID) == 12);

// 61388: TStream 5CBBD4, TBuffer 5DC64C. The physical cursor includes the unread cache.
class TStream {
public:
    enum class Origin { Start, Current, End };

    TStream() = default;
    TStream(const TStream&) = delete;
    TStream& operator=(const TStream&) = delete;
    virtual ~TStream() = default;
    virtual unsigned Position() const = 0;
    virtual bool IsOpen() const = 0;
    virtual unsigned Size();

    unsigned Read(void* dst, unsigned count);
    unsigned Write(const void* src, unsigned count);
    void Seek(int offset, Origin from = Origin::Start);
    unsigned Read32(unsigned fallback = 0);
    unsigned Write32(unsigned word) { return Write(&word, sizeof(word)); }
    KUID ReadKUID();
    unsigned WriteKUID(const KUID& id);
    std::string ReadString();
    bool WriteString(std::string_view text);  // null data = null PString, distinct from ""
    unsigned Error() const { return error; }
    bool Failed() const { return error != 0; }

protected:
    virtual unsigned WriteRaw(const void* src, unsigned count) = 0;
    virtual unsigned ReadRaw(void* dst, unsigned count) = 0;
    virtual void SeekRaw(int offset, Origin from) = 0;

public:
    virtual bool AtEnd() const = 0;

protected:
    void Fail(unsigned code) { if (!error) error = code; }
    void ClearCache() { unread = cursor = 0; }
    unsigned unread = 0;

private:
    unsigned cursor = 0;
    unsigned char cache[0x1000];
    unsigned error = 0;  // +100C, first failure wins
};
JET_LAYOUT32(sizeof(TStream) == 0x1010);

class TBuffer : public TStream {
public:
    explicit TBuffer(Jet::DynamicBuffer& bytes) : TBuffer(&bytes, false) {}
    // Ownership transfers only for a buffer allocated with Jet::Alloc::New.
    TBuffer(Jet::DynamicBuffer* bytes, bool takeOwnership) : buffer(bytes), owned(takeOwnership) {}
    ~TBuffer() override;
    unsigned Position() const override { return buffer->position - unread; }
    bool IsOpen() const override { return true; }
    bool AtEnd() const override { return Position() >= buffer->size; }
    virtual void Clean();

private:
    unsigned WriteRaw(const void* src, unsigned count) override;
    unsigned ReadRaw(void* dst, unsigned count) override;
    void SeekRaw(int offset, Origin from) override;

    Jet::DynamicBuffer* buffer;  // +1010
    bool owned;                  // +1014
};
JET_LAYOUT32(sizeof(TBuffer) == 0x1018);

}  // namespace Trainz
