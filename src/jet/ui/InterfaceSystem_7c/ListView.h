#pragma once

#include "Group.h"
#include "CallBack.h"

namespace Jet::UI {

class ListView : public Group {
public:
    ListView();
    __declspec(dllexport) ~ListView() override;

    bool __cdecl LDown(Region**, const Point&) override;
    bool __cdecl RDown(Region**, const Point&) override;
    bool __cdecl RUp(Region**, const Point&) override;
    bool __cdecl Delta(Region**, const Point&) override;
    bool __cdecl LostFocus(Region**) override;
    bool __cdecl GotKeyFocus() override;
    bool __cdecl Init() override;
    void __cdecl Newsize() override;
    void __cdecl NewsizeSub(Region*) override;
    void __cdecl SetNewDefaults() override;
    void __cdecl SetCallback(const PString&, const CallBack&) override;
    CallBack __cdecl GetCallback(const PString&) override;
    Point __cdecl GetPosOffs() const override;
    void __cdecl AddControl(Region*) override;
    void __cdecl PaintChildren(Bitmap&, const Point&, const Rect&) override;
    bool __cdecl GetProperties(ConfigData&, bool) const override;
    bool __cdecl SetProperties(const ConfigData&, DLTree<Region>*) override;
    void __cdecl ClampResize(Rect&, Rect::Handle) override;
    void __cdecl ClampPos(Rect&) override;
    void __cdecl Unlink() override;
    void __cdecl SetViewSize(const Size&) override;
    void __cdecl SetViewPos(const Point&) override;
    const Size __cdecl GetViewSize() const override;
    const Point __cdecl GetViewPos() const override;
    virtual void __cdecl AddControl(Region*, Region*);

    void __cdecl SetupTree();
    void __cdecl SetLockedView(bool);
    void __cdecl SetDefaultGraphics(const PString&);
    void __cdecl DoVUpdate(void*);
    void __cdecl DoHUpdate(void*);
    void __cdecl LineUp();
    void __cdecl LineDown();
    void __cdecl ColumnLeft();
    void __cdecl ColumnRight();
    void __cdecl PageDown();
    void __cdecl PageUp();

private:
    friend class Scroller;
    void __cdecl HideControls(IChildNode*);
    void __cdecl ShowControls(IChildNode*);
    void __cdecl Contract(IChildNode*);
    void __cdecl Expand(IChildNode*);
    void __cdecl SetVisibleRecursive(Region*, bool);
    static IChildNode* NextExpanded(IChildNode*);
    static void SetControlsVisible(IChildNode*, bool);
    void __cdecl SetVisibleBranch(Region*, bool);
    int __cdecl GetChildListHeight(Region*);
    IChildNode* __cdecl FindFirstVisible(IChildNode*, int, int);
    IChildNode* __cdecl PaintNodes_R(Bitmap&, IChildNode*, const Point&, const Rect&, int);
    void __cdecl PaintTree(Bitmap&, const Point&, const Rect&);
    void __cdecl PaintChildLink(IChildNode*, IChildNode*, int, const Point&, const Rect&);
    void __cdecl PaintNextLink(IChildNode*, IChildNode*, int, const Point&, const Rect&);
    void EndPan();
    void ScrollItem(bool horizontal, bool forward);

    Point viewPos_{};       // +0x12c
    Size viewSize_{};       // +0x134
    bool locked_ : 1 = false;
    bool panning_ : 1 = false;
    CallBack onVertical_;   // +0x140
    CallBack onHorizontal_; // +0x144
    int verticalOffset_{};  // +0x148
};
JET_LAYOUT32(sizeof(ListView) == 0x158);

}  // namespace Jet::UI
