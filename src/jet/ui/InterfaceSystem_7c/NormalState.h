#pragma once

#include "State.h"

namespace Jet::UI {

class NormalState : public State {
public:
    NormalState();
    void __cdecl Open(const Mouse&, State*) override;
    void __cdecl Close(const Mouse&, State*) override;
    void __cdecl UpdateAutomatic(const Mouse&) override;
    void __cdecl LClick(const Mouse&) override;
    void __cdecl RClick(const Mouse&) override;
    void __cdecl DoubleRClick(const Mouse&) override;
    void __cdecl DoubleLClick(const Mouse&) override;
    void __cdecl LDown(const Mouse&) override;
    void __cdecl LUp(const Mouse&) override;
    void __cdecl RDown(const Mouse&) override;
    void __cdecl RUp(const Mouse&) override;
    void __cdecl Moved(const Mouse&, const Point&) override;
    void __cdecl Delta(const Mouse&, const Point&) override;
    void __cdecl LDragBegin(const Point&) override;

private:
    virtual Region* __cdecl FindDragObject(Region*);  // slot 45

    // Slots 46-55 all point to the bare return at RVA 8c00.
    virtual void __cdecl BackgroundLClick(const Mouse&) {}
    virtual void __cdecl BackgroundRClick(const Mouse&) {}
    virtual void __cdecl BackgroundDoubleLClick(const Mouse&) {}
    virtual void __cdecl BackgroundDoubleRClick(const Mouse&) {}
    virtual void __cdecl BackgroundLDown(const Mouse&) {}
    virtual void __cdecl BackgroundLUp(const Mouse&) {}
    virtual void __cdecl BackgroundRDown(const Mouse&) {}
    virtual void __cdecl BackgroundRUp(const Mouse&) {}
    virtual void __cdecl BackgroundMoved(const Mouse&, const Point&) {}
    virtual void __cdecl BackgroundUpdateAutomatic(const Mouse&) {}

    unsigned reserved2d8;
};
JET_LAYOUT32(sizeof(NormalState) == 0x2dc);

} // namespace Jet::UI
