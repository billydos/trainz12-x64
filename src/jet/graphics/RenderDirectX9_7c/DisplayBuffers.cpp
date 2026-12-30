#include "DisplayDX9.h"
#include "../DisplayRtti.h"

#include <jet/Geometry.h>
#include <jet/VCall.h>

#include <cstring>

namespace Jet {
using namespace DX9;
namespace {
using namespace DisplayRtti;
using VB = IDirect3DVertexBuffer9;
using IB = IDirect3DIndexBuffer9;

struct Guard {
    explicit Guard(CriticalSection& section) : section(section), held(section.Lock(INFINITE)) {}
    ~Guard() { if (held) section.Unlock(); }
    CriticalSection& section;
    bool held;
};

template <class Buffer>
struct DynamicStreamBuffer {
    JET_HEAP_ARRAYS
    Buffer* resource;
    unsigned capacity; // Vertex bytes or index count.
    unsigned cursor;
    bool vertex;
    unsigned pool;
    unsigned start;
    bool discard;

    Buffer* Initialize(Buffer* buffer, unsigned size, bool vertices, unsigned location)
    {
        resource = buffer;
        capacity = size;
        cursor = 0;
        vertex = vertices;
        pool = location;
        start = 0;
        discard = true;
        return buffer;
    }
};
JET_LAYOUT32(sizeof(DynamicStreamBuffer<VB>) == 0x1c);

struct Binding {
    VB* source;
    unsigned offset;
    unsigned stride;

    bool operator==(const Binding& other) const
    {
        return source == other.source && offset == other.offset && stride == other.stride;
    }
};

// The base header has untyped slots. Supply the actual 30-entry DX9 table at construction.
}
class __declspec(novtable) VertexBufferManagerDirectX9 : public VertexBufferManager {
public:
    explicit VertexBufferManagerDirectX9(unsigned streams);
    ~VertexBufferManagerDirectX9() override;

    class StaticBufferData final : public StaticBuffer {
    public:
        ~StaticBufferData() override;
        IDirect3DResource9* resource = nullptr;
        unsigned capacity;
        unsigned stride;
        bool dirty;
        bool vertex;
    };

    using VertexBufferManager::dynamicBufferSize;
    using VertexBufferManager::dynamicIndexSize;
    using VertexBufferManager::GetConfiguration;
    using VertexBufferManager::lock;
    using VertexBufferManager::stats;

    Display* dxDisplay = nullptr;
    unsigned allocated = 0;
    int streamCount;
    unsigned maxVertices = 0xffff;
    unsigned maxIndices = 600000;
    unsigned indexSize = 2;
    bool lost = false;
    bool manualOffset = false;
    DynamicStreamBuffer<VB>* vertices;
    FastDynamicArray<StaticBufferData*> buffers;
    DynamicStreamBuffer<IB> indices;

    void BindStream(unsigned stream, VB* resource, unsigned offset, unsigned stride)
    {
        if (Changed(dxDisplay, 0x38a4 + stream * sizeof(Binding), Binding{resource, offset, stride}))
            CachedDevice(dxDisplay)->SetStreamSource(stream, resource, offset, stride);
    }

