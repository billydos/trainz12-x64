#pragma once

#include "Progress.h"

namespace Jet::UI {

class Button;

class Spin : public Progress {
public:
    Spin();
    __declspec(dllexport) ~Spin() override;

    bool __cdecl Init() override;
    void __cdecl Newsize() override;
    void __cdecl SetDefaults() override;
    void __cdecl SetNewDefaults() override;
    void __cdecl PaintThis(Bitmap&, const Rect&, const Rect&) override;
    void __cdecl Inc() override;
    void __cdecl Dec() override;
    const PString __cdecl GetValueString() const override;
    int __cdecl GetValueInt() const override;
    void __cdecl SetValueInt(int) override;
    void __cdecl SetDefaultGraphics(const PString&);
    void __cdecl SetButtonCallback(const char*, const CallBack&);

protected:
    bool IsVertical() const { return orientation == TopToBottom || orientation == BottomToTop; }
    Button* decButton;
    Button* incButton;
};
JET_LAYOUT32(sizeof(Spin) == 0x110);

class Slider : public Spin {
public:
    Slider();
    __declspec(dllexport) ~Slider() override;

    bool __cdecl Init() override;
    void __cdecl SetDefaults() override;
    void __cdecl SetNewDefaults() override;
    void __cdecl SetOrientation(Mode) override;
    void __cdecl ClampResize(Rect&, Rect::Handle) override;
    bool __cdecl LDown(Region**, const Point&) override;
    bool __cdecl LUp(Region**, const Point&, bool) override;
    bool __cdecl Delta(Region**, const Point&) override;
    void __cdecl Newsize() override;
    void __cdecl PaintThis(Bitmap&, const Rect&, const Rect&) override;
    void __cdecl SetDefaultGraphics(const PString&);

private:
    Rect __cdecl GetRect();
};
JET_LAYOUT32(sizeof(Slider) == 0x110);

}  // namespace Jet::UI
