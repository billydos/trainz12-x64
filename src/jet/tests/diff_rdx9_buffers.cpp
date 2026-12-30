#define CINTERFACE
#include <jet/Geometry.h>
#include <jet/VCall.h>
#include <d3d9.h>

#include "rdx9_private.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <string_view>
#include <vector>
#include <typeinfo>

namespace {
using namespace Jet;
using Word = std::uintptr_t;
using VB = IDirect3DVertexBuffer9;
using IB = IDirect3DIndexBuffer9;
static_assert(sizeof(Word) == 4);

unsigned char* retail;
void* (__cdecl* createLocal)(unsigned);
IDirect3DDevice9Vtbl deviceTable{};
IDirect3DDevice9 device{&deviceTable};
IDirect3DVertexBuffer9Vtbl vertexTable{};
IDirect3DIndexBuffer9Vtbl indexTable{};
std::vector<Word> trace;
bool streamOffset, failLock;
unsigned allocations, failCreation, live;

void Require(bool condition, const char* text)
{
    if (!condition) {
        std::printf("FAIL: %s (trace %zu, allocation %u)\n", text, trace.size(), allocations);
        std::exit(1);
    }
}

template <class T>
struct Resource {
    T api;
    std::vector<unsigned char> bytes;
    unsigned offset, size;
    bool locked, alive;
};

template <class T, class Table>
HRESULT Create(T** out, Table* table, unsigned bytes)
{
    static Resource<T> objects[80];
    ++allocations;
    if (allocations == failCreation) {
        *out = nullptr;
        return E_FAIL;
    }
    Require(allocations < std::size(objects), "resource limit");
    auto& r = objects[allocations];
    Require(!r.alive, "resource reuse");
    r.api.lpVtbl = table;
    r.bytes.assign(bytes, 0xcd);
    r.alive = true;
    ++live;
    *out = &r.api;
    return S_FALSE;
}

template <class T>
ULONG WINAPI Release(T* self)
{
    auto& r = *reinterpret_cast<Resource<T>*>(self);
    Require(r.alive && !r.locked, "single release after unlock");
    trace.insert(trace.end(), {2, Word(self)});
    r.alive = false;
    --live;
    return 0;
}

template <class T>
HRESULT WINAPI Lock(T* self, UINT offset, UINT size, void** data, DWORD flags)
{
    auto& r = *reinterpret_cast<Resource<T>*>(self);
    Require(r.alive && !r.locked && offset + size <= r.bytes.size(), "lock range");
    trace.insert(trace.end(), {11, Word(self), offset, size, flags});
    if (failLock) {
        failLock = false;
        return E_FAIL;
    }
    r.locked = true;
    r.offset = offset;
    r.size = size;
    *data = r.bytes.data() + offset;
    return S_FALSE;
}

template <class T>
HRESULT WINAPI Unlock(T* self)
{
    auto& r = *reinterpret_cast<Resource<T>*>(self);
    Require(r.locked, "matching lock");
    r.locked = false;
    unsigned checksum = 0;
    for (unsigned i = 0; i < r.size; ++i) checksum = checksum * 31 + r.bytes[r.offset + i];
    trace.insert(trace.end(), {12, Word(self), checksum});
    return S_OK;
}

void PrepareDevice()
{
    deviceTable.GetDeviceCaps = [](IDirect3DDevice9*, D3DCAPS9* caps) {
        trace.push_back(7);
        *caps = {};
        if (streamOffset) caps->DevCaps2 = D3DDEVCAPS2_STREAMOFFSET;
        return S_OK;
    };
    deviceTable.CreateVertexBuffer = [](IDirect3DDevice9*, UINT size, DWORD usage, DWORD fvf, D3DPOOL pool,
                                        VB** result, HANDLE* shared) {
        trace.insert(trace.end(), {26, size, usage, fvf, Word(pool), Word(shared)});
        return Create(result, &vertexTable, size);
    };
    deviceTable.CreateIndexBuffer = [](IDirect3DDevice9*, UINT size, DWORD usage, D3DFORMAT format, D3DPOOL pool,
                                       IB** result, HANDLE* shared) {
        trace.insert(trace.end(), {27, size, usage, Word(format), Word(pool), Word(shared)});
        return Create(result, &indexTable, size);
    };
    deviceTable.SetStreamSource = [](IDirect3DDevice9*, UINT stream, VB* resource, UINT offset, UINT stride) {
        trace.insert(trace.end(), {100, stream, Word(resource), offset, stride});
        return S_OK;
    };
    deviceTable.SetVertexDeclaration = [](IDirect3DDevice9*, IDirect3DVertexDeclaration9* declaration) {
        trace.insert(trace.end(), {87, Word(declaration)});
        return S_OK;
    };
    vertexTable.Release = Release<VB>;
    vertexTable.Lock = Lock<VB>;
    vertexTable.Unlock = Unlock<VB>;
    indexTable.Release = Release<IB>;
    indexTable.Lock = Lock<IB>;
    indexTable.Unlock = Unlock<IB>;
}

template <class T>
T& At(void* object, unsigned offset)
{
    return *reinterpret_cast<T*>(static_cast<unsigned char*>(object) + offset);
}

void Snapshot(void* manager)
{
    auto* streams = At<unsigned char*>(manager, 0x94);
    for (auto* buffer : {streams, streams + 0x1c, static_cast<unsigned char*>(manager) + 0x9c}) {
        trace.insert(trace.end(), {At<Word>(buffer, 0), At<Word>(buffer, 4), At<Word>(buffer, 8),
                                   At<unsigned char>(buffer, 12), At<Word>(buffer, 16), At<Word>(buffer, 20),
                                   At<unsigned char>(buffer, 24)});
    }
    trace.insert(trace.end(), {VCall<unsigned>(manager, 0x4c), At<Word>(manager, 0x40),
                               At<unsigned char>(manager, 0x90), At<unsigned char>(manager, 0x91), live});
}

void Run(bool original, unsigned failure)
{
    using Construct = void*(__thiscall*)(void*, void*);
    auto construct = reinterpret_cast<Construct>(retail + 0x10660);
    auto* manager = original ? construct(reinterpret_cast<void*>(2), Alloc::New(0xb8)) : createLocal(2);
    Require(manager && (At<void*>(manager, 0) == retail + 0x1539c) == original, "manager table");
    auto* base = static_cast<VertexBufferManager*>(manager);
    Require(std::string_view(typeid(*base).raw_name()) == ".?AVVertexBufferManagerDirectX9@Jet@@" &&
            dynamic_cast<void*>(base) == manager, "manager RTTI");
    trace.clear();
    allocations = 0;
    failCreation = failure;
    for (unsigned offset : {8, 12, 0x7c, 0x80, 0x84, 0x88, 0x8c, 0x98, 0x9c})
        trace.push_back(At<Word>(manager, offset));
    alignas(8) unsigned char display[0x4690]{};
    At<void*>(display, 0x20c) = manager;
    At<IDirect3DDevice9*>(display, 0xf08) = &device;
    At<IDirect3DDevice9*>(display, 0x468c) = &device;
    At<DWORD>(display, 0x3844) = 0x1234;
    Options options;
    options.ProcessRaw("-DynamicVertexBufferSize=70000 -DynamicIndexBufferSize=16");
    const bool success = VCall<bool>(manager, 4, display, &options);
    Require(success == !failure && At<void*>(manager, 4) == display && At<void*>(manager, 0x78) == display,
            "manager initialization");
    trace.push_back(VCall<unsigned>(manager, 0x4c));
    if (!success) {
        VDelete(manager);
        Require(!live, "partial initialization cleanup");
        return;
    }
    Require(At<unsigned>(manager, 8) == 70000 && At<unsigned>(manager, 12) == 16, "configured capacities");
    Snapshot(manager);
    VertexType::Stream formats[2]{{4}, {8}};
    struct Type {
        Word header[3], count;
        VertexType::Stream* streams;
        Word declaration;
    } type{{}, 2, formats, 0x10203040};
    static unsigned char data[70000];
    for (unsigned i = 0; i < sizeof(data); ++i) data[i] = static_cast<unsigned char>(i * 13 + 7);
    unsigned first = 999;
    const auto record = [&](Word result) { trace.insert(trace.end(), {result, first}); };
    const auto vertices = [&](unsigned count, bool bind) {
        record(VCall<bool>(manager, 0x24, &type, data, count, &first, bind));
    };
    const auto indices = [&](unsigned count) {
        record(Word(VCall<void*>(manager, 0x30, data, count, &first)));
    };
    vertices(2, true);
    formats[0].stride = 12;
    vertices(3, true);
    vertices(1, false);
    Snapshot(manager);
    VCall<void>(manager, 0x40);
    vertices(2, true);
    formats[0].stride = 4;
    VCall<void>(manager, 0x44);
    vertices(16384, true);
    vertices(1, true);
    vertices(17500, true);
    vertices(17501, false);
    failLock = true;
    vertices(3, true);
    indices(5);
    record(Word(VCall<void*>(manager, 0x2c, nullptr, data, 3u, false, &first)));
    indices(8);
    indices(17);
    first = 77;
    failLock = true;
    indices(1);
    Snapshot(manager);

    auto* vertex = VCall<StaticBuffer*>(manager, 0x14, 8u, 4u);
    auto* index = VCall<StaticBuffer*>(manager, 0x18, 8u, true);
    Require(std::string_view(typeid(*vertex).raw_name()) == ".?AVStaticBufferData@VertexBufferManagerDirectX9@Jet@@" &&
            typeid(*vertex) == typeid(*index), "vertex and index buffer RTTI");
    const auto uploadVB = [&](unsigned n, bool force) {
        record(VCall<bool>(manager, 0x20, &type, vertex, data, n, force, &first, true));
        trace.push_back(vertex->GetReferenceCount());
    };
    const auto uploadIB = [&](unsigned n, bool force) {
        record(Word(VCall<void*>(manager, 0x2c, index, data, n, force, &first)));
        trace.push_back(index->GetReferenceCount());
    };
    uploadVB(4, false);
    uploadVB(6, false);
    At<bool>(display, 0x4688) = true;
    uploadVB(8, true);
    At<bool>(display, 0x4688) = false;
    uploadVB(9, true);
    failLock = true;
    uploadVB(8, true);
    Require(vertex->GetReferenceCount() == 3, "retained failed vertex uploads");
    vertex->ReleaseReference();
    vertex->ReleaseReference();
    uploadIB(3, false);
    uploadIB(5, false);
    uploadIB(8, true);
    uploadIB(9, true);
    failLock = true;
    uploadIB(1, true);
    Require(index->GetReferenceCount() == 1, "balanced index references");
    struct Entry { void* source; StaticBuffer* buffer; bool dirty; } entries[] = {
        {data, vertex, true}, {data + 32, nullptr, false}
    };
    type.declaration = 0x55667788;
    record(VCall<bool>(manager, 0x1c, &type, entries, 5u, &first, true));
    record(VCall<bool>(manager, 0x28, &type, vertex, data, 5u, false, &first, true, 1u));
    record(VCall<bool>(manager, 0x28, &type, nullptr, data, 5u, false, &first, true, 1u));
    type.declaration = 0xabcdef;
    VCall<void>(manager, 0x34, &type);
    for (unsigned offset : {0x3840, 0x3844, 0x38a4, 0x38a8, 0x38ac, 0x38b0, 0x38b4, 0x38b8})
        trace.push_back(At<Word>(display, offset));

    std::array<StaticBuffer*, 15> extra{};
    for (auto& b : extra) b = VCall<StaticBuffer*>(manager, 0x14, 2u, 16u);
    extra[5]->ReleaseReference();
    extra[5] = nullptr;
    Snapshot(manager);
    for (int i = 0; i < 2; ++i) Require(VCall<bool>(manager, 8), "device loss");
    Require(!live, "device loss releases all resources");
    Snapshot(manager);
    extra[5] = VCall<StaticBuffer*>(manager, 0x18, 5u, false);
    vertices(1, true);
    uploadVB(2, true);
    uploadIB(2, true);
    indices(1);
    record(VCall<bool>(manager, 0x1c, &type, entries, 2u, &first, true));
    record(VCall<bool>(manager, 0x28, &type, nullptr, data, 1u, false, &first, true, 0u));
    Require(VCall<bool>(manager, 12), "restore");
    Snapshot(manager);
    uploadVB(4, false);
    uploadIB(3, false);
    for (auto* b : extra) b->ReleaseReference();
    vertex->ReleaseReference();
    index->ReleaseReference();
    Require(!At<void*>(manager, 0x98), "removed all registry chunks");
    Snapshot(manager);
    failCreation = allocations + 1;
    Require(!VCall<StaticBuffer*>(manager, 0x14, 4u, 4u), "failed static allocation");
    Snapshot(manager);
    VCall<void>(manager, 8);
    failCreation = allocations + 2;
    Require(VCall<bool>(manager, 12), "restore ignores dynamic allocation failure");
    Snapshot(manager);
    VDelete(manager);
    Require(!live, "manager destruction");
}
}

