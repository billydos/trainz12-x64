// Win32: compare both InterfaceSystem DLLs on a real mounted database, without a region registry.
#include "LocalVtable.h"
#include <jet/Config.h>
#include <jet/Resource.h>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace {
using namespace Jet;
static_assert(sizeof(void*) == 4);

void Check(bool ok, const char* message)
{
    if (!ok) {
        std::fprintf(stderr, "DialogResource: %s\n", message);
        std::exit(1);
    }
}

template<class F> F Proc(HMODULE module, const char* name)
{
    auto proc = GetProcAddress(module, name);
    Check(proc != nullptr, name);
    return reinterpret_cast<F>(proc);
}

// Supply the resource constructed by the DLL under test, not the process-wide plugin factory.
struct Database : ResourceDatabase {
    explicit Database(const PString& drive) : ResourceDatabase(drive, PString(".")) {}
    const Resource* entry = nullptr;
    const Resource* __cdecl Get(const PString& name, int) const override
    {
        if (entry->GetName() != name) return nullptr;
        entry->AddReference();
        return entry;
    }
};

unsigned long Run(HMODULE module, HMODULE kernel, Database& db)
{
    auto construct = Proc<Resource*(__thiscall*)(void*, const PString&, const ResourceDatabase*)>(
        module, "??0DialogResource@UI@Jet@@QAE@ABVPString@2@PBVResourceDatabase@2@@Z");
    auto version = Proc<float(__cdecl*)(const Resource*)>(module, "?GetVersion@DialogResource@UI@Jet@@QBAMXZ");
    auto crc = Proc<unsigned long(__cdecl*)(const Resource*)>(module, "?GetCRC@DialogResource@UI@Jet@@QBAKXZ");
    auto create = Proc<void*(__cdecl*)(Resource*, bool)>(module, "?Create@DialogResource@UI@Jet@@QAAPAVDialog@23@_N@Z");
    auto table = Proc<void**>(module, "??_7DialogResource@UI@Jet@@6B@");
    auto destroy = reinterpret_cast<void*(__thiscall*)(Resource*, unsigned)>(table[8]);
    auto load = reinterpret_cast<Resource::Result*(__cdecl*)(Resource*, Resource::Result*, const char*)>(table[11]);
    const PString key("sample.dialog"), label("dialog fixture");
    const int keyRefs = key.node->refs, labelRefs = label.node->refs;
    Resource* source = construct(Alloc::New(0x70), key, &db);
    Check(*reinterpret_cast<void***>(source) == table && VtableOwner(table, module), "local resource vtable");
    Check(source->GetSize() == 0x70 && !source->GetDataSize(), "virtual resource sizes");
    const auto empty = ConfigData().Crc();
    Check(version(source) == 0 && crc(source) == empty && !create(source, false), "empty dialog resource");

    auto init = Proc<ResourceInstance*(__thiscall*)(void*)>(module, "??0DialogInstance@UI@Jet@@QAE@XZ");
    auto copy = Proc<ResourceInstance*(__thiscall*)(void*, const ResourceInstance&)>(module, "??0DialogInstance@UI@Jet@@QAE@ABV012@@Z");
    auto assign = Proc<ResourceInstance*(__thiscall*)(ResourceInstance*, const ResourceInstance&)>(
        module, "??4DialogInstance@UI@Jet@@QAEAAV012@ABV012@@Z");
    auto release = Proc<void(__thiscall*)(ResourceInstance*)>(module, "??1DialogInstance@UI@Jet@@QAE@XZ");
    auto getVersion = Proc<float(__thiscall*)(const ResourceInstance*)>(module, "?GetVersion@DialogInstance@UI@Jet@@QBEMXZ");
    auto getCRC = Proc<unsigned long(__thiscall*)(const ResourceInstance*)>(module, "?GetCRC@DialogInstance@UI@Jet@@QBEKXZ");
    auto getName = Proc<const PString&(__thiscall*)(const ResourceInstance*)>(module, "?GetName@DialogInstance@UI@Jet@@QBEABVPString@3@XZ");
    auto make = Proc<void*(__thiscall*)(ResourceInstance*, bool)>(module, "?Create@DialogInstance@UI@Jet@@QAEPAVDialog@23@_N@Z");
    alignas(4) unsigned char storage[3][0xc]{};
    auto* handle = init(storage[0]);
    Check(!getVersion(handle) && !getCRC(handle) && !make(handle, true), "empty handle");

    db.entry = source;
    Proc<void(__cdecl*)(const Resource*, bool)>(kernel, "?SetTxt@Resource@Jet@@ABAX_N@Z")(source, true);
    handle->Init(&db, key);
    Check(&getName(handle) == &source->GetName() && getName(handle) == key, "borrowed resource name");
    Check(!make(handle, false) && !source->IsAvailable(), "Create must not load a resource");
    Check(getVersion(handle) == 1.25f && source->IsAvailable() && !source->IsLocked(), "lazy text load and unlock");
    Check(!handle->Lock().code && source->IsLocked(), "lock loaded resource");
    const auto checksum = getCRC(handle);
    Check(!source->IsLocked() && checksum == crc(source) && checksum != empty, "CRC consumes an existing lock");
    const auto& node = *reinterpret_cast<const ConfigData*>(reinterpret_cast<const char*>(source) + 0x60);
    Point point{};
    node(PString("Position")) >> point;
    Check(node.GetName() == PString("Node") && node(PString("Label")).GetPStringData() == label &&
          point.x == 17 && point.y == -4 && node.Crc() == checksum, "first Node subtree and typed children");
    Check(!create(source, true) && !make(handle, false), "node without a region class");

    auto* second = copy(storage[1], *handle);
    auto* third = init(storage[2]);
    Check(assign(third, *second) == third && source->GetReferenceCount() == 3, "copied instance references");
    release(handle);
    release(second);
    Check(getCRC(third) == checksum && source->GetReferenceCount() == 1, "last handle owns the resource");
    release(third);
    Check(!source->GetReferenceCount() && !source->IsLocked(), "balanced lifetime");
    db.entry = nullptr;

    auto duplicate = Proc<Resource*(__thiscall*)(void*, const Resource&)>(module, "??0DialogResource@UI@Jet@@QAE@ABV012@@Z");
    auto replace = Proc<Resource*(__thiscall*)(Resource*, const Resource&)>(module, "??4DialogResource@UI@Jet@@QAEAAV012@ABV012@@Z");
    auto* clone = duplicate(Alloc::New(0x70), *source);
    auto* assigned = construct(Alloc::New(0x70), PString("other"), &db);
    Check(replace(assigned, *clone) == assigned && assigned->GetName() == key, "resource assignment");
    Resource::Result result;
    Check(load(source, &result, "missing.txt")->code == 1 && crc(source) == checksum && version(source) == 1.25f,
          "failed load preserves the previous tree");
    Check(load(source, &result, "other.txt")->code == 0 && version(source) == 2.5f && crc(source) == empty,
          "valid file without Node replaces the tree");
    destroy(source, 1);
    Check(crc(clone) == checksum && version(clone) == 1.25f, "resource copy owns its tree");
    Proc<void(__thiscall*)(Resource*)>(module, "??1DialogResource@UI@Jet@@UAE@XZ")(clone);
    Alloc::Delete(clone);
    Check(crc(assigned) == checksum && version(assigned) == 1.25f, "assignment owns its tree");
    destroy(assigned, 1);
    Check(key.node->refs == keyRefs && label.node->refs == labelRefs, "released names and config strings");
    return checksum;
}
} // namespace

