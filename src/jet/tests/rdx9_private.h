#pragma once

#include <windows.h>

#include <cstdio>
#include <cstring>
#include <string>

inline void* DX9Private(const char* directory, const char* symbol)
{
    const auto* base = reinterpret_cast<const unsigned char*>(GetModuleHandleA("RenderDirectX9_7c.dll"));
    if (!base) return nullptr;
    const auto* header = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
    FILE* map = std::fopen((std::string(directory) + "\\RenderDirectX9_7c.map").c_str(), "r");
    if (!map) return nullptr;
    char line[1024];
    unsigned long stamp = 0, address = 0;
    while (std::fgets(line, sizeof(line), map)) {
        if (std::sscanf(line, " Timestamp is %lx", &stamp) == 1) continue;
        if (!std::strstr(line, symbol)) continue;
        if (std::sscanf(line, " %*x:%*x %*s %lx", &address) == 1) break;
    }
    std::fclose(map);
    const auto offset = address - header->OptionalHeader.ImageBase;
    if (!stamp || stamp != header->FileHeader.TimeDateStamp || offset >= header->OptionalHeader.SizeOfImage) return nullptr;
    return const_cast<unsigned char*>(base) + offset;
}

inline bool InitializeLocalDX9Formats(const char* directory, void* display)
{
    using Initialize = void(__cdecl*)(void*, const void*);
    auto initialize = reinterpret_cast<Initialize>(DX9Private(directory, "?DX9InitializeFormats@Jet@@"));
    if (!initialize) return false;
    initialize(display, nullptr);
    return true;
}
