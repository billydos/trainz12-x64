#pragma once

#include "GControl.h"

namespace Jet::UI {

class Cursor;

class EditBox : public GControl {
    friend class DropDown;

    void PositionCursor(const Rect*);
    void ResetBlink();

public:
    EditBox();
    ~EditBox() override;

    bool __cdecl LDown(Region**, const Point&) override;
    bool __cdecl GotFocus(Region**) override;
    bool __cdecl LostFocus(Region**) override;
    bool __cdecl GotKeyFocus() override;
    bool __cdecl LostKeyFocus() override;
    bool __cdecl KeyPress(KeyboardEvent) override;
    bool __cdecl CharInput(CharEvent) override;
    bool __cdecl Init() override;
    void __cdecl InitGraphics() override;
    void __cdecl InitMissingGraphics() override;
    bool __cdecl Timer() override;
    void __cdecl NewPos() override;
    void __cdecl SetDefaults() override;
    void __cdecl SetNewDefaults() override;
    void __cdecl SetCallback(const PString&, const CallBack&) override;
    void __cdecl PaintThis(Bitmap&, const Rect&, const Rect&) override;
    bool __cdecl GetProperties(ConfigData&, bool) const override;
    bool __cdecl SetProperties(const ConfigData&, DLTree<Region>*) override;
    void __cdecl RefreshConfig() override;
    void __cdecl ClampResize(Rect&, Rect::Handle) override;
    void __cdecl SetAutoSize() override;
    void __cdecl Dump(Console&) const override;
    void __cdecl SetDisabled(bool) override;
    bool __cdecl GetValueBool() const override;
    int __cdecl GetValueInt() const override;
    float __cdecl GetValueFloat() const override;
    const PString __cdecl GetValueString() const override;
    void __cdecl SetValueInt(int) override;
    void __cdecl SetValueFloat(float) override;
    void __cdecl SetValueString(const PString&) override;
    void __cdecl InitReference() override;
    Size __cdecl GetAutoSize() const override;
    virtual bool __cdecl NormalKeyPress(KeyboardEvent);
    virtual bool __cdecl EditKeyPress(KeyboardEvent);
    virtual bool __cdecl SetIcon(const PString&);
    virtual bool __cdecl SetIcon(int, const PString&);
    virtual bool __cdecl SetIcon(ResourceDatabase&, const PString&);
    virtual PString __cdecl GetDisplayValue() const;
    virtual void __cdecl UpdateState();
    virtual const Icon* __cdecl GetCurrentIconState() const;

    void __cdecl SetEdit(bool);
    void __cdecl SetAutoExpand(bool);
    void __cdecl SetReadOnly(bool);
    void __cdecl SetMultiline(bool);
    void __cdecl SetWordWrap(bool);
    void __cdecl SetWordDivision(bool);
    void __cdecl SetUsingStringTable(bool);
    void SetMaxLength(int);
    void __cdecl SetKeyLookupTable(const PString&);
    bool __cdecl IsReadOnly() const;
    bool __cdecl IsEdit() const;
    bool __cdecl IsAutoExpand() const;
    bool __cdecl IsMultiline() const;
    bool __cdecl IsWordWrap() const;
    bool __cdecl IsWordDivision() const;
    bool __cdecl IsUsingStringTable() const;
    const Icon& __cdecl GetNormalIcon() const;
    const Icon& __cdecl GetFocusIcon() const;
    const Icon& __cdecl GetDisabledIcon() const;
    void __cdecl Reset();
    void __cdecl InitControlGraphics();
    void __cdecl SetDefaultGraphics(const PString&);

    Icon normalIcon, focusIcon, disabledIcon;  // +0xd4
    const Icon* currentIcon;                  // +0x104
    const PString* displayText;               // +0x108
    PString text, savedText, keyLookup;        // +0x10c
    FontInformation fontInfo;                 // +0x118
    int maxLength, cursorIndex, cursorPosition, scroll;
    CallBack onUpdate, onAutoExpand, onEscape, onGotKeyFocus, onLostKeyFocus, onKeyPress, onDown;
    unsigned editFlags;                        // +0x148

protected:
    void __cdecl LostEditFocus() override;
    virtual bool __cdecl CursorLeft();
    virtual bool __cdecl CursorRight();
    virtual bool __cdecl CursorHome();
    virtual bool __cdecl CursorEnd();
    virtual bool __cdecl InsertChar(unsigned);
    virtual bool __cdecl EraseToStart();
    virtual bool __cdecl EraseToEnd();
    virtual void __cdecl Backspace();
    virtual void __cdecl Erase();
    virtual void __cdecl Enter();

    const PString& __cdecl GetText() const;
    void __cdecl SetText(const PString&);
    void __cdecl SetDisplayText(const PString*);
    bool __cdecl IsCursorVisible() const;
    void __cdecl SetCursorVisible(bool);
    void __cdecl UpdateAutoExpand();
    int __cdecl GetCursorIndex(const Point&);
    int __cdecl GetCursorPosition(const Rect*);
    void __cdecl SetCurrentValue(const PString&);
    void __cdecl CloseEditCursor();
    void NewStringValue();
    static Cursor* cursor;
};
JET_LAYOUT32(offsetof(EditBox, editFlags) == 0x148);

class DragnDrop : public EditBox {
public:
    void __cdecl SetDefaults() override;
};
JET_LAYOUT32(sizeof(DragnDrop) == 0x158);

}  // namespace Jet::UI
