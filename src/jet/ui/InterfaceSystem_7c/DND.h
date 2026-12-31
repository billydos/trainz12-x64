#pragma once

#include <jet/FastDynamicArray.h>
#include <jet/Math.h>

namespace Jet {

template<class T> class DLList;

namespace UI {

class Dialog;
class Region;
struct RegionDisplay;
class SelectBase;

class DNDPack {
public:
    JET_HEAP_OBJECT
    JET_HEAP_ARRAYS
    DNDPack(const DNDPack&);
    DNDPack& operator=(const DNDPack&);
    __declspec(dllexport) virtual ~DNDPack();
    virtual void Moved(const Point&);
    virtual bool DoAbort();
    virtual void Abort();
    virtual void SetValid(bool);
    virtual void NewDialog(Dialog*);

protected:
    DNDPack();
};
JET_LAYOUT32(sizeof(DNDPack) == 4);

class DNDControlsPack : public DNDPack {
public:
    class Node {
    public:
        JET_HEAP_OBJECT
        Node(Region*, bool);
        ~Node();

        Region* control;
        Point position;
        Region* parent;
        unsigned terminateOnAbort : 1;
        unsigned hadCanvas : 1;
    };
    using Iterator = FastDynamicArray<Node*>::Iterator;

    DNDControlsPack();
    DNDControlsPack(Region*, bool);
    DNDControlsPack(const DLList<SelectBase>&, bool);
    DNDControlsPack(const DNDControlsPack&);
    DNDControlsPack& operator=(const DNDControlsPack&);
    __declspec(dllexport) ~DNDControlsPack() override;
    void Moved(const Point&) override;
    void Abort() override;
    void NewDialog(Dialog*) override;
    void AddToPack(Region*, bool);
    Region* Detach();
    Iterator First();
    Iterator End();
    Iterator Remove(Iterator&);

private:
    FastDynamicArray<Node*> nodes;
};
JET_LAYOUT32(sizeof(DNDControlsPack) == 8 && sizeof(DNDControlsPack::Node) == 0x14);

class DNDShadowControlPack : public DNDPack {
public:
    explicit DNDShadowControlPack(Region*);
    DNDShadowControlPack(const DNDShadowControlPack&);
    DNDShadowControlPack& operator=(const DNDShadowControlPack&);
    __declspec(dllexport) ~DNDShadowControlPack() override;
    void Moved(const Point&) override;
    void SetValid(bool) override;
    const Region* GetControl() const;
    Region* Detach();
    static void __cdecl SetDefaultDepth(int);

private:
    static int defaultDepth;
    Region* control;
    RegionDisplay* shadow;
    Point offset;
    Point origin;
};
JET_LAYOUT32(sizeof(DNDShadowControlPack) == 0x1c);

}  // namespace UI
}  // namespace Jet
