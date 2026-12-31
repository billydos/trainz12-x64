#include "OSDFontPlugin.h"
#include "OSDFont8aData.h"

#include <jet/Bitmap.h>

#include <algorithm>
#include <cstring>

namespace Jet {
namespace {

constexpr unsigned char font8a[] = { OSD_FONT8A_DATA };
static_assert(sizeof(font8a) == 0x5946);

struct FontFactory : PluginBase {
    FontFactory(const UId& group, const PString& name)
    {
        PluginType* type = nullptr;
        if (LookupPluginType(&type, group, name).code == 0)
            factory = static_cast<PluginFactoryBase<OSDFontPlugin>*>(type);
    }
    ~FontFactory()
    {
        if (factory) factory->ReleaseReference();
    }
    PluginFactoryBase<OSDFontPlugin>* factory = nullptr;
};

// The stream stores alpha first, followed by either one intensity byte or R, G, B.
constexpr unsigned long Pixel(unsigned long value, int stride)
{
    if (stride == 2) return (value << 24) | (((value >> 8) & 0xff) * 0x010101);
    return (value << 24) | ((value & 0xff00) << 8) | ((value >> 8) & 0xff00) | (value >> 24);
}
static_assert(Pixel(0x8040, 2) == 0x40808080 && Pixel(0x12345678, 4) == 0x78563412);

}  // namespace

const UId OSDFontPlugin::uid("33D63B2A-1D47-4cd2-99CB-7282252D65F9");

OSDFontPlugin::OSDFontPlugin() = default;
OSDFontPlugin::~OSDFontPlugin() = default;
bool OSDFontPlugin::Init() { return true; }
const Bitmap* __cdecl OSDFontPlugin::GetBitmap() const { return nullptr; }
void __cdecl OSDFontPlugin::GetFontSizeData(float& height, char*) const { height = 0.0f; }

OSDFontPlugin* __cdecl OSDFontPlugin::CreateInstance(const PString& name)
{
    String base(name);
    const int extension = base.Find(".font", 0);
    if (extension != -1) base.Left(extension);
    FontFactory lookup(uid, PString(base));
    if (!lookup.factory) return nullptr;
    OSDFontPlugin* font = lookup.factory->CreateInstance();
    if (font && !font->Init()) {
        font->ReleaseReference();
        return nullptr;
    }
    return font;
}

struct OSDFont8a::Atlas : Bitmap {
    using Bitmap::Bitmap;
    JET_HEAP_OBJECT
};

OSDFont8a::OSDFont8a() = default;
OSDFont8a::~OSDFont8a()
{
    delete bitmap;
    bitmap = nullptr;
}

unsigned long OSDFont8a::Next(const unsigned char*& data, int stride)
{
    unsigned long value = 0;
    std::memcpy(&value, data, stride == 2 ? 2 : 4);
    data += stride;
    return value;
}

void OSDFont8a::ProcessData(unsigned long*& dest, unsigned long value, int stride, int& count)
{
    *dest++ = Pixel(value, stride);
    ++count;
}

bool OSDFont8a::Init()
{
    const unsigned char* data = font8a;
    const int w = Next(data, 2);
    const int h = Next(data, 2);
    const int stride = Next(data, 2);
    height = static_cast<float>(static_cast<double>(Next(data, 4)) * 0.001f);
    widths = data;
    data += 256;
    const unsigned long marker = Next(data, stride);

    bitmap = new Atlas(Size{w, h}, Bitmap::ARGB, nullptr);
    auto* dest = reinterpret_cast<unsigned long*>(bitmap->GetPtr());
    unsigned long previous = 0;
    int count = 0;
    while (count < w * h) {
        const unsigned long value = Next(data, stride);
        if (value == marker) {
            // A doubled marker is literal. Otherwise repeat the previous token, initially zero.
            const unsigned long run = Next(data, stride);
            if (run == marker) {
                ProcessData(dest, marker, stride, count);
            } else {
                dest = std::fill_n(dest, run, Pixel(previous, stride));
                count += run;
            }
        } else {
            ProcessData(dest, value, stride, count);
        }
        previous = value;
    }
    return true;
}

const Bitmap* __cdecl OSDFont8a::GetBitmap() const { return bitmap; }

void __cdecl OSDFont8a::GetFontSizeData(float& outHeight, char* outWidths) const
{
    outHeight = height;
    std::memcpy(outWidths, widths, 256);
}

}  // namespace Jet
