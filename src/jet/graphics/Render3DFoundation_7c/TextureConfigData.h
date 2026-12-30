#pragma once

#include "GeometryConfigDataTokens.h"

#include <jet/DynamicArray.h>
#include <jet/RenderTypes.h>

namespace Jet {

class ConfigData;

class TextureConfigData {
public:
    JET_HEAP_ARRAYS
    using UVOutput = VertexItemPtr<Vector2, VertexItemPtr<const Vector2, VIPConstHelper>>;

    TextureConfigData();
    TextureConfigData(const TextureConfigData& other);
    TextureConfigData& operator=(const TextureConfigData& other);
    ~TextureConfigData();

    bool __cdecl Init(const ConfigData& data);
    const ConfigData* __cdecl GetConfigData() const;
    int __cdecl GetId() const;
    const PString& __cdecl GetBitmapName() const;
    void __cdecl GetTileOptions(bool& s, bool& t) const;
    void __cdecl CropUV(const Array<Vector2, 128>& input, unsigned count, const unsigned* indices,
                        const UVOutput& output) const;

    PString name, bitmap;
    int id = -1;
    const ConfigData* config = nullptr;
    float rotation[4] = {1, 0, 0, 1};
    float offsetU = 0, offsetV = 0, tilingU = 1, tilingV = 1;
    float cropU, cropV, cropWidth, cropHeight;
    bool applyCrop = false, cropMode;
};
JET_LAYOUT32(sizeof(TextureConfigData) == 0x44);

}
