#pragma once

#include <jet/Bitmap.h>
#include <jet/FastDynamicArray.h>

namespace Jet {
class Canvas;
class LayerGroup;
}

namespace Jet::UI {

class Region;
struct RegionDisplay;

struct RegionDisplayManager {
    JET_HEAP_OBJECT
    explicit RegionDisplayManager(LayerGroup* group = nullptr);
    ~RegionDisplayManager();
    void Update(float dt);

    FastDynamicArray<RegionDisplay*> displays;
    FastDynamicArray<RegionDisplay*> pending;
    LayerGroup* group;
    static RegionDisplayManager* current;
};
JET_LAYOUT32(sizeof(RegionDisplayManager) == 0x0c);

// The manager keeps the bitmap and overlay alive until the fade-out finishes.
struct RegionDisplay : Bitmap {
    JET_HEAP_OBJECT
    explicit RegionDisplay(Region* owner, int depth = 0);
    ~RegionDisplay();
    void DoneDisplay();
    void Resize(const Size& size);
    void SetDirty(const Rect& rect);
    void SetVisible(bool show);
    void SetOpacity(float value);
    void SetPos(const Point& pos);
    void SetOffset(int x, int y);
    void SetClipping(const Rect& rect);
    void BringToFront();
    void Update(float dt);

    Region* region;                   // +0x44
    Point position;
    Rect clipping{-1, -1, -1, -1};
    Point offset{};
    Canvas* layer = nullptr;          // +0x68
    OptimalRects dirty{};
    OptimalRects active{};
    int depth;                        // +0x9c
    float opacity = 0;
    float targetOpacity = 1;
    unsigned queued : 1;
    unsigned visible : 1;
    unsigned closing : 1;

private:
    void Queue();
    void CreateLayer();
    void Fade(float step);
};
JET_LAYOUT32(sizeof(RegionDisplay) == 0xac);

}  // namespace Jet::UI