int main()
{
    HMODULE kernel = GetModuleHandleA("KernelResource_7c.dll");
    HMODULE retail = LoadLibraryA(".\\InterfaceSystem_7c_orig.dll");
    HMODULE local = LoadLibraryA(".\\InterfaceSystem_7c.dll");
    Check(kernel && retail && local && retail != local, "load both modules");
    const std::string dir = "uidlg" + std::to_string(GetCurrentProcessId());
    Check(CreateDirectoryA(dir.c_str(), nullptr) != 0, "new fixture directory");
    auto write = [&](const char* name, const char* text) {
        FILE* file = std::fopen((dir + '/' + name).c_str(), "wb");
        Check(file && std::fputs(text, file) >= 0 && !std::fclose(file), name);
    };
    write("sample.dialog.txt", "version 1.25\r\nOther = 42;\r\nNode { Label = \"dialog fixture\"; Position = 17,-4; }\r\n"
                               "Node { Label = \"ignored\"; }\r\n");
    write("other.txt", "version 2.50\r\nOther = 9;\r\n");
    {
        Jet::ResourceSystem system;
        using Init = void(__cdecl*)(Jet::ResourceSystem*);
        Proc<Init>(kernel, "?InitRS@Resource@Jet@@CAXPAVResourceSystem@2@@Z")(&system);
        Proc<Init>(kernel, "?InitRS@ResourceDatabase@Jet@@CAXPAVResourceSystem@2@@Z")(&system);
        Database db(Jet::PString(dir.c_str()));
        const auto expected = Run(retail, kernel, db);
        Check(Run(local, kernel, db) == expected, "retail CRC mismatch");
        std::printf("DialogResource and DialogInstance: CRC %08lx\n", expected);
    }
    for (const char* name : {"sample.dialog.txt", "other.txt"})
        Check(DeleteFileA((dir + '/' + name).c_str()) != 0, name);
    Check(RemoveDirectoryA(dir.c_str()) != 0, "remove fixture directory");
    FreeLibrary(local);
    FreeLibrary(retail);
}
