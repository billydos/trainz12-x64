#define CINTERFACE
#include <jet/Geometry.h>
#include <jet/VCall.h>
#include <d3d9.h>
#include "rdx9_private.h"

#include <algorithm>
#include <cstdlib>
#include <vector>

namespace {
using namespace Jet;
using Word = unsigned long;
using IndexBuffer = IDirect3DIndexBuffer9*;
static_assert(sizeof(Word) == sizeof(void*));

alignas(8) unsigned char display[0x4690];
void* managerSlots[13];
void** manager = managerSlots;
IDirect3DDevice9Vtbl deviceTable{};
IDirect3DDevice9 device{&deviceTable}, cache{&deviceTable};
IDirect3DVertexDeclaration9Vtbl declarationTable{};
IDirect3DVertexDeclaration9 declaration{&declarationTable};
IDirect3DIndexBuffer9 indexBuffer{};
unsigned vertexData[8], streamData[6], indexData[8], vb, ib;
VertexType* current;
std::vector<Word> trace;
unsigned refs;
bool failDeclaration;
enum Result { Success, VertexFailure, IndexFailure, NullIndex } result;

template<class T>
T& At(unsigned offset)
{
    return *reinterpret_cast<T*>(display + offset);
}

void Require(bool condition, const char* message)
{
    if (!condition) {
        std::printf("FAIL: %s (trace word %zu)\n", message, trace.size());
        std::exit(1);
    }
}

void PrepareDevice()
{
    declarationTable.AddRef = [](IDirect3DVertexDeclaration9*) -> ULONG {
        trace.push_back(15);
        return ++refs;
    };
    declarationTable.Release = [](IDirect3DVertexDeclaration9*) -> ULONG {
        Require(refs != 0, "declaration over-release");
        trace.push_back(16);
        return --refs;
    };
    deviceTable.CreateVertexDeclaration = [](IDirect3DDevice9* d, const D3DVERTEXELEMENT9* e,
                                              IDirect3DVertexDeclaration9** out) {
        trace.insert(trace.end(), {14, d == &device, *out == nullptr});
        for (;; ++e) {
            trace.insert(trace.end(), {e->Stream, e->Offset, e->Type, e->Method, e->Usage, e->UsageIndex});
            if (e->Stream == 0xff) break;
        }
        if (failDeclaration) return E_FAIL;
        ++refs;
        *out = &declaration;
        return S_OK;
    };
    deviceTable.SetTextureStageState = [](IDirect3DDevice9* d, DWORD stage, D3DTEXTURESTAGESTATETYPE state, DWORD value) {
        trace.insert(trace.end(), {67, d == &cache, stage, Word(state), value, At<Word>(0x2044 + stage * 0x100)});
        return S_OK;
    };
    deviceTable.SetIndices = [](IDirect3DDevice9* d, IndexBuffer buffer) {
        trace.insert(trace.end(), {104, d == &cache, Word(buffer), At<Word>(0x3964), At<bool>(0x4688)});
        return S_OK;
    };
    deviceTable.DrawPrimitive = [](IDirect3DDevice9* d, D3DPRIMITIVETYPE mode, UINT start, UINT count) {
        trace.insert(trace.end(), {81, d == &device, Word(mode), start, count});
        return E_FAIL;
    };
    deviceTable.DrawIndexedPrimitive = [](IDirect3DDevice9* d, D3DPRIMITIVETYPE mode, INT base, UINT minimum,
                                           UINT vertices, UINT first, UINT count) {
        trace.insert(trace.end(), {82, d == &device, Word(mode), Word(base), minimum, vertices, first, count,
                                   At<bool>(0x4688)});
        return E_FAIL;
    };
}

template<unsigned slot>
bool __cdecl Upload(void* self, VertexType* type, void* data, unsigned count, unsigned* start, unsigned bind)
{
    trace.insert(trace.end(), {slot, self == &manager, type == current, Word(data), count, bind,
                               start == &At<unsigned>(0x108c)});
    if (result == VertexFailure) return false;
    *start = 100 + slot;
    return true;
}

IndexBuffer __cdecl Indices(void* self, void* data, unsigned count, unsigned* start)
{
    trace.insert(trace.end(), {12, self == &manager, Word(data), count, start == &At<unsigned>(0x1088)});
    if (result == IndexFailure) return reinterpret_cast<IndexBuffer>(-1);
    *start = 234;
    return result == NullIndex ? nullptr : &indexBuffer;
}

void PrepareManager()
{
    managerSlots[7] = reinterpret_cast<void*>(Upload<7>);
    managerSlots[8] = reinterpret_cast<void*>(+[](void* self, VertexType* type, void* buffer, void* data,
                                                 unsigned count, unsigned dirty, unsigned* start, unsigned bind) {
        trace.insert(trace.end(), {Word(buffer), dirty});
        return Upload<8>(self, type, data, count, start, bind);
    });
    managerSlots[9] = reinterpret_cast<void*>(Upload<9>);
    managerSlots[11] = reinterpret_cast<void*>(+[](void* self, void* buffer, void* data, unsigned count,
                                                  unsigned dirty, unsigned* start) {
        trace.insert(trace.end(), {11, Word(buffer), dirty});
        return Indices(self, data, count, start);
    });
    managerSlots[12] = reinterpret_cast<void*>(Indices);
}

void Add(unsigned stream, int kind, int count = -1, int format = 0)
{
    current->AddItem(stream, VertexItemType(kind), count, DVertexItemDataType(format), VertexItemSemanticType(1),
                     PString{}, -1, VertexType::BoolEnum(-1));
}

void Declare(bool program)
{
    VCall<void>(display, 0x38, current, program ? vertexData : nullptr, "main");
    trace.insert(trace.end(), {current->GetApiData(), current->GetApiFlags(), refs});
}

void CheckDeclarations()
{
    Word empty = 0;
    VCall<void>(display, 0x3c, &empty);
    VCall<void>(display, 0x40, &empty);
    for (int first = 0; first < kVertexItemTypes; first += 13) {
        current = new VertexType(VertexTypeID(99));
        current->CreateStreams(1);
        current->CreateItems(0, 13);
        for (int i = first; i < first + 13; ++i) Add(0, i);
        Declare(false);
        current->ReleaseReference();
    }
    for (int format = 1; format <= 8; ++format) {
        current = new VertexType(VertexTypeID(99));
        current->CreateStreams(1);
        current->CreateItems(0, 4);
        for (int n = 1; n <= 4; ++n) Add(0, 22 + n, n, format);
        Declare(false);
        current->ReleaseReference();
    }
    Require(refs == 0, "declaration ownership");
}

void Draw(unsigned mode, bool useStatic)
{
    auto* vertices = useStatic ? &vb : nullptr;
    auto* indices = useStatic ? &ib : nullptr;
    VCall<void>(display, 0xe0, 42, mode, 11u, vertexData, 35u);
    VCall<void>(display, 0xe4, current, mode, 12u, vertexData, 36u);
    VCall<void>(display, 0xec, current, mode, 13u, vertexData, 37u, indexData, 47u,
                vertices, 0xa301u, indices, 0xc800u);
    VCall<void>(display, 0xf0, current, mode, 14u, vertexData, 38u, indexData, 48u);
    VCall<void>(display, 0xf4, current, mode, 15u, streamData, 39u, indexData, indices, 49u, 0x1901u);
    VCall<void>(display, 0xe8, current, mode, 16u, vertices, 40u, 7u, indices, 50u, 4u, &indexBuffer);
    trace.push_back(VCall<bool>(display, 0xfc, current, streamData, 41u, indices, indexData, 51u, 0x3500u));
    VCall<void>(display, 0xf8, mode, 17u);
    trace.push_back(VCall<bool>(display, 0x100));
    trace.insert(trace.end(), {At<Word>(0x1084), At<Word>(0x1088), At<Word>(0x108c), At<Word>(0x3964),
                               At<bool>(0x4688), At<Word>(0x2244), At<Word>(0x2344)});
}

void Run(void** slots)
{
    trace.clear();
    std::memset(display, 0, sizeof(display));
    At<void**>(0) = slots;
    At<void*>(0x20c) = &manager;
    At<IDirect3DDevice9*>(0xf08) = &device;
    At<IDirect3DDevice9*>(0x468c) = &cache;
    slots[67] = reinterpret_cast<void*>(+[](void* self, unsigned id) {
        trace.insert(trace.end(), {67, self == display, id});
        return current;
    });
    CheckDeclarations();
    for (int id : {98, 99}) {
        current = new VertexType(VertexTypeID(id));
        current->CreateStreams(2);
        for (unsigned s = 0; s < 2; ++s) {
            current->CreateItems(s, 3);
            Add(s, s ? 4 : 1);
            Add(s, 15 + s);
            current->AddItem(VertexItemType(17 + s), VertexItemType(15 + s), PString{});
        }
        current->SetApiFlags(0x1234);
        Declare(false);
        failDeclaration = true;
        Declare(true);
        failDeclaration = false;
        Declare(true);
        auto* copy = new VertexType(*current);
        copy->ReleaseReference();
        for (unsigned mode = 0; mode < 6; ++mode) {
            At<bool>(0x49) = mode != 0;
            At<bool>(0x1063) = mode != 1;
            At<bool>(0x4688) = mode == 4;
            for (Result r : {Success, VertexFailure, IndexFailure, NullIndex}) {
                result = r;
                Draw(mode, false);
                Draw(mode, true);
            }
        }
        current->ReleaseReference();
        Require(refs == 0, "copied and replaced declarations");
    }
}
} // namespace

