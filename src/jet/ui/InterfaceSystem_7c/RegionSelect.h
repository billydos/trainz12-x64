#pragma once

#include <jet/Config.h>

namespace Jet {

class SelectionBox;
template <class T> class DLTree;

namespace UI {

class Mouse;
class Region;

// The base vtable at 0x5d0fc supplies the editor's inert defaults. RegionSelect
// keeps slots 5 and 9 and replaces the other callbacks.
class SelectBase : public DLListNode {
public:
    explicit SelectBase(int type) : type(type) {}
    virtual ~SelectBase() = default;
    virtual void Select() {}
    virtual void Unselect() {}
    virtual void Hilite() {}
    virtual void Unhilite() {}
    virtual void Dirty() {}
    virtual void Reset() {}
    virtual void MoveDelta(const Point&) {}
    virtual bool Del() { return false; }
    virtual SelectBase* Clone() { return nullptr; }
    virtual unsigned long Id() { return 0; }
    virtual void OnDrag(bool) {}
    virtual void Paint() {}  // MSVC puts Paint(Handle) first, in slot 12.
    virtual void Paint(Rect::Handle) {}
    virtual int IsOverlaps(const Rect&) const { return 0; }
    virtual Rect GetRect() const { return {}; }
    virtual const PString& GetName() const;
    virtual float GetClosestHandle(const Mouse&, Rect::Handle&);
    virtual void Resize(const Point&, Rect::Handle) {}
    virtual void OnAutoResize() {}
    virtual void ToggleRelativeFlag(Rect::Handle) {}
    virtual bool IsDragging() const { return false; }
    virtual bool IsHilited() const { return false; }
    virtual bool IsDirty() const { return false; }
    virtual bool IsVisible() const { return true; }
    virtual ConfigData GetConfigItem();
    virtual bool __cdecl GetProperties(ConfigData&, bool) const { return false; }
    virtual bool __cdecl SetProperties(const ConfigData&, DLTree<Region>*) { return false; }
    JET_HEAP_OBJECT

    int type;
};
JET_LAYOUT32(sizeof(SelectBase) == 0x10);

class RegionSelect : public SelectBase {
public:
    explicit RegionSelect(Region*);
    RegionSelect(const RegionSelect&);
    __declspec(dllexport) ~RegionSelect() override;
    RegionSelect& operator=(const RegionSelect&);
    JET_HEAP_ARRAYS

    Region* GetRegion() const;
    void Select() override;
    void Unselect() override;
    void Hilite() override;
    void Unhilite() override;
    void Reset() override;
    void MoveDelta(const Point&) override;
    bool Del() override;
    unsigned long Id() override;
    void OnDrag(bool) override;
    void Paint() override;
    void Paint(Rect::Handle) override;
    int IsOverlaps(const Rect&) const override;
    Rect GetRect() const override;
    const PString& GetName() const override;
    float GetClosestHandle(const Mouse&, Rect::Handle&) override;
    void Resize(const Point&, Rect::Handle) override;
    void OnAutoResize() override;
    void ToggleRelativeFlag(Rect::Handle) override;
    bool IsDragging() const override;
    bool IsHilited() const override;
    bool IsDirty() const override;
    bool IsVisible() const override;
    ConfigData GetConfigItem() override;
    bool __cdecl GetProperties(ConfigData&, bool) const override;
    bool __cdecl SetProperties(const ConfigData&, DLTree<Region>*) override;

private:
    void GetClosestHandleAt(float&, Rect::Handle&, const Point&, const Point&, Rect::Handle);
    int Priority() const;
    void UpdateBox();

    Region* region;
    SelectionBox* box = nullptr;
};
JET_LAYOUT32(sizeof(RegionSelect) == 0x18);

}  // namespace UI
}  // namespace Jet
