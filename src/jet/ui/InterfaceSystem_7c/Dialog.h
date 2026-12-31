#pragma once

#include "CallBack.h"
#include "DialogResource.h"
#include "Region.h"

namespace Jet::UI {

class Auxiliary;

class Dialog : public Region {
public:
    Dialog();
    __declspec(dllexport) ~Dialog() override;

    bool __cdecl DragGotFocus(DNDPack*, bool) override;
    void __cdecl DoDrop(DNDPack*) override;
    void __cdecl SetViewPortSize(const Rect&) override;
    bool __cdecl Init() override;
    void __cdecl SetPos(int, int) override;
    void __cdecl SetSize(int, int) override;
    void __cdecl SetDefaults() override;
    void __cdecl SetCallback(const PString&, const CallBack&) override;
    CallBack __cdecl GetCallback(const PString&) override;
    bool __cdecl GetProperties(ConfigData&, bool) const override;
    bool __cdecl SetProperties(const ConfigData&, DLTree<Region>*) override;
    PString __cdecl GetTypeName() const override;
    void __cdecl Dump(Console&) const override;
    void __cdecl SetVisible(bool) override;
    virtual void __cdecl SetDirty(bool);
    virtual void __cdecl DoClose();
    virtual const char* __cdecl GetString(const PString&);

    void __cdecl SetVerticalSnap(int);
    void __cdecl SetHorizontalSnap(int);
    void __cdecl SetVerticalSnapDiv(int);
    void __cdecl SetHorizontalSnapDiv(int);
    void __cdecl SetSnapMode(bool);
    bool __cdecl IsSnapMode() const;
    void __cdecl SnapXYToGrid(Point&);
    const PString& __cdecl GetFile() const;
    void __cdecl SetFile(const PString&);
    const PString& GetFileName() const;
    void __cdecl SetLoadCRC(unsigned long);
    unsigned long __cdecl GetLoadCRC() const;
    void __cdecl SetLoaded(bool);
    bool __cdecl IsLoaded() const;
    void __cdecl SetEditMode(bool);
    bool __cdecl IsEditMode() const;
    void __cdecl SetActive(bool);
    bool __cdecl IsActive() const;
    bool __cdecl IsGameTransparent() const;
    void __cdecl SetResourceDatabase(const ResourceDatabase*);
    const ResourceDatabase* __cdecl GetResourceDatabase() const;
    void __cdecl SetDepth(int);
    int __cdecl GetDepth() const;
    Auxiliary* __cdecl GetAuxiliary();
    void __cdecl AddToAux(Region*);
    void __cdecl SetOpacity(float);
    void SetCanvasOffset(int, int);
    void SetClipping(const Rect&);
    Rect GetClipping();

    int depth;                         // +0x9c
    CallBack onClose;                  // +0xa0
    PString file;                      // +0xa4
    Auxiliary* auxiliary;              // +0xa8
    const ResourceDatabase* database;  // +0xac
    DialogInstance resource;           // +0xb0
    unsigned long loadCRC;             // +0xbc
    void* stringTable;                 // +0xc0
    unsigned long stringID;            // +0xc4
    unsigned dialogFlags;              // +0xc8
    int horizontalSnap, verticalSnap;  // +0xcc
    int horizontalDiv, verticalDiv;    // +0xd4
    PString typeName;                  // +0xdc

protected:
    explicit Dialog(int depth);

private:
    friend class DialogInstance;
    void __cdecl InitMembers();
    void __cdecl SetResource(const DialogInstance&);
};
JET_LAYOUT32(sizeof(Dialog) == 0xec);

}  // namespace Jet::UI
