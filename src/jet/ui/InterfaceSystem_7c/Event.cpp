#include <jet/InputSystem.h>

// The original's pure virtual target at 0x1003e100 returns zero, including on abstract overlay tables.
extern "C" int __cdecl _purecall() { return 0; }

namespace Jet::UI {

class PlugIn;

// This base is a callback sink, not the State input router. All void hooks fold to 0x10008c00.
// Only the two predicates (slots 18 and 23) can be distinguished in this table.
class Event {
public:
    Event();
    Event(const Event&);
    Event& operator=(const Event&);
    void __cdecl SetOnMoved(bool);

    virtual void __cdecl GotFocus(void*);
    virtual void __cdecl OnGotFocus();
    virtual void __cdecl OnLostFocus();
    virtual void __cdecl OnGotKeyFocus();
    virtual void __cdecl OnLostKeyFocus();
    virtual void __cdecl OnMoved(const Point&);
    virtual void __cdecl OnLDown(const Point&);
    virtual void __cdecl OnLUp(const Point&);
    virtual void __cdecl OnLClick(const Point&);
    virtual void __cdecl OnLDoubleClick(const Point&);
    virtual void __cdecl OnMDown(const Point&);
    virtual void __cdecl OnMUp(const Point&);
    virtual void __cdecl OnMClick(const Point&);
    virtual void __cdecl OnMDoubleClick(const Point&);
    virtual void __cdecl OnRDown(const Point&);
    virtual void __cdecl OnRUp(const Point&);
    virtual void __cdecl OnRClick(const Point&);
    virtual void __cdecl OnRDoubleClick(const Point&);
    virtual bool __cdecl OnKeyPress(KeyboardEvent);
    virtual void __cdecl OnDragBegin();
    virtual void __cdecl OnDragEnd();
    virtual void __cdecl OnDragMoved();
    virtual void __cdecl OnDelta(const Point&);
    virtual bool __cdecl IsEnabled() const;

private:
    void __cdecl SetParent(PlugIn*);
    PlugIn* parent;  // 0x10001360 only installs the vptr
};
JET_LAYOUT32(sizeof(Event) == 8);

Event::Event() = default;
Event::Event(const Event&) = default;
Event& Event::operator=(const Event&) = default;
void __cdecl Event::SetParent(PlugIn* p) { parent = p; }
void __cdecl Event::SetOnMoved(bool) {}
void __cdecl Event::GotFocus(void*) {}
void __cdecl Event::OnGotFocus() {}
void __cdecl Event::OnLostFocus() {}
void __cdecl Event::OnGotKeyFocus() {}
void __cdecl Event::OnLostKeyFocus() {}
void __cdecl Event::OnMoved(const Point&) {}
void __cdecl Event::OnLDown(const Point&) {}
void __cdecl Event::OnLUp(const Point&) {}
void __cdecl Event::OnLClick(const Point&) {}
void __cdecl Event::OnLDoubleClick(const Point&) {}
void __cdecl Event::OnMDown(const Point&) {}
void __cdecl Event::OnMUp(const Point&) {}
void __cdecl Event::OnMClick(const Point&) {}
void __cdecl Event::OnMDoubleClick(const Point&) {}
void __cdecl Event::OnRDown(const Point&) {}
void __cdecl Event::OnRUp(const Point&) {}
void __cdecl Event::OnRClick(const Point&) {}
void __cdecl Event::OnRDoubleClick(const Point&) {}
bool __cdecl Event::OnKeyPress(KeyboardEvent) { return false; }
void __cdecl Event::OnDragBegin() {}
void __cdecl Event::OnDragEnd() {}
void __cdecl Event::OnDragMoved() {}
void __cdecl Event::OnDelta(const Point&) {}
bool __cdecl Event::IsEnabled() const { return true; }

}  // namespace Jet::UI
