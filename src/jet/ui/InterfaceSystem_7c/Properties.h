#pragma once

#include "Dialog.h"
#include "GControl.h"

namespace Jet {

template<class T> class DLList;

namespace UI {

class Button;
class EditBox;
class Scroller;
class SelectBase;
class Static;

class IPropBase : public GControl {
public:
    IPropBase();
    bool __cdecl Init() override;
    void __cdecl SetDefaults() override;
    void __cdecl SetColumn(int column, int pos) override;
    virtual void __cdecl SetProperty(ConfigData&, int depth);  // slot 95

protected:
    Static* label = nullptr;
};
JET_LAYOUT32(sizeof(IPropBase) == 0xe4);

class IPropValue : public IPropBase {
public:
    void __cdecl SetDefaults() override;
    void __cdecl SetColumn(int column, int pos) override;
    void __cdecl SetProperty(ConfigData&, int depth) override;

private:
    EditBox* editor = nullptr;
};
JET_LAYOUT32(sizeof(IPropValue) == 0xe8);

class IProperties : public Dialog {
public:
    IProperties();
    __declspec(dllexport) ~IProperties() override;
    void __cdecl Refresh(const DLList<SelectBase>*);
    bool __cdecl Init() override;
    void __cdecl SetDefaults() override;
    CallBack __cdecl GetCallback(const PString&) override;
    void __cdecl DoClose() override;

private:
    void AddProperties(ConfigData&, GControl* parent, int depth);
    void __cdecl DoSelection();
    void __cdecl DoApply();
    void __cdecl DoOk();
    void __cdecl DoCancel();

    Scroller* tree = nullptr;  // +0xe0
    Button* apply = nullptr;
    Button* ok = nullptr;
    Button* cancel = nullptr;
    PString resourceName;      // +0xf0
    const DLList<SelectBase>* selection = nullptr;
    ConfigData* properties = nullptr;
};
JET_LAYOUT32(sizeof(IProperties) == 0x108);

}  // namespace UI
}  // namespace Jet
