#pragma once

#include <windows.h>
#include <cstdint>
#include <cstring>

inline unsigned LocalVtableLength(HMODULE module, void* const* table)
{
    const uintptr_t base = reinterpret_cast<uintptr_t>(module);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    const auto* section = IMAGE_FIRST_SECTION(nt);
    for (unsigned index = 0; index < nt->FileHeader.NumberOfSections; ++index, ++section) {
        if (std::memcmp(section->Name, ".text", 5) != 0) continue;
        const uintptr_t start = base + section->VirtualAddress;
        unsigned count = 0;
        while (count < 256 && reinterpret_cast<uintptr_t>(table[count]) - start < section->Misc.VirtualSize)
            ++count;
        return count;
    }
    return 0;
}
