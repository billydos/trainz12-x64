#pragma once

#include "State.h"

namespace Jet::UI {

class DNDPack;

class DragNDropState : public State {
public:
    DragNDropState();
    __declspec(dllexport) ~DragNDropState() override;
    JET_HEAP_ARRAYS

    void __cdecl Animate() override;
    void __cdecl Init() override;
    void __cdecl Open(const Mouse&, State*) override;
    void __cdecl Cancel() override;
    void __cdecl Update(float) override;
    void __cdecl UpdateAutomatic(const Mouse&) override;
    void __cdecl LClick(const Mouse&) override;
    void __cdecl RClick(const Mouse&) override;
    void __cdecl LDown(const Mouse&) override;
    bool __cdecl KeyDown(KeyboardEvent) override;
    void __cdecl Moved(const Mouse&, const Point&) override;
    void __cdecl LDragEnd(const Point&) override;
    bool __cdecl IsSelectActive() override;
    void __cdecl Paint() override;

    void __cdecl Open(Region*, bool);
    void __cdecl Open(const DLList<SelectBase>&, bool);
    void __cdecl Open(DNDPack*);
    void __cdecl Moved(const Point&);
    void __cdecl Abort();
    void __cdecl DropIt();

private:
    void StartDrag();
    Region* __cdecl FindDropObject(const Point&);
    void __cdecl SetDragFocus(Region*);

    DNDPack* pack = nullptr;
    bool valid;
    State* returnState;
    unsigned startFrame = 0;
    unsigned frame = 0;
};
JET_LAYOUT32(sizeof(DragNDropState) == 0x2ec);

} // namespace Jet::UI
