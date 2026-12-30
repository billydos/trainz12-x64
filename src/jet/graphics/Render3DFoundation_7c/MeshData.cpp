#include "MeshData.h"
#include "../../core/KernelStandard_7c/Crt80.h"
#include "../../core/KernelStandard_7c/X87.h"

#include <cstring>

namespace Jet {

MeshOverrides::MeshOverrides() : flags{}, amount(0), amountEnabled(0) {}

MeshOverrides& MeshOverrides::operator=(const MeshOverrides& other)
{
    // The exported assignment copies all five words, including padding.
    if (this != &other) std::memcpy(this, &other, sizeof(*this));
    return *this;
}

void __cdecl MeshOverrides::Merge(const MeshOverrides& other)
{
    for (unsigned i = 0; i < 5; ++i)
        if (other.flags[i].enabled) flags[i] = other.flags[i];
    if (other.amountEnabled) {
        X87Copy(amount, other.amount);
        amountEnabled = other.amountEnabled;
    }
}

GenericMeshAppData::GenericMeshAppData(const PString& name, unsigned int size)
    : name(name), size(size), data(size ? Alloc::New(size) : nullptr) {}

GenericMeshAppData::~GenericMeshAppData()
{
    if (data) Alloc::Delete(data);
}

const PString& __cdecl GenericMeshAppData::GetName() { return name; }
unsigned int __cdecl GenericMeshAppData::GetSize() { return size; }
void* __cdecl GenericMeshAppData::GetData() { return data; }

MeshFileSupport& MeshFileSupport::operator=(const MeshFileSupport&) = default;

unsigned long MeshFileSupport::MarkSizePos(File& file)
{
    const unsigned long mark = file.Tell();
    file.Write(0UL);
    return mark;
}

void MeshFileSupport::WriteSizeAtMark(File& file, unsigned long mark)
{
    const unsigned long size = file.Tell() - mark - 4;
    file.SeekSet(mark);
    file.Write(size);
    file.SeekEnd(0);
}

void MeshFileSupport::WriteIntAtMark(File& file, unsigned long mark, long value)
{
    file.SeekSet(mark);
    file.Write(value);
    file.SeekEnd(0);
}

void MeshFileSupport::WritePaddedString(File& file, const char* text)
{
    if (!text) {
        file.Write(0UL);
        return;
    }
    const unsigned long length = static_cast<unsigned long>(std::strlen(text));
    const unsigned long padded = (length + 3) & ~3UL;
    file.Write(padded ? static_cast<long>(padded) : -1L);
    if (!padded) return;
    file.Write(text, length, 1);
    if (padded > length) file.Write("\0\0", padded - length, 1);
}

namespace {

template <class Stream>
char* ReadText(Stream& file, char*& out)
{
    long header = 0;
    file.Read(header);
    unsigned int length = header == -1 ? 0 : header & ~0x40000000u;
    if (length && (header & 0x40000000)) {
        // Both readers cap the bytes consumed, not just the converted result.
        if (length > 2046) length = 2046;
        wchar_t wide[1024] = {};
        char scratch[2048];
        file.Read(wide, length, 1);
        wide[length / 2] = 0;
        const auto written = Crt80::wcstombs(out ? out : scratch, wide, length);
        length = written == size_t(-1) ? 0 : static_cast<unsigned int>(written);
        if (!out) {
            out = static_cast<char*>(Alloc::New(length + 1));
            std::memcpy(out, scratch, length);
        }
    } else {
        if (!out) out = static_cast<char*>(Alloc::New(length + 1));
        if (length) file.Read(out, length, 1);
    }
    out[length] = 0;
    return out;
}

template <class Stream, class Text>
void ReadString(Stream& file, Text& out)
{
    char* text = nullptr;
    ReadText(file, text);
    out = text;
    Alloc::Delete(text);
}

template <class Stream>
void ReadString(Stream& file, PString& out)
{
    char* text = nullptr;
    ReadText(file, text);
    if (out.node) PString::Cache()->Destroy(out.node);
    out.node = PString::Cache()->Create(reinterpret_cast<const unsigned char*>(text));
    Alloc::Delete(text);
}

}

char* MeshFileSupport::ReadPaddedString(File& file, char* out) { return ReadText(file, out); }
char* MeshFileSupport::ReadPaddedString(File& file, char** out) { return ReadText(file, *out); }
char* MeshFileSupport::ReadPaddedString(MemoryFile& file, char* out) { return ReadText(file, out); }
char* MeshFileSupport::ReadPaddedString(MemoryFile& file, char** out) { return ReadText(file, *out); }
void MeshFileSupport::ReadPaddedString(File& file, String& out) { ReadString(file, out); }
void MeshFileSupport::ReadPaddedString(File& file, PString& out) { ReadString(file, out); }
void MeshFileSupport::ReadPaddedString(MemoryFile& file, String& out) { ReadString(file, out); }
void MeshFileSupport::ReadPaddedString(MemoryFile& file, PString& out) { ReadString(file, out); }

GeometryBaseResource::GeometryBaseResource(const PString& name, const ResourceDatabase* owner)
    : Resource(name, owner) {}
GeometryBaseResource::GeometryBaseResource(const GeometryBaseResource&) = default;
GeometryBaseResource::~GeometryBaseResource() = default;

GeometryBaseResource& GeometryBaseResource::operator=(const GeometryBaseResource& other)
{
    Resource::operator=(other);
    kernel = other.kernel;
    overrides = other.overrides;
    allowMaterialFail = other.allowMaterialFail;
    materialFailures.RemoveAll();
    materialFailures.AppendChunks(other.materialFailures);
    return *this;
}

Particle* __cdecl GeometryBaseResource::CreateInstance() const { return nullptr; }

void __cdecl GeometryBaseResource::SetParameters(RenderKernel* value, const MeshOverrides& params) const
{
    kernel = value;
    overrides = params;
}

void __cdecl GeometryBaseResource::SetAllowMaterialFail(bool allow) const { allowMaterialFail = allow; }
bool __cdecl GeometryBaseResource::GetAllowMaterialFail() const { return allowMaterialFail; }
int __cdecl GeometryBaseResource::GetNumberOfMaterialFailures() const { return materialFailures.Count(); }
const DynamicArray<PString, 13>& __cdecl GeometryBaseResource::GetMaterialFailures() const { return materialFailures; }
void __cdecl GeometryBaseResource::AddMaterialFailure(const PString& name) const { materialFailures.Add(name); }
void __cdecl GeometryBaseResource::Reset() const { materialFailures.RemoveAll(); }

bool __cdecl GeometryBaseResource::LoadAllMaterials(const MeshMaterials& materials) const
{
    for (unsigned i = 0; i < materials.Count(); ++i) {
        const Material& material = *materials.Data()[i].Get();
        if (!material.IsLoaded().code) continue;
        const auto& textures = MeshTextureList(material);
        for (auto it = textures.First(); it != textures.End(); ++it) {
            const Texture* texture = material.GetTexture(it->type);
            if (!texture || texture->IsAvailable()) continue;
            texture->GetDisplayTexture();
            if (texture->IsLoadFailure()) return false;
        }
    }
    return true;
}

Resource::Result __cdecl GeometryBaseResource::IsAllMaterialsLoaded(const MeshMaterials& materials) const
{
    for (unsigned i = 0; i < materials.Count(); ++i) {
        const Material& material = *materials.Data()[i].Get();
        if (!material.IsLoaded().code) continue;
        const auto& textures = MeshTextureList(material);
        for (auto it = textures.First(); it != textures.End(); ++it) {
            const Texture* texture = material.GetTexture(it->type);
            if (!texture || texture->IsAvailable()) continue;
            if (texture->IsLoadFailure()) return 1;
            if (texture->GetResource() && texture->GetResource()->IsAllLoaded().code == 1) return 1;
            break;
        }
        return 5;
    }
    return 0;
}

}