int main(int argc, char** argv)
{
    if (argc != 2) return 2;
    const std::string dir(argv[1]);
    auto original = LoadLibraryA((dir + "\\RenderDirectX9_7c_orig.dll").c_str());
    retail = reinterpret_cast<unsigned char*>(original);
    Require(retail && GetProcAddress(original, "??_7DisplayTextureDirectX9@Jet@@6B@") ==
            reinterpret_cast<FARPROC>(retail + 0x1448c), "61388 retail image");
    Require(LoadLibraryA((dir + "\\RenderDirectX9_7c.dll").c_str()) != nullptr, "local image");
    createLocal = reinterpret_cast<decltype(createLocal)>(DX9Private(argv[1], "?CreateBufferManager@DX9@Jet@@"));
    Require(createLocal != nullptr, "local factory and matching map");
    PrepareDevice();
    size_t words = 0;
    for (bool offsets : {false, true}) {
        streamOffset = offsets;
        for (unsigned failure : {0, 1, 2, 3}) {
            Run(true, failure);
            const auto expected = trace;
            Run(false, failure);
            if (trace != expected) {
                auto diff = std::mismatch(trace.begin(), trace.end(), expected.begin(), expected.end());
                std::printf("FAIL: stream offsets %d failure %u word %zu, lengths %zu/%zu\n", offsets, failure,
                            size_t(diff.first - trace.begin()), trace.size(), expected.size());
                return 1;
            }
            words += trace.size();
        }
    }
    std::printf("DX9 buffers: %zu trace words, 0 mismatches\n", words);
    return 0;
}
