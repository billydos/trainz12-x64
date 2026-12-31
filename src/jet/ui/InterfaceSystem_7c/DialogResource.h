#pragma once

#include <jet/Config.h>
#include <jet/Resource.h>

namespace Jet::UI {

class Dialog;

class DialogResource : public Resource {
public:
    DialogResource(const PString& name, const ResourceDatabase* owner);
    DialogResource(const DialogResource&);
    DialogResource& operator=(const DialogResource&);
    ~DialogResource() override;

    Dialog* __cdecl Create(bool forceDialog);
    float __cdecl GetVersion() const;
    unsigned long __cdecl GetCRC() const;

protected:
    Result __cdecl LoadTxt(const char* name) override;
    unsigned int __cdecl CalculateSize() const override;
    unsigned int __cdecl CalculateDataSize() const override;

private:
    float version;      // +0x5c
    ConfigData config;  // +0x60
};
JET_LAYOUT32(sizeof(DialogResource) == 0x70);

class DialogInstance : public ResourceInstance {
public:
    DialogInstance();
    DialogInstance(const DialogInstance&);
    DialogInstance& operator=(const DialogInstance&);
    ~DialogInstance();

    Dialog* Create(bool forceDialog);
    float GetVersion() const;
    unsigned long GetCRC() const;
    const PString& GetName() const;
};
JET_LAYOUT32(sizeof(DialogInstance) == 0xc);

}  // namespace Jet::UI
