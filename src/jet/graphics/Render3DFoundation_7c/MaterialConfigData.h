#pragma once

#include "TextureConfigData.h"

#include <jet/Render3DCoreMaterials.h>

namespace Jet {

class MaterialConfigData {
public:
    JET_HEAP_ARRAYS
    using TextureList = DynamicArray<Material::TextureDef, 7>;

    MaterialConfigData();
    MaterialConfigData(const MaterialConfigData& other);
    MaterialConfigData& operator=(const MaterialConfigData& other);
    ~MaterialConfigData();

    bool __cdecl Init(const ConfigData& data, const TextureConfigData* available, int count,
                      bool useTextureTxt, bool defaultColor, const char* texturesRoot);
    const ConfigData* __cdecl GetConfigData() const;
    int __cdecl GetId() const;
    const PString& __cdecl GetName() const;
    unsigned __cdecl GetNumTextures() const;
    float __cdecl GetOpacity() const;
    bool __cdecl GetTwoSided() const;
    TextureList& GetTextureList();
    void __cdecl GetDisplayMaterialProperties(DisplayMaterial& out);
    void GetTileOptions(unsigned index, bool& s, bool& t);
    void __cdecl CropUV(const Array<Vector2, 128>& input, unsigned count, const unsigned* indices,
                        const TextureConfigData::UVOutput& output);
    bool __cdecl IsEqual(const MaterialConfigData& other) const;

    const char* root;
    PString name;
    int id = -1;
    const ConfigData* config = nullptr;
    unsigned numTextures = 0;
    TextureList textureList;
    const TextureConfigData** textures = nullptr;
    const TextureConfigData* diffuse = nullptr;
    DisplayMaterial properties;
    float opacity = 1;
    bool twoSided = false;

protected:
    const TextureConfigData* __cdecl FindTex(const TextureConfigData* available, int count, int textureId);
};
JET_LAYOUT32(sizeof(MaterialConfigData) == 0x6c);

}
