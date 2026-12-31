#pragma once

#include <jet/RenderSystem.h>

namespace Jet {

class FontInstance;
class OSDConsole;

class RenderStatsConsole {
public:
    JET_HEAP_OBJECT
    JET_HEAP_ARRAYS
    RenderStatsConsole(RenderKernel* kernel, const Point& pos, const Size& size, bool detailed, float opacity);
    RenderStatsConsole(LayerGroup* group, RenderKernel* kernel, const Point& pos, const Size& size,
                       bool detailed, float opacity);
    RenderStatsConsole(const RenderStatsConsole&);
    RenderStatsConsole& operator=(const RenderStatsConsole&);
    __declspec(dllexport) virtual ~RenderStatsConsole();  // 1290 handles vector deletion too.
    virtual void __cdecl DisplayStats(float dt);

    void __cdecl SetVisible(bool value);
    bool __cdecl IsVisible() const;
    void __cdecl Init(const FontInstance& font);

protected:
    String FormatNumber(unsigned value);

    RenderKernel* kernel;
    OSDConsole* console;
    bool visible = true;
    bool detailed;
    char* buffer;

private:
    void InitOverlay(const Point& pos, const Size& size, float opacity);
};
JET_LAYOUT32(sizeof(RenderStatsConsole) == 0x14);

class PortalListConsole : public RenderStatsConsole {
public:
    PortalListConsole(RenderKernel* kernel, const Point& pos, const Size& size, float opacity);
    PortalListConsole(LayerGroup* group, RenderKernel* kernel, const Point& pos, const Size& size, float opacity);
    PortalListConsole(const PortalListConsole&);
    PortalListConsole& operator=(const PortalListConsole&);
    __declspec(dllexport) ~PortalListConsole() override;
    void __cdecl DisplayStats(float dt) override;
};
JET_LAYOUT32(sizeof(PortalListConsole) == 0x14);

class PortalStatsConsole : public RenderStatsConsole {
public:
    PortalStatsConsole(RenderKernel* kernel, const Point& pos, const Size& size, bool detailed, float opacity);
    PortalStatsConsole(LayerGroup* group, RenderKernel* kernel, const Point& pos, const Size& size,
                       bool detailed, float opacity);
    PortalStatsConsole(const PortalStatsConsole&);
    PortalStatsConsole& operator=(const PortalStatsConsole&);
    __declspec(dllexport) ~PortalStatsConsole() override;
    void __cdecl DisplayStats(float dt) override;
};
JET_LAYOUT32(sizeof(PortalStatsConsole) == 0x14);

} // namespace Jet
