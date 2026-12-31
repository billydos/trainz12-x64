#pragma once

#include "../InterfaceResources_7c/Cursor.h"
#include "ResourceReference.h"

namespace Jet {

class Canvas;
class LayerGroup;

namespace UI {

class Cursor {
public:
    JET_HEAP_OBJECT
    Cursor();
    Cursor(const Cursor& other);
    ~Cursor();
    Cursor& operator=(const Cursor& other);
    Cursor& __cdecl operator=(const PString& value);
    void __cdecl operator=(const Point& point);
    int __cdecl operator==(const Cursor& other) const;
    int __cdecl operator!=(const Cursor& other) const;
    __cdecl operator bool() const;
    __cdecl operator PString&();
    __cdecl operator const PString&() const;
    operator const Rect() const;

    const ResourceReference<const CursorResource>& __cdecl GetInstance() const;
    const PString& __cdecl GetName() const;
    void __cdecl Init(const ResourceDatabase* db, const PString& value, LayerGroup* group);
    void __cdecl Init(const ResourceReference<const CursorResource>& value, LayerGroup* group);
    void __cdecl SetVisible(bool visible);
    bool __cdecl IsVisible() const;
    void __cdecl SetScale(float scale);
    void __cdecl SetPriority(int priority);

private:
    void CreateCanvas(LayerGroup* group, bool replace);

    Point position{};
    ResourceReference<const CursorResource> instance;
    PString name;
    Canvas* canvas = nullptr;
};
JET_LAYOUT32(sizeof(Cursor) == 0x14);

}  // namespace UI
}  // namespace Jet
