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

inline bool VtableOwner(const void* ptr, HMODULE module)
{
    HMODULE owner = nullptr;
    return GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                              static_cast<LPCSTR>(ptr), &owner) && owner == module;
}

// Several exports can share one retail address. Private deleting destructors have no export at all.
enum class SlotExport { Match, Different, Private };

inline SlotExport MatchSlotExport(HMODULE ours, const void* local, HMODULE orig, const void* retail)
{
    const auto* base = reinterpret_cast<const unsigned char*>(orig);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    const auto* dir = reinterpret_cast<const IMAGE_EXPORT_DIRECTORY*>(
        base + nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT].VirtualAddress);
    const auto* addresses = reinterpret_cast<const DWORD*>(base + dir->AddressOfFunctions);
    const auto* names = reinterpret_cast<const DWORD*>(base + dir->AddressOfNames);
    const auto* ordinals = reinterpret_cast<const WORD*>(base + dir->AddressOfNameOrdinals);
    auto result = SlotExport::Private;
    for (unsigned i = 0; i < dir->NumberOfNames; ++i) {
        if (base + addresses[ordinals[i]] != retail) continue;
        result = SlotExport::Different;
        if (reinterpret_cast<void*>(GetProcAddress(ours, reinterpret_cast<const char*>(base + names[i]))) == local)
            return SlotExport::Match;
    }
    return result;
}
