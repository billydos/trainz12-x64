#pragma once

#include <jet/DynamicArray.h>
#include <jet/Render2DCore.h>

namespace Jet {

namespace SingletonPolicy {
struct MultiThreaded;
struct DefaultCreate;
struct DefaultDelete;
}

namespace UI {
class InterfaceSprite;
class InterfaceSpriteControl;
}

template <class T, class Threading = SingletonPolicy::MultiThreaded, class Create = SingletonPolicy::DefaultCreate,
          class Delete = SingletonPolicy::DefaultDelete>
class SharedInstance;

template <>
class SharedInstance<UI::InterfaceSprite> {
public:
    SharedInstance& operator=(const SharedInstance&);

protected:
    SharedInstance();
    ~SharedInstance();
    static UI::InterfaceSprite& __cdecl Instance();

private:
    static UI::InterfaceSprite* sharedInstance;
    static unsigned long referenceCount;
};

namespace UI {

// dllexport on the two destructors makes MSVC emit vector deletion in slot 0, not just scalar deletion.
class InterfaceSprite : public SpriteManager {
public:
    InterfaceSprite(const InterfaceSprite&);
    __declspec(dllexport) ~InterfaceSprite() override;
    InterfaceSprite& operator=(const InterfaceSprite&);

    void __cdecl UpdateUIControls();
    void __cdecl UpdateUIVisible();
    JET_HEAP_ARRAYS

protected:
    friend class Jet::SharedInstance<InterfaceSprite>;
    friend class InterfaceSpriteControl;
    InterfaceSprite();
    void AddUIControl(InterfaceSpriteControl* control);
    void RemoveUIControl(InterfaceSpriteControl* control);

private:
    Array<InterfaceSpriteControl*, 128> controls;
};
JET_LAYOUT32(sizeof(InterfaceSprite) == 0x58);

class InterfaceSpriteControl : public SharedInstance<InterfaceSprite> {
public:
    InterfaceSpriteControl();
    InterfaceSpriteControl(const InterfaceSpriteControl&);
    __declspec(dllexport) virtual ~InterfaceSpriteControl();
    InterfaceSpriteControl& operator=(const InterfaceSpriteControl&);
    JET_HEAP_OBJECT
    JET_HEAP_ARRAYS

protected:
    friend class InterfaceSprite;
    // Both base callbacks return zero (0x1003e100); the dispatchers ignore the result.
    virtual int UpdateControl() { return 0; }
    virtual int UpdateVisible() { return 0; }
};
JET_LAYOUT32(sizeof(InterfaceSpriteControl) == 4);

}  // namespace UI
}  // namespace Jet