    void BindDeclaration(const VertexType* type)
    {
        auto* declaration = reinterpret_cast<IDirect3DVertexDeclaration9*>(type->GetApiData());
        if (Changed(dxDisplay, 0x3840, declaration)) {
            Field<DWORD>(dxDisplay, 0x3844) = 0;
            CachedDevice(dxDisplay)->SetVertexDeclaration(declaration);
        }
    }
};
using Manager = VertexBufferManagerDirectX9;
using StaticBufferData = Manager::StaticBufferData;
JET_LAYOUT32(sizeof(StaticBufferData) == 0x18);

struct StreamEntry {
    const void* data;
    StaticBufferData* buffer;
    unsigned char dirty;
};
JET_LAYOUT32(sizeof(StreamEntry) == 12);

JET_LAYOUT32(sizeof(Manager) == 0xb8);
JET_LAYOUT32(offsetof(Manager, vertices) == 0x94);
JET_LAYOUT32(offsetof(Manager, indices) == 0x9c);

Manager* activeManager; // RVA 0x1be54, shared by all static buffers.

VertexBufferManagerDirectX9::StaticBufferData::~StaticBufferData()
{
    auto* buffer = this;
    VCall<void>(activeManager, vertex ? 0x54 : 0x58, &buffer);
}

namespace {
// RVA 0x11680 / 0x11790: charge the requested size before creation, even when it fails.
VB* __cdecl CreateVertex(Manager* m, unsigned size, unsigned pool, bool dynamic)
{
    Guard guard(m->lock);
    m->allocated += size;
    if (!dynamic) m->stats.v[12] += size;
    VB* result = nullptr;
    Device(m->dxDisplay)->CreateVertexBuffer(size, D3DUSAGE_WRITEONLY | (dynamic ? D3DUSAGE_DYNAMIC : 0), 0,
                                              pool ? D3DPOOL_SYSTEMMEM : D3DPOOL_DEFAULT, &result, nullptr);
    return result;
}

IB* __cdecl CreateIndex(Manager* m, unsigned count, bool dynamic)
{
    Guard guard(m->lock);
    const unsigned size = count * m->indexSize;
    m->allocated += size;
    if (!dynamic) m->stats.v[12] += size;
    IB* result = nullptr;
    Device(m->dxDisplay)->CreateIndexBuffer(size, D3DUSAGE_WRITEONLY | (dynamic ? D3DUSAGE_DYNAMIC : 0),
                                             D3DFMT_INDEX16, D3DPOOL_DEFAULT, &result, nullptr);
    return result;
}

VB* __cdecl CreateStaticVertex(Manager* m, unsigned size, unsigned pool)
{
    return VCall<VB*>(m, 0x64, size, pool, false);
}

VB* __cdecl CreateDynamicVertex(Manager* m, DynamicStreamBuffer<VB>* buffer, unsigned size, unsigned pool)
{
    return buffer->Initialize(VCall<VB*>(m, 0x64, size, pool, true), size, true, pool);
}

IB* __cdecl CreateDynamicIndex(Manager* m, DynamicStreamBuffer<IB>* buffer, unsigned kind, unsigned count, unsigned pool)
{
    return buffer->Initialize(VCall<IB*>(m, 0x6c, count, kind == 1), count, false, pool);
}

bool __cdecl CreateDynamicBuffers(Manager* m, bool)
{
    for (int i = 0; i < m->streamCount; ++i)
        if (!VCall<VB*>(m, 0x60, m->vertices + i, m->dynamicBufferSize, 0u)) return false;
    return VCall<IB*>(m, 0x68, &m->indices, 1u, m->dynamicIndexSize, 0u) != nullptr;
}

IDirect3DResource9* CreateStatic(Manager* m, bool vertex, unsigned capacity)
{
    if (vertex) return VCall<VB*>(m, 0x5c, capacity, 0u);
    return VCall<IB*>(m, 0x6c, capacity, false);
}

StaticBufferData* AllocateStatic(Manager* m, bool vertex, unsigned capacity, unsigned stride)
{
    Guard guard(m->lock);
    auto* resource = m->lost ? nullptr : CreateStatic(m, vertex, capacity);
    if (!m->lost && !resource) return nullptr;
    auto* buffer = new StaticBufferData;
    m->buffers.Add(buffer);
    buffer->resource = resource;
    buffer->capacity = capacity;
    buffer->stride = stride;
    buffer->dirty = true;
    buffer->vertex = vertex;
    return buffer;
}

StaticBufferData* __cdecl AllocateVertex(Manager* m, unsigned count, unsigned stride)
{
    return AllocateStatic(m, true, count * stride, stride);
}

StaticBufferData* __cdecl AllocateIndex(Manager* m, unsigned count, bool)
{
    return AllocateStatic(m, false, count, 0);
}

void ReleaseStatic(Manager* m, StaticBufferData* buffer)
{
    if (!buffer->resource) return;
    buffer->resource->Release();
    const unsigned size = buffer->vertex ? buffer->capacity : buffer->capacity * m->indexSize;
    m->allocated -= size;
    m->stats.v[12] -= size;
}

void __cdecl RemoveVertex(Manager* m, StaticBufferData** entry)
{
    auto* buffer = *entry;
    Guard guard(m->lock);
    ReleaseStatic(m, buffer);
    m->buffers.Remove(m->buffers.Find(buffer));
}

void __cdecl RemoveIndex(Manager* m, StaticBufferData** entry)
{
    VCall<void>(m, 0x54, entry);
}

void __cdecl ReleaseBuffers(Manager* m, bool)
{
    Guard guard(m->lock);
    for (int i = 0; i < m->streamCount; ++i) {
        auto& stream = m->vertices[i];
        if (stream.resource) {
            stream.resource->Release();
            m->allocated -= stream.capacity;
            stream.resource = nullptr;
        }
    }
    for (auto it = m->buffers.First(); it != m->buffers.End(); ++it) {
        ReleaseStatic(m, *it);
        (*it)->resource = nullptr;
    }
    if (m->indices.resource) {
        m->indices.resource->Release();
        m->indices.resource = nullptr;
    }
    m->allocated = 0;
}

bool __cdecl Initialize(Manager* m, Display* display, const Options* options)
{
    if (!m->VertexBufferManager::Initialize(display, options)) return false;
    m->dxDisplay = display;
    activeManager = m;
    D3DCAPS9 caps;
    Device(display)->GetDeviceCaps(&caps);
    if (!(caps.DevCaps2 & D3DDEVCAPS2_STREAMOFFSET)) m->manualOffset = true;
    VCall<void>(m, 0x50, options);
    return VCall<bool>(m, 0x74, true);
}

bool __cdecl Lose(Manager* m)
{
    m->lost = true;
    VCall<void>(m, 0x70, false);
    return true;
}

bool __cdecl Restore(Manager* m)
{
    Guard guard(m->lock);
    VCall<bool>(m, 0x74, false);
    for (auto it = m->buffers.First(); it != m->buffers.End(); ++it) {
        auto* buffer = *it;
        if (!buffer->resource && buffer->capacity) {
            buffer->resource = CreateStatic(m, buffer->vertex, buffer->capacity);
            buffer->dirty = true;
        }
    }
    m->lost = false;
    return true;
}

void __cdecl Reuse(Manager* m)
{
    if (m->manualOffset)
        for (int i = 0; i < m->streamCount; ++i) m->vertices[i].cursor = m->vertices[i].capacity;
}

void __cdecl ResetOffsets(Manager* m)
{
    m->indices.cursor = 0;
    m->indices.discard = true;
    for (int i = 0; i < m->streamCount; ++i) {
        m->vertices[i].cursor = 0;
        m->vertices[i].discard = true;
    }
}

// Lock covers the alignment gap too, but the copy starts at the next whole vertex.
bool UploadDynamic(Manager* m, const VertexType* type, const void* data, unsigned count,
                   unsigned* first, bool bind, unsigned stream)
{
    auto& buffer = m->vertices[stream];
    VB* resource = buffer.resource;
    const unsigned stride = type->GetVertexSize(stream);
    const unsigned size = stride * count;
    *first = 0;
    if (size > buffer.capacity) return false;
    unsigned offset = buffer.cursor;
    unsigned gap = 0;
    if (m->manualOffset) {
        *first = (buffer.cursor + stride - 1) / stride;
        gap = *first * stride - buffer.cursor;
        offset = 0;
    }
    DWORD flags = D3DLOCK_NOOVERWRITE;
    if (offset >= 0xfffe || buffer.discard || buffer.cursor + gap + size >= buffer.capacity) {
        buffer.discard = false;
        buffer.cursor = offset = gap = *first = 0;
        flags = D3DLOCK_DISCARD;
    }
    void* destination;
    if (FAILED(resource->Lock(buffer.cursor, gap + size, &destination, flags | D3DLOCK_NOSYSLOCK))) return false;
    std::memcpy(static_cast<unsigned char*>(destination) + gap, data, size);
    resource->Unlock();
    buffer.cursor += gap + size;
    if (bind) m->BindStream(stream, resource, offset, stride);
    return true;
}

template <class Buffer>
bool UploadStatic(StaticBufferData* buffer, Buffer* resource, const void* data, unsigned count, unsigned unit)
{
    if (count > buffer->capacity) return false;
    void* destination = nullptr;
    if (FAILED(resource->Lock(0, count * unit, &destination, D3DLOCK_NOSYSLOCK))) return false;
    buffer->dirty = false;
    std::memcpy(destination, data, count * unit);
    resource->Unlock();
    return true;
}

bool UploadVertex(Manager* m, StaticBufferData* buffer, const void* data, unsigned count, bool force,
                  unsigned* first, bool bind, unsigned stream)
{
    buffer->AddReference();
    auto* resource = static_cast<VB*>(buffer->resource);
    *first = 0;
    const unsigned stride = buffer->stride;
    // RVA 0x1100f: unlike the index path, a failed vertex upload retains the reference.
    if ((force || buffer->dirty) && !UploadStatic(buffer, resource, data, count * stride, 1)) return false;
    if (bind) m->BindStream(stream, resource, 0, stride);
    buffer->ReleaseReference();
    return true;
}

bool __cdecl UploadStreams(Manager* m, const VertexType* type, const StreamEntry* streams, unsigned count,
                           unsigned* first, bool bind)
{
    if (m->lost) {
        *first = 0;
        return true;
    }
    const int n = static_cast<int>(type->GetNumStreams());
    for (int i = 0; i < n; ++i) {
        const auto& entry = streams[i];
        if (entry.buffer) {
            if (!UploadVertex(m, entry.buffer, entry.data, count, entry.dirty != 0, first, bind, i)) return false;
        } else if (!UploadDynamic(m, type, entry.data, count, first, bind, i)) return false;
    }
    if (bind) m->BindDeclaration(type);
    return true;
}

bool __cdecl UploadStream(Manager* m, const VertexType* type, StaticBufferData* buffer, const void* data,
                          unsigned count, bool force, unsigned* first, bool bind, unsigned stream)
{
    if (m->lost) {
        *first = 0;
        return true;
    }
    if (buffer) return UploadVertex(m, buffer, data, count, force, first, bind, stream);
    return UploadDynamic(m, type, data, count, first, bind, stream);
}

bool __cdecl UploadVertices(Manager* m, const VertexType* type, StaticBufferData* buffer, const void* data,
                            unsigned count, bool force, unsigned* first, bool bind)
{
    if (m->lost) {
        *first = 0;
        return true;
    }
    if (bind) m->BindDeclaration(type);
    return UploadVertex(m, buffer, data, count, force, first, bind, 0);
}

bool __cdecl UploadDynamicVertices(Manager* m, const VertexType* type, const void* data, unsigned count,
                                   unsigned* first, bool bind)
{
    if (m->lost) {
        *first = 0;
        return true;
    }
    if (bind) m->BindDeclaration(type);
    return UploadDynamic(m, type, data, count, first, bind, 0);
}

const void* __cdecl UploadDynamicIndices(Manager* m, const void* data, unsigned count, unsigned* first)
{
    if (m->lost) {
        *first = 0;
        return data;
    }
    auto& indices = m->indices;
    IB* resource = indices.resource;
    if (count > indices.capacity) {
        *first = 0;
        return INVALID_HANDLE_VALUE;
    }
    DWORD flags = D3DLOCK_NOOVERWRITE;
    if (indices.discard || indices.cursor + count >= indices.capacity) {
        indices.discard = false;
        indices.cursor = 0;
        flags = D3DLOCK_DISCARD;
    }
    const unsigned size = count * m->indexSize;
    void* destination;
    if (FAILED(resource->Lock(indices.cursor * m->indexSize, size, &destination, flags | D3DLOCK_NOSYSLOCK)))
        return INVALID_HANDLE_VALUE;
    std::memcpy(destination, data, size);
    resource->Unlock();
    *first = indices.cursor;
    indices.cursor += count;
    return resource;
}

const void* __cdecl UploadIndices(Manager* m, StaticBufferData* buffer, const void* data, unsigned count,
                                  bool force, unsigned* first)
{
    if (m->lost) {
        *first = 0;
        return data;
    }
    if (!buffer) return VCall<const void*>(m, 0x30, data, count, first);
    buffer->AddReference();
    auto* resource = static_cast<IB*>(buffer->resource);
    *first = 0;
    const bool success = (!force && !buffer->dirty) || UploadStatic(buffer, resource, data, count, m->indexSize);
    buffer->ReleaseReference();
    return success ? resource : INVALID_HANDLE_VALUE;
}

void __cdecl SetDeclaration(Manager* m, const VertexType* type) { if (!m->lost) m->BindDeclaration(type); }
unsigned __cdecl Allocated(Manager* m) { return m->allocated; }
void __cdecl Configure(Manager* m, const Options* options) { m->Manager::GetConfiguration(options); }
void __cdecl Flush(Manager* m) { m->VertexBufferManager::FlushState(); }
void __cdecl CompleteBuffer(Manager* m, const StaticBuffer* b) { m->VertexBufferManager::DrawComplete(b); }
void __cdecl CompleteType(Manager* m, const VertexType& t) { m->VertexBufferManager::DrawComplete(t); }
void __cdecl UpdateBuffers(Manager* m) { m->VertexBufferManager::Update(); }

void* __fastcall DeleteManager(Manager* m, void*, unsigned flags)
{
    m->Manager::~Manager();
    if (flags & 1) Alloc::Delete(m);
    return m;
}

// RVA 0x1539c. The base's FlushState and Update are at slots 4 and 18 respectively.
extern const Hierarchy managerClass, parentClass;
const Base derived{&typeid(Manager), 1, 0, -1, 0, 0x40, &managerClass};
const Base parent{&typeid(VertexBufferManager), 0, 0, -1, 0, 0x40, &parentClass};
const Base* const ancestry[] = {&derived, &parent};
const Hierarchy managerClass{0, 0, 2, ancestry}, parentClass{0, 0, 1, ancestry + 1};
const Locator locator{0, 0, 0, &typeid(Manager), &managerClass};
const Table<30> managerSlots{&locator, {
    reinterpret_cast<void*>(DeleteManager), reinterpret_cast<void*>(Initialize),
    reinterpret_cast<void*>(Lose), reinterpret_cast<void*>(Restore),
    reinterpret_cast<void*>(Flush), reinterpret_cast<void*>(AllocateVertex),
    reinterpret_cast<void*>(AllocateIndex), reinterpret_cast<void*>(UploadStreams),
    reinterpret_cast<void*>(UploadVertices), reinterpret_cast<void*>(UploadDynamicVertices),
    reinterpret_cast<void*>(UploadStream), reinterpret_cast<void*>(UploadIndices),
    reinterpret_cast<void*>(UploadDynamicIndices), reinterpret_cast<void*>(SetDeclaration),
    reinterpret_cast<void*>(CompleteBuffer), reinterpret_cast<void*>(CompleteType),
    reinterpret_cast<void*>(Reuse), reinterpret_cast<void*>(ResetOffsets),
    reinterpret_cast<void*>(UpdateBuffers), reinterpret_cast<void*>(Allocated),
    reinterpret_cast<void*>(Configure), reinterpret_cast<void*>(RemoveVertex),
    reinterpret_cast<void*>(RemoveIndex), reinterpret_cast<void*>(CreateStaticVertex),
    reinterpret_cast<void*>(CreateDynamicVertex), reinterpret_cast<void*>(CreateVertex),
    reinterpret_cast<void*>(CreateDynamicIndex), reinterpret_cast<void*>(CreateIndex),
    reinterpret_cast<void*>(ReleaseBuffers), reinterpret_cast<void*>(CreateDynamicBuffers)
}};
}

VertexBufferManagerDirectX9::VertexBufferManagerDirectX9(unsigned streams) : streamCount(static_cast<int>(streams))
{
    Field<void* const*>(this, 0) = managerSlots.slots;
    vertices = new DynamicStreamBuffer<VB>[streams];
    for (int i = 0; i < streamCount; ++i) {
        vertices[i].capacity = 0;
        vertices[i].resource = nullptr;
    }
    indices.resource = nullptr;
}

VertexBufferManagerDirectX9::~VertexBufferManagerDirectX9()
{
    ReleaseBuffers(this, true);
    delete[] vertices;
    vertices = nullptr;
    activeManager = nullptr;
}

void* DX9::CreateBufferManager(unsigned streams)
{
    return new Manager(streams);
}

} // namespace Jet
