#include "Border.h"

namespace Jet::UI {

Border::Border() = default;
Border::Border(const char* value) : name(value) {}
Border::Border(const Border&) = default;
Border::~Border() = default;
Border& Border::operator=(const Border&) = default;

Border& __cdecl Border::operator=(const PString& value)
{
    name = value;
    return *this;
}

int __cdecl Border::operator==(const Border& other) const { return instance == other.instance; }
int __cdecl Border::operator!=(const Border& other) const { return instance != other.instance; }
__cdecl Border::operator bool() const { return static_cast<bool>(instance); }
__cdecl Border::operator PString&() { return name; }
__cdecl Border::operator const PString&() const { return name; }

void Border::Resolve(const ResourceDatabase* db, const PString& value, int flags)
{
    if (instance && instance->operator==(value)) return;
    instance.Adopt(value.Length() ? static_cast<const BorderResource*>(db->Get(value, flags)) : nullptr);
}

void __cdecl Border::Init(const ResourceDatabase* db) { Resolve(db, name, 0); }

void __cdecl Border::Init(const ResourceDatabase* db, const PString& value)
{
    name = value;
    Init(db);
}

void __cdecl Border::Init(const ResourceDatabase* db, const PString& value, bool cache)
{
    name = value;
    Resolve(db, name, !cache);
}

// A default replaces only the resource, leaving the requested name intact.
void __cdecl Border::InitDefault(const ResourceDatabase* db, const PString& value) { Resolve(db, value, 1); }
void __cdecl Border::InitDefault(const Border& other) { instance = other.instance; }

void __cdecl Border::Render(Bitmap& dest, const Rect& area, const Rect& clip) const
{
    if (!instance || instance->Lock().code) return;
    instance->Render(nullptr, dest, area, clip);
    instance->Unlock();
}

}  // namespace Jet::UI
