#pragma once

#include <jet/Render3DCoreMaterials.h>
#include <jet/Resource.h>

namespace Jet {

class Particle;
using MeshMaterials = AutoReferenceArray<AutoReference<Material>>;
using MeshTextures = DynamicArray<Material::TextureDef, 7>;

inline const MeshTextures& MeshTextureList(const Material& material)
{
    return reinterpret_cast<const MeshTextures&>(material.textureList);
}

struct MeshOverrides {
    MeshOverrides();
    MeshOverrides& operator=(const MeshOverrides& other);
    void __cdecl Merge(const MeshOverrides& other);

    struct Flag {
        unsigned char value, enabled;
    } flags[5];
    float amount;
    unsigned char amountEnabled;
};
JET_LAYOUT32(sizeof(MeshOverrides) == 0x14 && offsetof(MeshOverrides, amount) == 0xc);

class GenericMeshAppData : public ReferenceCount {
public:
    GenericMeshAppData(const PString& name, unsigned int size);
    const PString& __cdecl GetName();
    unsigned int __cdecl GetSize();
    void* __cdecl GetData();
    JET_HEAP_OBJECT
    JET_HEAP_ARRAYS

protected:
    ~GenericMeshAppData() override;

private:
    PString name;
    unsigned int size;
    void* data;
};
JET_LAYOUT32(sizeof(GenericMeshAppData) == 0x14);

class MeshFileSupport {
public:
    MeshFileSupport& operator=(const MeshFileSupport& other);
    static unsigned long MarkSizePos(File& file);
    static void WriteSizeAtMark(File& file, unsigned long mark);
    static void WriteIntAtMark(File& file, unsigned long mark, long value);
    static void WritePaddedString(File& file, const char* text);
    static char* ReadPaddedString(File& file, char* out);
    static char* ReadPaddedString(File& file, char** out);
    static char* ReadPaddedString(MemoryFile& file, char* out);
    static char* ReadPaddedString(MemoryFile& file, char** out);
    static void ReadPaddedString(File& file, String& out);
    static void ReadPaddedString(File& file, PString& out);
    static void ReadPaddedString(MemoryFile& file, String& out);
    static void ReadPaddedString(MemoryFile& file, PString& out);
};

class GeometryBaseResource : public Resource {
public:
    GeometryBaseResource(const PString& name, const ResourceDatabase* owner);
    GeometryBaseResource(const GeometryBaseResource& other);
    GeometryBaseResource& operator=(const GeometryBaseResource& other);
    ~GeometryBaseResource() override;
    JET_HEAP_ARRAYS

    virtual Particle* __cdecl CreateInstance() const = 0;
    void __cdecl SetParameters(RenderKernel* kernel, const MeshOverrides& overrides) const;
    void __cdecl SetAllowMaterialFail(bool allow) const;
    bool __cdecl GetAllowMaterialFail() const;
    int __cdecl GetNumberOfMaterialFailures() const;
    const DynamicArray<PString, 13>& __cdecl GetMaterialFailures() const;
    void __cdecl AddMaterialFailure(const PString& name) const;

protected:
    virtual void __cdecl Reset() const;
    bool __cdecl LoadAllMaterials(const MeshMaterials& materials) const;
    Result __cdecl IsAllMaterialsLoaded(const MeshMaterials& materials) const;

    mutable RenderKernel* kernel = nullptr;
    mutable MeshOverrides overrides;
    mutable bool allowMaterialFail = false;
    mutable DynamicArray<PString, 13> materialFailures;
};
JET_LAYOUT32(sizeof(GeometryBaseResource) == 0x7c);

}
