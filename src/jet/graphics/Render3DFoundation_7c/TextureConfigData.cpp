#include "TextureConfigData.h"

#include "../../core/KernelStandard_7c/X87.h"
#include <jet/Config.h>

#include <cfloat>
#include <cmath>
#include <cstring>

namespace Jet {

using namespace GeometryConfigDataTokens;

TextureConfigData::TextureConfigData() = default;
TextureConfigData::~TextureConfigData() = default;

namespace {

// 0x66c4 and 0x67c1 use x87 loads even for inactive crop fields.
void CopySettings(TextureConfigData& dst, const TextureConfigData& src)
{
    X87Copy(dst.offsetU, src.offsetU);
    X87Copy(dst.offsetV, src.offsetV);
    X87Copy(dst.tilingU, src.tilingU);
    X87Copy(dst.tilingV, src.tilingV);
    X87Copy(dst.cropU, src.cropU);
    X87Copy(dst.cropV, src.cropV);
    X87Copy(dst.cropWidth, src.cropWidth);
    X87Copy(dst.cropHeight, src.cropHeight);
    std::memcpy(&dst.applyCrop, &src.applyCrop, 2);
}

}

TextureConfigData::TextureConfigData(const TextureConfigData& other) : name(other.name), bitmap(other.bitmap)
{
    id = other.id;
    config = other.config;
    std::memcpy(rotation, other.rotation, sizeof(rotation));
    CopySettings(*this, other);
}

TextureConfigData& TextureConfigData::operator=(const TextureConfigData& other)
{
    if (this != &other) {
        name = other.name;
        bitmap = other.bitmap;
        id = other.id;
        config = other.config;
        for (int i = 0; i < 4; ++i) X87Copy(rotation[i], other.rotation[i]);
        CopySettings(*this, other);
    }
    return *this;
}

const ConfigData* TextureConfigData::GetConfigData() const { return config; }
int TextureConfigData::GetId() const { return id; }
const PString& TextureConfigData::GetBitmapName() const { return bitmap; }

bool TextureConfigData::Init(const ConfigData& data)
{
    config = &data;
    data(NAME_TOKEN) >> name;
    data(ID_TOKEN) >> id;
    data(BITMAP_TOKEN) >> bitmap;
    data(UVW_U_OFFSET_TOKEN) >> offsetU;
    data(UVW_V_OFFSET_TOKEN) >> offsetV;
    data(UVW_U_TILING_TOKEN) >> tilingU;
    data(UVW_V_TILING_TOKEN) >> tilingV;
    data(CROP_APPLY_TOKEN) >> applyCrop;
    if (applyCrop) {
        data(CROP_U_OFFSET_TOKEN) >> cropU;
        data(CROP_V_OFFSET_TOKEN) >> cropV;
        data(CROP_U_WIDTH_TOKEN) >> cropWidth;
        data(CROP_V_HEIGHT_TOKEN) >> cropHeight;
        PString mode = CROP_TOKEN;
        data(CROP_CROP_PLACE_MODE_TOKEN) >> mode;
        cropMode = mode.EqualsIgnoreCase(CROP_TOKEN);
        if (!cropMode) applyCrop = false;
    }
    float angle = 0;
    data(UVW_ANGLE_TOKEN) >> angle;
    if (std::fabs(angle) > FLT_EPSILON) {
        // 0x143cf: separate x87 operations, with no reset on a subsequent zero angle.
#if defined(_M_IX86)
        float c, s;
        __asm {
            fld angle
            fcos
            fstp c
            fld angle
            fsin
            fstp s
        }
#else
        const float c = std::cos(angle), s = std::sin(angle);
#endif
        rotation[0] = rotation[3] = c;
        rotation[1] = s;
        rotation[2] = -s;
    }
    return true;
}

void TextureConfigData::GetTileOptions(bool& s, bool& t) const
{
    s = t = false;
    PString tile;
    (*config)(TILE_TOKEN) >> tile;
    if (tile.EqualsIgnoreCase(ST_TOKEN)) s = t = true;
    else if (tile.EqualsIgnoreCase(S_TOKEN)) s = true;
    else if (tile.EqualsIgnoreCase(T_TOKEN)) t = true;
}

void TextureConfigData::CropUV(const Array<Vector2, 128>& input, unsigned count, const unsigned* indices,
                               const UVOutput& output) const
{
    auto* dest = reinterpret_cast<unsigned char*>(output.data);
    for (unsigned i = 0; i < count; ++i, dest += output.stride) {
        const Vector2& uv = input[indices[i]];
        float u = uv.x - 0.5f, v = uv.y - 0.5f;
        if (rotation[0] != 1) {
            const float x = rotation[1] * v + rotation[0] * u;
            v = rotation[3] * v + rotation[2] * u;
            u = x;
        }
        u = tilingU * u + 0.5f;
        v = v * tilingV + 0.5f;
        if (applyCrop && cropMode) {
            u = (offsetU * tilingU + u) * cropWidth + cropU;
            v = (offsetV * tilingV + v) * cropHeight + cropV;
        }
        *reinterpret_cast<Vector2*>(dest) = {u, v};
    }
}

}
