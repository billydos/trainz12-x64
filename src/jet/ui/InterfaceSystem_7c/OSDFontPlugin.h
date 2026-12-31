#pragma once

#include <jet/Plugin.h>

namespace Jet {

class Bitmap;

// PluginInstance starts at +4. Its virtual ReferenceCount base follows the vtordisp.
class OSDFontPlugin : public PluginInstance {
public:
    OSDFontPlugin();
    ~OSDFontPlugin() override;
    static OSDFontPlugin* __cdecl CreateInstance(const PString& name);
    virtual bool Init();
    virtual const Bitmap* __cdecl GetBitmap() const;
    virtual void __cdecl GetFontSizeData(float& height, char* widths) const;

protected:
    static const UId uid;
};
JET_LAYOUT32(sizeof(OSDFontPlugin) == 0x18);

class OSDFont8a : public OSDFontPlugin {
public:
    OSDFont8a();
    ~OSDFont8a() override;
    bool Init() override;
    const Bitmap* __cdecl GetBitmap() const override;
    void __cdecl GetFontSizeData(float& height, char* widths) const override;

protected:
    unsigned long Next(const unsigned char*& data, int stride);
    void ProcessData(unsigned long*& dest, unsigned long value, int stride, int& count);

private:
    struct Atlas;
    Atlas* bitmap = nullptr;                // +0x0c
    float height = 0.0f;                   // +0x10
    const unsigned char* widths = nullptr;  // +0x14, borrowed from the encoded font
};
JET_LAYOUT32(sizeof(OSDFont8a) == 0x24);

}  // namespace Jet
