#pragma once

#include "GControl.h"
#include <jet/FastDynamicArray.h>

namespace Jet::UI {

class Window;

class Paragraph : public GControl {
public:
    enum ParagraphFlags : unsigned { WordWrap = 1, AutoSizeHoriz = 2, AutoSizeVert = 4, ShrinkHoriz = 32 };

    class TextItem;
    using TextCallback = void (GControl::*)(const TextItem*);

    class TextItem : public ReferenceCount {
    public:
        JET_HEAP_OBJECT
        enum TextItemFlags : unsigned { ChangeCursor = 1, ChangeFont = 2, Clickable = 4 };

        TextItem(const String&, const IFont&, TextItemFlags, const IFont&, const PString&, GControl*, TextCallback);

        String text;
        TextItemFlags flags;
        IFont normal, hover, current;
        PString cursor;
        GControl* target;
        TextCallback callback;
    };

    __declspec(dllexport) Paragraph(Just = JustLeft, int lineSpacing = 4, int borderSpacing = 2,
                                   ParagraphFlags = static_cast<ParagraphFlags>(WordWrap | AutoSizeVert));
    __declspec(dllexport) ~Paragraph() override;

    bool __cdecl LDown(Region**, const Point&) override;
    bool __cdecl Move(Region**, const Point&) override;
    bool __cdecl GotFocus(Region**) override;
    bool __cdecl LostFocus(Region**) override;
    bool __cdecl Init() override;
    void __cdecl SetNewDefaults() override;
    void __cdecl PaintThis(Bitmap&, const Rect&, const Rect&) override;
    void __cdecl SetAutoSize() override;
    void __cdecl Dump(Console&) const override;

    ParagraphFlags Flags() const;
    bool IsWordWrap() const;
    void SetWordWrap(bool);
    bool IsAutoSizeVert() const;
    void SetAutoSizeVert(bool);
    bool IsAutoSizeHoriz() const;
    void SetAutoSizeHoriz(bool);
    bool IsLeftJust() const;
    bool IsRightJust() const;
    bool IsHCenterJust() const;
    Just HorizJust() const;
    void SetHorizJust(Just);
    int LineSpacing() const;
    void SetLineSpacing(int);
    int BorderSpacing() const;
    void SetBorderSpacing(int);
    void SetConstraints(const Size&);
    void Clear();
    void AddText(const String&);
    void AddText(const String&, const IFont&, TextItem::TextItemFlags, const IFont&, const PString&, GControl*, TextCallback);
    void AddText(TextItem*);
    void ScriptAddText(const PString&);
    void TestCallback(const TextItem*);

private:
    using Items = FastDynamicArray<TextItem*, 13>;
    using Iterator = Items::Iterator;
    struct Hit {
        Rect area;
        TextItem* item;
        const char* text;
        int length;
    };
    JET_LAYOUT32(sizeof(Hit) == 0x1c);

    virtual Paragraph* IsParagraph();
    void PaintText(Bitmap&, const Rect&, int, int&, int&, int&, int, int, Iterator);
    void PaintText(Bitmap&, const Rect&, int, int&, int&, int&, int, int, const char*, int, Iterator);
    int GetNewXPos(const char*, int, Iterator, int, int, int&);
    void DetermineSize(Size&, int&, ParagraphFlags);
    void DetermineSize(Size&, int&, int&, int&, int&, const TextItem*, ParagraphFlags);
    void DetermineSize(Size&, int&, int&, int&, int&, const char*, int, const TextItem*, ParagraphFlags);
    const Window* WindowPosition(Point&) const;
    int FindHit(Point) const;
    void RestoreFont();

    Items items;                     // +0xd4
    Size constraints{};
    unsigned paragraphFlags;
    FastDynamicArray<Hit, 17> hits;  // +0xe4, borrows items and their string buffers
    bool cursorPushed = false;
    int hovered = -1;
    int lineSpacing, borderSpacing, doubleBorder;
    Just horizontal;
};
JET_LAYOUT32(sizeof(Paragraph::TextItem) == 0x58);
JET_LAYOUT32(sizeof(Paragraph) == 0x10c);

}  // namespace Jet::UI
