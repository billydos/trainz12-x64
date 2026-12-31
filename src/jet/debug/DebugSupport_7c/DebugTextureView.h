#pragma once

#include <jet/DynamicArray.h>
#include <jet/RenderSystem.h>

namespace Jet {

class DebugTextureView : public Overlay {
public:
    DebugTextureView();
    DebugTextureView(const DebugTextureView&);
    DebugTextureView& operator=(const DebugTextureView&);
#if defined(DebugSupport_7c_EXPORTS)
    __declspec(dllexport) // MSVC must emit vector deletion as well as scalar deletion in slot 0.
#endif
    ~DebugTextureView() override;
    JET_HEAP_ARRAYS

    void __cdecl AddTexture(const Texture* texture);
    void __cdecl AddTexture(const Texture* texture, const Vector4& bounds);
    void __cdecl AddTexture(const DisplayTexture* texture);
    void __cdecl AddTexture(const DisplayTexture* texture, const Vector4& bounds);
    void __cdecl RemoveTexture(const Texture* texture);
    void __cdecl RemoveTexture(const DisplayTexture* texture);
    void __cdecl Render() override;  // 6

protected:
    struct TexInfo {
        explicit TexInfo(const Texture* value);
        explicit TexInfo(const DisplayTexture* value) : displayTexture(value) {}
        ~TexInfo();
        JET_HEAP_OBJECT

        const Texture* texture = nullptr;                // retained
        const DisplayTexture* displayTexture = nullptr;  // borrowed
        Vector4 bounds{};
        bool alphaTest = false;
        int cell = -1;
    };
    JET_LAYOUT32(sizeof(TexInfo) == 0x20);

    void __cdecl DeleteTexture(Array<TexInfo*, 128>::Iterator& it);
    void __cdecl DrawQuad(Display* display, const DisplayTexture* image, const Vector4& bounds) const;

private:
    void Append(TexInfo* info, const Vector4* bounds);
    Array<TexInfo*, 128> textures;  // +0x3c
    int nextCell = 0;               // +0x48
    int columns = 8;                // +0x4c
};
JET_LAYOUT32(sizeof(DebugTextureView) == 0x50);

}  // namespace Jet
