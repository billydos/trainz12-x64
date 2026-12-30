#include "MaterialConfigData.h"

#include "../../core/KernelStandard_7c/X87.h"
#include <jet/Config.h>

#include <climits>
#include <cstring>

namespace Jet {
namespace {

int MapType(const PString& type)
{
    static constexpr const char* names[] = {
        "AmbientMap", "DiffuseMap", "SpecularMap", "ShininessMap", "ShineStrengthMap", "SelfIllumMap",
        "OpacityMap", "FilterColorMap", "BumpMap", "ReflectMap", "RefractMap"
    };
    if (type.Text()) {
        for (int i = 0; i < 11; ++i)
            if (!_stricmp(type.Text(), names[i])) return i;
    }
    return -1;
}

bool Decorated(const PString& name)
{
    auto* marker = reinterpret_cast<const unsigned char*>(Material::DecoratedTypeToken.Text());
    return name.node && PString::Cache()->Find(name.node, marker, 0) != -1;
}

}

MaterialConfigData::MaterialConfigData() = default;

// 0x6850/0x6920 copy the list by value but alias the texture lookup table.
MaterialConfigData::MaterialConfigData(const MaterialConfigData& other)
    : root(other.root), name(other.name), id(other.id), config(other.config), numTextures(other.numTextures),
      textureList(other.textureList), textures(other.textures), diffuse(other.diffuse), properties(other.properties),
      twoSided(other.twoSided)
{
    X87Copy(opacity, other.opacity);
}

MaterialConfigData& MaterialConfigData::operator=(const MaterialConfigData& other)
{
    root = other.root;
    name = other.name;
    id = other.id;
    config = other.config;
    numTextures = other.numTextures;
    textureList.RemoveAll();
    textureList.AppendChunks(other.textureList);
    textures = other.textures;
    diffuse = other.diffuse;
    properties = other.properties;
    X87Copy(opacity, other.opacity);
    twoSided = other.twoSided;
    return *this;
}

MaterialConfigData::~MaterialConfigData()
{
    if (textures) Alloc::Delete(textures);
}

const ConfigData* __cdecl MaterialConfigData::GetConfigData() const { return config; }
int __cdecl MaterialConfigData::GetId() const { return id; }
const PString& __cdecl MaterialConfigData::GetName() const { return name; }
unsigned __cdecl MaterialConfigData::GetNumTextures() const { return numTextures; }
float __cdecl MaterialConfigData::GetOpacity() const { return opacity; }
bool __cdecl MaterialConfigData::GetTwoSided() const { return twoSided; }
MaterialConfigData::TextureList& MaterialConfigData::GetTextureList() { return textureList; }
void __cdecl MaterialConfigData::GetDisplayMaterialProperties(DisplayMaterial& out) { out = properties; }

const TextureConfigData* __cdecl MaterialConfigData::FindTex(const TextureConfigData* available, int count,
                                                             int textureId)
{
    if (textureId >= 0) {
        for (int i = 0; i < count; ++i)
            if (available[i].id == textureId) return &available[i];
    }
    return nullptr;
}

bool __cdecl MaterialConfigData::Init(const ConfigData& data, const TextureConfigData* available, int count,
                                      bool useTextureTxt, bool defaultColor, const char* texturesRoot)
{
    using namespace GeometryConfigDataTokens;
    root = texturesRoot ? texturesRoot : "";
    config = &data;
    numTextures = data.Count(TEXTURE_TOKEN);
    if (&data == &ConfigData::unknownItem) {
        properties.ambient = properties.diffuse = {1, 1, 1, 1};
        return true;
    }
    data(NAME_TOKEN) >> name;
    data(ID_TOKEN) >> id;
    data(TWOSIDED_TOKEN) >> twoSided;
    data(OPACITY_TOKEN) >> opacity;
    if (defaultColor) {
        properties.ambient = properties.diffuse = {1, 1, 1, 1};
        properties.specular = properties.emissive = {0, 0, 0, 1};
        properties.power = 32;
    } else {
        data(AMBIENT_TOKEN) >> properties.ambient;
        data(DIFFUSE_TOKEN) >> properties.diffuse;
        data(SPECULAR_TOKEN) >> properties.specular;
        data(EMISSIVE_TOKEN) >> properties.emissive;
        data(SHININESS_TOKEN) >> properties.power;
    }

    const unsigned bytes = numTextures > UINT_MAX / sizeof(*textures) ? UINT_MAX : numTextures * sizeof(*textures);
    textures = static_cast<const TextureConfigData**>(Alloc::New(bytes));
    for (unsigned i = 0; i < numTextures; ++i) {
        const ConfigData& entry = data(TEXTURE_TOKEN, i);
        int textureId = -1;
        entry(ID_TOKEN) >> textureId;
        textures[i] = FindTex(available, count, textureId);
        PString text;
        entry(TEXTURETXT_TOKEN) >> text;
        if (!textures[i]) return false;

        PString type;
        entry(TYPE_TOKEN) >> type;
        const int map = MapType(type);
        if (useTextureTxt && map == 6) continue;
        const PString& file = useTextureTxt && text.Length() ? text : textures[i]->bitmap;
        float amount = 1;
        entry(AMOUNT_TOKEN) >> amount;
        textureList.Add({{map, file, amount}});
        if (map == 1) diffuse = textures[i];
    }
    return true;
}

void MaterialConfigData::GetTileOptions(unsigned index, bool& s, bool& t)
{
    textures[index]->GetTileOptions(s, t);
}

void __cdecl MaterialConfigData::CropUV(const Array<Vector2, 128>& input, unsigned count, const unsigned* indices,
                                        const TextureConfigData::UVOutput& output)
{
    if (diffuse) return diffuse->CropUV(input, count, indices, output);
    auto* dest = reinterpret_cast<unsigned char*>(output.data);
    for (unsigned i = 0; i < count; ++i, dest += output.stride) {
        auto& uv = *reinterpret_cast<Vector2*>(dest);
        const auto& src = input[indices[i]];
        X87Copy(uv.x, src.x);
        X87Copy(uv.y, src.y);
    }
}

bool __cdecl MaterialConfigData::IsEqual(const MaterialConfigData& other) const
{
    if ((Decorated(name) || Decorated(other.name)) && !name.EqualsIgnoreCase(other.name)) return false;
    if (numTextures != other.numTextures || twoSided != other.twoSided || opacity != other.opacity ||
        const_cast<DisplayMaterial&>(properties) != other.properties) return false;

    // 0x15392 compares against the unfiltered count, even if an opacity map was skipped.
    for (auto a = textureList.First(); a != textureList.End(); ++a) {
        unsigned index = 0;
        for (auto b = other.textureList.First(); b != other.textureList.End(); ++b, ++index)
            if (a->type == b->type && a->name.EqualsIgnoreCase(b->name) && a->weight == b->weight) break;
        if (index >= other.numTextures) return false;
    }
    return true;
}

}
