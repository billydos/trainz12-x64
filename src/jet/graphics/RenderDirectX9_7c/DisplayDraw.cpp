#include "DisplayDX9.h"

#include <jet/Geometry.h>
#include <jet/VCall.h>

namespace Jet::DX9 {
namespace {

using IndexBuffer = IDirect3DIndexBuffer9*;

// 0x14c20: columns are component counts 1..4. Unsupported combinations still reach D3D.
constexpr BYTE invalid = 0xff;
constexpr BYTE elementType[][4] = {
    {invalid, invalid, invalid, invalid},
    {invalid, invalid, invalid, invalid},
    {invalid, invalid, invalid, D3DDECLTYPE_UBYTE4},
    {invalid, D3DDECLTYPE_SHORT2, invalid, D3DDECLTYPE_SHORT4},
    {invalid, D3DDECLTYPE_USHORT2N, invalid, D3DDECLTYPE_USHORT4N},
    {invalid, invalid, invalid, invalid},
    {invalid, invalid, invalid, invalid},
    {D3DDECLTYPE_FLOAT1, D3DDECLTYPE_FLOAT2, D3DDECLTYPE_FLOAT3, D3DDECLTYPE_FLOAT4},
    {D3DDECLTYPE_D3DCOLOR, invalid, invalid, invalid},
};

// 0x1b3f0: generic attributes are POSITION0..15, not additional texture coordinates.
constexpr BYTE usage[] = {
    invalid, D3DDECLUSAGE_POSITION, D3DDECLUSAGE_COLOR, D3DDECLUSAGE_COLOR, D3DDECLUSAGE_NORMAL,
    D3DDECLUSAGE_BLENDWEIGHT, D3DDECLUSAGE_BLENDWEIGHT, D3DDECLUSAGE_BLENDWEIGHT,
    D3DDECLUSAGE_BLENDWEIGHT, D3DDECLUSAGE_BLENDWEIGHT, D3DDECLUSAGE_BLENDINDICES,
    D3DDECLUSAGE_BLENDINDICES, D3DDECLUSAGE_BLENDINDICES, D3DDECLUSAGE_BLENDINDICES, D3DDECLUSAGE_FOG,
};

void __cdecl InitializeVertexType(Display* display, VertexType* type, const void* program, const char*)
{
    static D3DVERTEXELEMENT9 elements[MAXD3DDECLLENGTH + 1];
    auto* out = elements;
    const auto* streams = type->GetStreamList();
    const int count = type->GetNumStreams();
    for (WORD s = 0; s < count; ++s) {
        const auto& stream = streams[s];
        for (unsigned i = 0; i < stream.capacity; ++i) {
            const auto& item = stream.items[i];
            const int kind = item.type;
            if (item.sharedWith >= 0 || !kind) continue;
            const int semantic = kind >= 23 ? D3DDECLUSAGE_POSITION : kind >= 15 ? D3DDECLUSAGE_TEXCOORD : usage[kind];
            const int index = kind >= 23 ? kind - 23 : kind >= 15 ? kind - 15 : kind == 3;
            *out++ = {s, WORD(item.offset), elementType[item.dataType][item.count - 1], D3DDECLMETHOD_DEFAULT,
                      BYTE(semantic), BYTE(index)};
        }
    }
    *out = D3DDECL_END();
    IDirect3DVertexDeclaration9* declaration = nullptr;
    Device(display)->CreateVertexDeclaration(elements, &declaration);
    if (!declaration) return;
    type->SetApiData(display, reinterpret_cast<unsigned long>(declaration));
    if (program) type->SetApiFlags(type->GetApiFlags() | 0x80000000u);
}

void __cdecl RetainDeclaration(Display*, const unsigned long* data)
{
    if (*data) reinterpret_cast<IDirect3DVertexDeclaration9*>(*data)->AddRef();
}

void __cdecl ReleaseDeclaration(Display*, const unsigned long* data)
{
    if (*data) reinterpret_cast<IDirect3DVertexDeclaration9*>(*data)->Release();
}

// 0x6370 / 0x6440: only custom types can redirect a texture stage to another stage's UVs.
void SharedCoordinates(Display* display, const VertexType* type, bool restore)
{
    if (type->GetVertexTypeID() < 99) return;
    const auto* streams = type->GetStreamList();
    const unsigned count = type->GetNumStreams();
    for (unsigned s = 0; s < count; ++s) {
        const auto& stream = streams[s];
        for (unsigned i = 0; i < stream.capacity; ++i) {
            const auto& item = stream.items[i];
            if (item.sharedWith < 0) continue;
            const unsigned stage = item.type - 15;
            StageState(display, stage, D3DTSS_TEXCOORDINDEX, restore ? stage : item.sharedWith);
        }
    }
}

bool CanDraw(Display* display)
{
    return Field<bool>(display, 0x49) && Field<bool>(display, 0x1063);
}

D3DPRIMITIVETYPE Primitive(int primitive)
{
    return static_cast<D3DPRIMITIVETYPE>(D3DPT_POINTLIST + primitive);
}

void* Manager(Display* display)
{
    return Field<void*>(display, 0x20c);
}

IndexBuffer UploadIndices(Display* display, const StaticBuffer* buffer, const void* indices, unsigned count,
                          unsigned dirty, unsigned& start)
{
    if (buffer) return VCall<IndexBuffer>(Manager(display), 0x2c, buffer, indices, count, dirty, &start);
    return VCall<IndexBuffer>(Manager(display), 0x30, indices, count, &start);
}

void BindIndices(Display* display, IndexBuffer buffer)
{
    if (Changed(display, 0x3964, buffer)) CachedDevice(display)->SetIndices(buffer);
}

void __cdecl DrawVertices(Display* display, const VertexType* type, int primitive, unsigned primitives,
                          const void* vertices, unsigned count)
{
    unsigned start;
    if (!CanDraw(display) || !VCall<bool>(Manager(display), 0x24, type, vertices, count, &start, true)) return;
    SharedCoordinates(display, type, false);
    Device(display)->DrawPrimitive(Primitive(primitive), start, primitives);
    SharedCoordinates(display, type, true);
}

void __cdecl DrawBuiltIn(Display* display, int format, int primitive, unsigned primitives,
                         const void* vertices, unsigned count)
{
    const auto* slots = *reinterpret_cast<void***>(display);
    const auto getType = reinterpret_cast<const VertexType*(__cdecl*)(Display*, int)>(slots[67]);
    const auto* type = getType(display, format);
    reinterpret_cast<decltype(&DrawVertices)>(slots[57])(display, type, primitive, primitives, vertices, count);
}

void __cdecl DrawBuffers(Display* display, const VertexType* type, int primitive, unsigned primitives,
                         const StaticBuffer*, unsigned count, unsigned minimum, const StaticBuffer*, unsigned,
                         unsigned first, IndexBuffer buffer)
{
    if (!CanDraw(display)) return;
    SharedCoordinates(display, type, false);
    Field<bool>(display, 0x4688) = true;
    BindIndices(display, buffer);
    Field<bool>(display, 0x4688) = false;
    Device(display)->DrawIndexedPrimitive(Primitive(primitive), 0, minimum, count, first, primitives);
    SharedCoordinates(display, type, true);
}

void DrawIndexed(Display* display, const VertexType* type, int primitive, unsigned primitives, unsigned base,
                 unsigned vertices, IndexBuffer buffer, unsigned start)
{
    SharedCoordinates(display, type, false);
    BindIndices(display, buffer);
    Device(display)->DrawIndexedPrimitive(Primitive(primitive), base, 0, vertices, start, primitives);
    SharedCoordinates(display, type, true);
}

void __cdecl DrawStatic(Display* display, const VertexType* type, int primitive, unsigned primitives,
                        const void* vertices, unsigned count, const void* indices, unsigned indexCount,
                        const StaticBuffer* vb, unsigned verticesDirty, const StaticBuffer* ib, unsigned indicesDirty)
{
    // Slot 59 uploads dirty buffers even outside the frame, unlike slots 60 and 61.
    unsigned base, start;
    const bool ready = vb ? VCall<bool>(Manager(display), 0x20, type, vb, vertices, count, verticesDirty, &base, true)
                          : VCall<bool>(Manager(display), 0x24, type, vertices, count, &base, true);
    if (!ready) return;
    const auto buffer = UploadIndices(display, ib, indices, indexCount, indicesDirty, start);
    if (buffer != reinterpret_cast<IndexBuffer>(-1) && CanDraw(display))
        DrawIndexed(display, type, primitive, primitives, base, count, buffer, start);
}

void __cdecl DrawDynamic(Display* display, const VertexType* type, int primitive, unsigned primitives,
                         const void* vertices, unsigned count, const void* indices, unsigned indexCount)
{
    unsigned base, start;
    if (!CanDraw(display) || !VCall<bool>(Manager(display), 0x24, type, vertices, count, &base, true)) return;
    const auto buffer = UploadIndices(display, nullptr, indices, indexCount, 0, start);
    if (buffer != reinterpret_cast<IndexBuffer>(-1))
        DrawIndexed(display, type, primitive, primitives, base, count, buffer, start);
}

void __cdecl DrawStreams(Display* display, const VertexType* type, int primitive, unsigned primitives,
                         const void* streams, unsigned count, const void* indices, const StaticBuffer* ib,
                         unsigned indexCount, unsigned dirty)
{
    unsigned base, start;
    if (!CanDraw(display) || !VCall<bool>(Manager(display), 0x1c, type, streams, count, &base, true)) return;
    const auto buffer = UploadIndices(display, ib, indices, indexCount, dirty, start);
    if (buffer != reinterpret_cast<IndexBuffer>(-1))
        DrawIndexed(display, type, primitive, primitives, base, count, buffer, start);
}

void __cdecl DrawPass(Display* display, int primitive, unsigned primitives)
{
    Device(display)->DrawIndexedPrimitive(Primitive(primitive), Field<int>(display, 0x108c), 0,
                                          Field<unsigned>(display, 0x1084), Field<unsigned>(display, 0x1088), primitives);
}

bool __cdecl BeginPass(Display* display, const VertexType* type, const void* streams, unsigned count,
                       const StaticBuffer* ib, const void* indices, unsigned indexCount, unsigned dirty)
{
    if (!CanDraw(display)) return true;
    Field<unsigned>(display, 0x1084) = count;
    if (!VCall<bool>(Manager(display), 0x1c, type, streams, count, &Field<unsigned>(display, 0x108c), true)) return false;
    const auto buffer = UploadIndices(display, ib, indices, indexCount, dirty, Field<unsigned>(display, 0x1088));
    if (buffer == reinterpret_cast<IndexBuffer>(-1)) return false;
    SharedCoordinates(display, type, false);
    BindIndices(display, buffer);
    return true;
}

// 0x4920: multipass leaves the stream and shared-coordinate bindings in place.
bool __cdecl EndPass(Display*) { return true; }

} // namespace

void InstallDraw(void** slots)
{
    slots[14] = reinterpret_cast<void*>(InitializeVertexType);
    slots[15] = reinterpret_cast<void*>(RetainDeclaration);
    slots[16] = reinterpret_cast<void*>(ReleaseDeclaration);
    slots[56] = reinterpret_cast<void*>(DrawBuiltIn);
    slots[57] = reinterpret_cast<void*>(DrawVertices);
    slots[58] = reinterpret_cast<void*>(DrawBuffers);
    slots[59] = reinterpret_cast<void*>(DrawStatic);
    slots[60] = reinterpret_cast<void*>(DrawDynamic);
    slots[61] = reinterpret_cast<void*>(DrawStreams);
    slots[62] = reinterpret_cast<void*>(DrawPass);
    slots[63] = reinterpret_cast<void*>(BeginPass);
    slots[64] = reinterpret_cast<void*>(EndPass);
}

} // namespace Jet::DX9
