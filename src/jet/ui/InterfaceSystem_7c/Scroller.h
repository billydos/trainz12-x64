#pragma once

#include "Group.h"

namespace Jet::UI {

class ListView;
class Slider;

class Scroller : public GControl {
public:
    enum SliderMode : int { SliderHidden, SliderVisible, SliderAuto };

    Scroller();
    __declspec(dllexport) ~Scroller() override;

    bool __cdecl GotKeyFocus() override;
    bool __cdecl LostKeyFocus() override;
    bool __cdecl KeyPress(KeyboardEvent) override;
    bool __cdecl DragGotFocus(DNDPack*, bool) override;
    void __cdecl DragLostFocus(DNDPack*) override;
    void __cdecl DoDrop(DNDPack*) override;
    bool __cdecl Init() override;
    void __cdecl Newsize() override;
    void __cdecl NewsizeSub(Region*) override;
    void __cdecl SetDefaults() override;
    void __cdecl SetCallback(const PString&, const CallBack&) override;
    CallBack __cdecl GetCallback(const PString&) override;
    void __cdecl UnlinkControl(Region*) override;
    void __cdecl AddControl(Region*) override;
    bool __cdecl GetProperties(ConfigData&, bool) const override;
    bool __cdecl SetProperties(const ConfigData&, DLTree<Region>*) override;
    void __cdecl RefreshConfig() override;
    void __cdecl NewDialog() override;
    void __cdecl SetAutoSize() override;
    bool __cdecl GetValueBool() const override;
    int __cdecl GetValueInt() const override;
    float __cdecl GetValueFloat() const override;
    const PString __cdecl GetValueString() const override;
    void __cdecl SetValueBool(bool) override;
    void __cdecl SetValueInt(int) override;
    void __cdecl SetValueFloat(float) override;
    void __cdecl SetValueString(const PString&) override;

    virtual void __cdecl LineUp();
    virtual void __cdecl LineDown();
    virtual void __cdecl ColumnLeft();
    virtual void __cdecl ColumnRight();
    virtual GControl* __cdecl GetSelected() const;

    void __cdecl SetVerSliderMode(SliderMode);
    void __cdecl SetHozSliderMode(SliderMode);
    void __cdecl SetLockedView(bool);
    void __cdecl SetKeepBottomBased(bool);
    void __cdecl SetModeFixed(bool);
    void __cdecl SetFramed(bool);
    bool __cdecl IsFramed() const;
    bool __cdecl IsAutoSize() const;
    void __cdecl SetAutoSize(bool);
    void __cdecl SetArrangement(Group::Arrange);
    void __cdecl RefreshSliderSettings();
    void __cdecl SetDefaultGraphics(const PString&);
    void __cdecl PageUp();
    void __cdecl PageDown();
    const Rect __cdecl GetViewRect();
    Point __cdecl GetViewPos() const;
    Size __cdecl GetViewSize() const;
    Size __cdecl GetIdealSize() const;
    void __cdecl SetViewPos(const Point&);

    ListView* __cdecl GetListView() const;
    void __cdecl AddControl(Region*, Region*);
    void __cdecl AddItem(GControl*);
    GControl* __cdecl AddItem(const PString&);
    void __cdecl AddItemFast(GControl*);
    void __cdecl RemoveItem(GControl*);
    void __cdecl DeleteItem(GControl*);
    void __cdecl DeleteItem(const PString&);
    void __cdecl DeleteAll();
    void __cdecl MoveUp(GControl*);
    void __cdecl MoveDown(GControl*);
    void __cdecl MoveTop(GControl*);
    void __cdecl MoveBottom(GControl*);
    void __cdecl SelectItem(GControl*);
    void __cdecl ClearSelected();
    void __cdecl Sort(const PString&, const PString&, bool);
    void __cdecl Sort(bool, bool);
    int __cdecl GetCount() const;
    int __cdecl GetSelectedCount() const;
    void __cdecl GetList(FastDynamicArray<Region*>&);
    void __cdecl GetSelectedList(FastDynamicArray<Region*>&);
    void __cdecl SetupTree();
    void __cdecl AddTreeNode(GControl*);
    void __cdecl AddTreeNode(GControl*, GControl*);

protected:
    friend class ListView;
    SliderMode __cdecl GetVerSliderMode() const;
    SliderMode __cdecl GetHozSliderMode() const;
    bool __cdecl IsAutoArrange() const;
    void __cdecl SetAutoArrange(bool);
    void __cdecl RefreshSliders();
    void __cdecl RefreshSliderPositions();

    Slider* verSlider_;       // +0xd4
    Slider* hozSlider_;       // +0xd8
    ListView* listView_;      // +0xdc
    unsigned scrollerFlags_;  // +0xe0
    unsigned sliderModes_;    // +0xe4, signed nibbles: horizontal, vertical
    Rect indent_;             // +0xe8
};
JET_LAYOUT32(sizeof(Scroller) == 0x104);

}  // namespace Jet::UI
