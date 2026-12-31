#include "Sprite.h"

namespace Jet {
namespace {

// 0x100241d0: each acquire/release gets its own unnamed mutex and a Jet-allocated lock.
struct InstanceGuard {
    struct Lock : SingleLock {
        using SingleLock::SingleLock;
        JET_HEAP_OBJECT
    };
    Mutex mutex;
    Lock* lock = new Lock(&mutex, true);
    ~InstanceGuard() { delete lock; }
};

}  // namespace

using SpriteShare = SharedInstance<UI::InterfaceSprite>;

UI::InterfaceSprite* SpriteShare::sharedInstance = nullptr;
unsigned long SpriteShare::referenceCount = 0;

SpriteShare::SharedInstance()
{
    InstanceGuard guard;
    if (!referenceCount && !sharedInstance) sharedInstance = new UI::InterfaceSprite;
    ++referenceCount;
}

SpriteShare::~SharedInstance()
{
    InstanceGuard guard;
    // 0x10024153: the last release deletes the sprite but leaves the exported pointer unchanged.
    if (!--referenceCount) delete sharedInstance;
}

SpriteShare& SpriteShare::operator=(const SpriteShare&) = default;
UI::InterfaceSprite& __cdecl SpriteShare::Instance() { return *sharedInstance; }

namespace UI {

InterfaceSprite::InterfaceSprite() : SpriteManager(PString("InterfaceSpriteManager"), 10, true, true)
{
    SetPriority(11000);
}

InterfaceSprite::InterfaceSprite(const InterfaceSprite&) = default;
InterfaceSprite::~InterfaceSprite() = default;
InterfaceSprite& InterfaceSprite::operator=(const InterfaceSprite&) = default;

void InterfaceSprite::AddUIControl(InterfaceSpriteControl* control) { controls.Add(control); }

void InterfaceSprite::RemoveUIControl(InterfaceSpriteControl* control)
{
    for (unsigned i = 0; i < controls.Count(); ++i) {
        if (controls[i] != control) continue;
        auto it = controls.Index(i);
        controls.Remove(it);
        return;
    }
}

// 0x10024330 re-reads both the count and the array after each callback.
void __cdecl InterfaceSprite::UpdateUIControls()
{
    for (unsigned i = 0; i < controls.Count(); ++i) controls[i]->UpdateControl();
}

void __cdecl InterfaceSprite::UpdateUIVisible()
{
    for (unsigned i = 0; i < controls.Count(); ++i) controls[i]->UpdateVisible();
}

InterfaceSpriteControl::InterfaceSpriteControl() { Instance().AddUIControl(this); }
InterfaceSpriteControl::~InterfaceSpriteControl() { Instance().RemoveUIControl(this); }

// Unlike default construction, copying only installs the control vptr and acquires no share.
InterfaceSpriteControl::InterfaceSpriteControl(const InterfaceSpriteControl&) = default;
InterfaceSpriteControl& InterfaceSpriteControl::operator=(const InterfaceSpriteControl&) = default;

}  // namespace UI
}  // namespace Jet
