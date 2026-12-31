#pragma once

#include "Base.h"

namespace Jet::UI {

class Value : public Base {
public:
    enum Type : int;

    Value();
    __declspec(dllexport) ~Value() override;
    bool __cdecl Init() override;

    virtual bool __cdecl GetValueBool() const;
    virtual int __cdecl GetValueInt() const;
    virtual float __cdecl GetValueFloat() const;
    virtual const PString __cdecl GetValueString() const;
    virtual const PString* __cdecl GetValuePtr() const;
    virtual void __cdecl SetValueBool(bool);
    virtual void __cdecl SetValueInt(int);
    virtual void __cdecl SetValueFloat(float);
    virtual void __cdecl SetValueString(const PString&);
    virtual void __cdecl InitReference();

    PString __cdecl GetValue() const;
    void __cdecl SetValue(const PString&);
    void __cdecl SetValue(const char*);
    void __cdecl SetValue(bool);
    void __cdecl SetValue(int);
    void __cdecl SetValue(float);
    void __cdecl SetReference(ConfigData*);
    bool __cdecl IsReference() const;
    bool __cdecl IsConfigReference() const;
    bool __cdecl IsPropertyReference() const;

protected:
    void __cdecl AssignValue(const Value*);
    void __cdecl SetValueType(Type);

    Type valueType;              // +0xb8
    int referenceType;           // +0xbc
    PString referenceName;       // +0xc0
    ConfigData* reference;       // +0xc4
};
JET_LAYOUT32(sizeof(Value) == 0xd4);

}  // namespace Jet::UI
