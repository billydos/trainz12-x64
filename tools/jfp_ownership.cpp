// Win32 61388: one normal-name Jet cohort per process. See notes/jfp/Ownership.md.
#include <jet/InputSystem.h>

#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

using namespace Jet;
static_assert(sizeof(void*) == 4);

struct Lookup : PluginBase {
    using PluginBase::LookupPluginType;
};

static void check(const char* event, int value, int expected)
{
    std::printf("%s\t%d\t%d\n", event, value, expected);
    if (value != expected) std::exit(1);
}

// Read words not exposed by the public ABI, only while the owner is live.
template <class T>
static T field(const void* object, unsigned offset)
{
    T value;
    std::memcpy(&value, static_cast<const char*>(object) + offset, sizeof value);
    return value;
}

static unsigned rva(HMODULE owner, const void* address)
{
    HMODULE actual;
    if (!owner || !GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                     static_cast<const char*>(address), &actual) || owner != actual)
        std::exit(2);
    return reinterpret_cast<uintptr_t>(address) - reinterpret_cast<uintptr_t>(owner);
}

static void table(const char* role, const void* object, const char* module, unsigned slot)
{
    const auto owner = GetModuleHandleA(module);
    const auto vt = field<const void*>(object, 0);
    std::fprintf(stderr, "%s\t%s\t%x\t%u\t%x\n", role, module, rva(owner, vt), slot,
                 rva(owner, field<const void*>(vt, 4 * slot)));
}

// No reads through stale pointers: ask Jet for a fresh block in the same size class.
static void reuse(const char* event, uintptr_t address, unsigned size)
{
    void* block = Alloc::New(size);
    check(event, reinterpret_cast<uintptr_t>(block) == address, 1);
    Alloc::Delete(block);
}

int main()
{
    if (!SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_APPLICATION_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32)) return 2;
    std::puts("event\tobserved\texpected");
    std::fputs("role\tmodule\ttable_rva\tslot\ttarget_rva\n", stderr);
    const char* input = "InputSystem_7c.dll";
    const char* dx = "InputDirectX_7c.dll";

    // Complete-object constructor control. The factory below instead builds InputDriver as a base.
    auto* base = new InputDriver;
    const auto baseAddress = reinterpret_cast<uintptr_t>(base);
    const ReferenceCount* baseRef = base;
    check("base.rc_offset", reinterpret_cast<uintptr_t>(baseRef) - baseAddress, 0x10);
    check("base.vtordisp", field<int>(base, 0x0c), 0);
    check("base.refs", baseRef->GetReferenceCount(), 1);
    table("base.DeleteThis", baseRef, input, 0);
    table("base.delete", baseRef, input, 1);
    check("base.last_release", baseRef->ReleaseReference(), 1);
    reuse("base.reused", baseAddress, sizeof(InputDriver));

    const UId id("D2488477-E537-4542-9ED2-554C93E28F3C");
    PluginType* type = nullptr;
    check("lookup", Lookup::LookupPluginType(&type, id).code, 0);
    check("factory.present", type != nullptr, 1);
    table("factory.create", type, dx, 3);
    // Keep the lookup reference so deleting the driver cannot also retire its factory.
    const auto library = field<const void*>(type, 0x18);
    check("library.present", library != nullptr, 1);
    check("library.lookup", field<int>(library, 8), 1);
    auto* driver = static_cast<PluginFactoryBase<InputDriver>*>(type)->CreateInstance();
    check("driver.present", driver != nullptr, 1);
    const auto driverAddress = reinterpret_cast<uintptr_t>(driver);
    const ReferenceCount* driverRef = driver;
    check("driver.rc_offset", reinterpret_cast<uintptr_t>(driverRef) - driverAddress, 0x18);
    check("driver.vtordisp", field<int>(driver, 0x14), 0);
    check("driver.factory", field<PluginType*>(driver, 8) == type, 1);
    check("driver.id", driver->GetID() == id, 1);
    check("driver.refs", driverRef->GetReferenceCount(), 1);
    check("library.assigned", field<int>(library, 8), 2);
    table("driver.Init", driver, dx, 0);
    table("driver.DeleteThis", driverRef, dx, 0);
    table("driver.delete", driverRef, dx, 1);

    auto* device = new InputDevice(driver);
    const auto deviceAddress = reinterpret_cast<uintptr_t>(device);
    const ReferenceCount* deviceRef = device;
    check("device.rc_offset", reinterpret_cast<uintptr_t>(deviceRef) - deviceAddress, 0x0c);
    check("device.refs", deviceRef->GetReferenceCount(), 1);
    check("device.driver", field<InputDriver*>(device, 0x22c) == driver, 1);
    check("driver.retained", driverRef->GetReferenceCount(), 2);
    table("device.DeleteThis", deviceRef, input, 0);
    table("device.delete", deviceRef, input, 1);
    check("driver.nonfinal_release", driverRef->ReleaseReference(), 0);
    check("driver.device_only", driverRef->GetReferenceCount(), 1);
    check("device.last_release", deviceRef->ReleaseReference(), 1);
    check("library.after_device", field<int>(library, 8), 1);
    reuse("driver.reused", driverAddress, 0x20);
    reuse("device.reused", deviceAddress, sizeof(InputDevice));
    type->ReleaseReference();
}
