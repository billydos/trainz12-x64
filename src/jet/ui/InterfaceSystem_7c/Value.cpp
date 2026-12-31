#include "Value.h"

#include <jet/Config.h>

namespace Jet::UI {

Value::Value() : valueType{}, referenceType(0), reference(nullptr) {}
Value::~Value() = default;

bool __cdecl Value::Init()
{
    Base::Init();
    InitReference();
    return true;
}

void __cdecl Value::SetValueType(Type type) { valueType = type; }

void __cdecl Value::SetReference(ConfigData* data)
{
    reference = data;
    referenceType = 2;
}

bool __cdecl Value::IsReference() const { return referenceType != 0; }
bool __cdecl Value::IsConfigReference() const { return referenceType == 2; }
bool __cdecl Value::IsPropertyReference() const { return referenceType == 3; }

bool __cdecl Value::GetValueBool() const
{
    // The boolean tests for a present config node, not a nonzero payload.
    return IsConfigReference() && reference != &ConfigData::unknownItem;
}

int __cdecl Value::GetValueInt() const { return IsConfigReference() ? static_cast<int>(*reference) : 0; }
float __cdecl Value::GetValueFloat() const { return IsConfigReference() ? static_cast<float>(*reference) : 0.0f; }

const PString __cdecl Value::GetValueString() const
{
    PString result;
    if (IsConfigReference()) *reference >> result;
    return result;
}

const PString* __cdecl Value::GetValuePtr() const { return nullptr; }

// Only the string setter writes through a reference; the other hooks share the retail return at 0x8c00.
void __cdecl Value::InitReference() {}
void __cdecl Value::SetValueBool(bool) {}
void __cdecl Value::SetValueInt(int) {}
void __cdecl Value::SetValueFloat(float) {}

void __cdecl Value::SetValueString(const PString& value)
{
    if (IsConfigReference()) *reference << value;
}

PString __cdecl Value::GetValue() const { return GetValueString(); }
void __cdecl Value::SetValue(const PString& value) { SetValueString(value); }
void __cdecl Value::SetValue(const char* value) { SetValueString(PString(value)); }
void __cdecl Value::SetValue(bool value) { SetValueBool(value); }
void __cdecl Value::SetValue(int value) { SetValueInt(value); }
void __cdecl Value::SetValue(float value) { SetValueFloat(value); }
void __cdecl Value::AssignValue(const Value* other) { SetValueString(other->GetValueString()); }

}  // namespace Jet::UI
