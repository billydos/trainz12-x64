#pragma once

#include "../InterfaceResources_7c/Border.h"
#include "ResourceReference.h"

namespace Jet::UI {

class Border {
public:
    Border();
    Border(const char* name);
    Border(const Border& other);
    ~Border();
    Border& operator=(const Border& other);
    Border& __cdecl operator=(const PString& value);
    int __cdecl operator==(const Border& other) const;
    int __cdecl operator!=(const Border& other) const;
    __cdecl operator bool() const;
    __cdecl operator PString&();
    __cdecl operator const PString&() const;

    void __cdecl Init(const ResourceDatabase* db);
    void __cdecl Init(const ResourceDatabase* db, const PString& value);
    void __cdecl Init(const ResourceDatabase* db, const PString& value, bool cache);
    void __cdecl InitDefault(const ResourceDatabase* db, const PString& value);
    void __cdecl InitDefault(const Border& other);
    void __cdecl Render(Bitmap& dest, const Rect& area, const Rect& clip) const;

private:
    void Resolve(const ResourceDatabase* db, const PString& value, int flags);

    ResourceReference<const BorderResource> instance;
    PString name;
};
JET_LAYOUT32(sizeof(Border) == 0x08);

}  // namespace Jet::UI