int main(int argc, char** argv)
{
    if (argc != 2) return 2;
    const std::string dir = argv[1];
    const auto* retail = reinterpret_cast<unsigned char*>(LoadLibraryA((dir + "\\RenderDirectX9_7c_orig.dll").c_str()));
    Require(retail && LoadLibraryA((dir + "\\RenderDirectX9_7c.dll").c_str()), "load both DX9 modules");
    auto install = reinterpret_cast<void(__cdecl*)(void**)>(DX9Private(argv[1], "?DX9InstallDisplaySlots@Jet@@"));
    Require(install != nullptr, "matching DX9 map");
    void* slots[155];
    std::memcpy(slots, retail + 0x14dfc, sizeof(slots));
    Require(slots[14] == retail + 0xa650 && slots[63] == retail + 0x62a0, "61388 display table");
    PrepareDevice();
    PrepareManager();
    Run(slots);
    const auto expected = trace;
    std::memset(slots, 0, sizeof(slots));
    install(slots);
    Run(slots);
    if (trace != expected) {
        const auto diff = std::mismatch(trace.begin(), trace.end(), expected.begin(), expected.end());
        std::printf("mismatch at word %zu, lengths %zu/%zu\n", size_t(diff.first - trace.begin()),
                    trace.size(), expected.size());
        return 1;
    }
    std::printf("DX9 draw: %zu trace words, 0 mismatches\n", trace.size());
    return 0;
}
