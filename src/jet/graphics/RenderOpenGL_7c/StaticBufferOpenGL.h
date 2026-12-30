#pragma once

#include <jet/Geometry.h>

#include <cstring>

namespace Jet::GL {

class StaticBufferOpenGL final : public StaticBuffer {
public:
    StaticBufferOpenGL(unsigned count, unsigned stride)
        : capacity(count), stride(stride)
    {
        if (stride && count && count <= SIZE_MAX / stride) {
            const size_t bytes = size_t(count) * stride;
            data = static_cast<unsigned char*>(Alloc::New(bytes));
            if (data) std::memset(data, 0, bytes);
        }
    }

    ~StaticBufferOpenGL() override
    {
        if (data) Alloc::Delete(data);
    }

    bool Upload(const void* source, unsigned count, bool force)
    {
        if (!force && !dirty) return true;
        if (count > capacity || (count && (!data || !source))) return false;
        if (count) std::memcpy(data, source, size_t(count) * stride);
        dirty = false;
        return true;
    }

    // Display +0xe8 always uses 16-bit indices; the upload result is a byte offset.
    const void* IndexRange(unsigned first, unsigned count, unsigned byteOffset) const
    {
        const size_t bytes = size_t(capacity) * stride;
        if (!data || byteOffset > bytes) return nullptr;
        const size_t available = (bytes - byteOffset) / sizeof(unsigned short);
        if (first > available || count > available - first) return nullptr;
        return data + byteOffset + first * sizeof(unsigned short);
    }

    unsigned char* data = nullptr;

private:
    unsigned capacity;
    unsigned stride;
    bool dirty = true;
};

}
