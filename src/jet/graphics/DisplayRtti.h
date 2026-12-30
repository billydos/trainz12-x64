#pragma once

#include <typeinfo>

namespace Jet::DisplayRtti {

// Win32 MSVC reads the complete-object locator at vfptr[-1], including on secondary bases.
struct Hierarchy;
struct Base {
    const std::type_info* type;
    unsigned descendants;
    int offset, vbptr, vbindex;
    unsigned flags;
    const Hierarchy* hierarchy;
};
struct Hierarchy {
    unsigned signature, flags, count;
    const Base* const* bases;
};
struct Locator {
    unsigned signature, offset, vtordisp;
    const std::type_info* type;
    const Hierarchy* hierarchy;
};

template<unsigned N>
struct Table {
    const Locator* locator;
    void* slots[N];
};
static_assert(sizeof(Locator) == 20 && sizeof(Table<1>) == 8);

}
