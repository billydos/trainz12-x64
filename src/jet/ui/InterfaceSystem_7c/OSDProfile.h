#pragma once

#include "OSD.h"

#include <jet/InputSystem.h>

namespace Jet {

class OSDProfile : public OSD, public InputUIExtensionObserver {
public:
    OSDProfile();  // default constructor closure
    OSDProfile(const PString& name, int priority);
    OSDProfile(LayerGroup* group, const PString& name, int priority);
    OSDProfile(const OSDProfile&);
    OSDProfile& operator=(const OSDProfile&);
    ~OSDProfile() override;

    void __cdecl SetGraph(unsigned value);
    unsigned __cdecl GetGraph() const;
    void __cdecl SetTracePointGraphWidth(unsigned value);
    unsigned __cdecl GetTracePointGraphWidth() const;
    void __cdecl SetTracePointNumFrames(unsigned value);
    unsigned __cdecl GetTracePointNumFrames() const;
    void __cdecl Update(float elapsed) override;
    InputEvent::Propagation __cdecl OnMouseEvent(const MouseEvent& event) override;

protected:
    void __cdecl Render() override;
    virtual void __cdecl RenderGraph(const Point& start);
    virtual void __cdecl RenderBarGraph(const Point& start);
    virtual void __cdecl RenderMiniGraph(const Point& start);
    virtual void __cdecl RenderFrameTimeGraph(const Point& start);
    virtual void __cdecl RenderTracePointGraph(const Point& start);

    static const Color colors[20];
    static unsigned numColors;

private:
    struct ExtraInfo {
        JET_HEAP_OBJECT
        const char* name;
        unsigned ticks[64];
        unsigned Peak() const;
    };
    JET_LAYOUT32(sizeof(ExtraInfo) == 0x104);

    void __cdecl Initialize();
    float __cdecl GetHeight() const;
    void __cdecl RenderGraph(const Point& start, const ExtraInfo* info, const Color& tint, float height, unsigned peak);
    void __cdecl RenderBar(const Point& start, const Color& tint, unsigned ticks, unsigned peak, unsigned localPeak);
    void __cdecl RenderObjectTime(const Point& start, Color tint, const unsigned* ticks, unsigned* totals,
                                  float height, float scale);
    unsigned Peak() const;

    Array<ExtraInfo*, 128> histories;  // +0x5c, after the observer vptr
    ExtraInfo* rows[10];              // +0x68, current profile sort order
    float frameTimes[64];             // +0x90, nanoseconds
    unsigned count = 0;
    unsigned graph = 0;
    unsigned cursor = 0;
    unsigned traceWidth = 800;
    unsigned traceFrames = 5;
    bool paused = false;
};
JET_LAYOUT32(sizeof(OSDProfile) == 0x1a8);

}  // namespace Jet
