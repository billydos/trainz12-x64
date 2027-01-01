// Win32 61388: file -> KernelStandard ConfigParser -> InputSystem EmuDevice, without Init or a driver.
#include <jet/InputSystem.h>
#include <windows.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>

using namespace Jet;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "bind:%d: %s\n", __LINE__, #x); std::exit(2); } } while (0)

static void exercise(bool full)
{
    const char* path = "jfp-bind.cfg";
    FILE* file;
    CHECK(!fopen_s(&file, path, "wbx"));
    CHECK(std::fputs("version 1.00\r\nJoystickEmulator\r\n{\r\n"
                     " BC_1 = \"KC_Q +ctrl\";\r\n"
                     " AC_X = \"KC_W\", \"inc\", \"0x120\"; AC_X = \"KC_E dec +shift\";\r\n"
                     " AC_Y = \"KC_R dec 375\";\r\n"
                     " PC_2 = \"KC_Y NE +alt\"; PC_1 = \"KC_U 35999\"; PC_1 = \"KC_I 36000\";\r\n", file) >= 0);
    if (full) CHECK(std::fputs(" AC_Y = \"KC_T inc\";\r\n", file) >= 0);
    CHECK(std::fputs("}\r\n", file) >= 0 && !std::fclose(file));

    const auto module = GetModuleHandleA("InputSystem_7c.dll");
    auto ctor = reinterpret_cast<EmuDevice*(__thiscall*)(void*)>(GetProcAddress(module, "??0EmuDevice@Jet@@AAE@XZ"));
    auto done = reinterpret_cast<void(__cdecl*)(EmuDevice*)>(GetProcAddress(module, "?Done@EmuDevice@Jet@@EAAXXZ"));
    CHECK(ctor && done);
    alignas(EmuDevice) unsigned char storage[sizeof(EmuDevice)]{};
    auto* device = ctor(storage);
    const_cast<InputData&>(device->GetState()).type = DEVICE_JOYSTICK;
    const bool loaded = device->Load(path, nullptr);
    CHECK(!std::remove(path));
    CHECK(loaded == full && device->IsValid() && !device->GetHandle());

    // Retail Bind (21fa) overwrites the target byte; direction keeps only its low eleven bits.
    const unsigned words[] = {0x20011, 0x280012, 0x90013, 0x80014, 0x280015,
                              (4500u << 21) | 0x140016, (35999u << 21) | 0x100017};
    const auto& head = *reinterpret_cast<const unsigned* const*>(storage + 0x254);
    const auto* axes = reinterpret_cast<const int*>(storage + 0x260);
    CHECK(head && head[0] == reinterpret_cast<unsigned>(head) && head[2] == (full ? 7u : 6u));
    CHECK(!std::memcmp(head + 3, words, 4 * sizeof(unsigned)));
    CHECK(!std::memcmp(head + 7, words + (full ? 4 : 5), (full ? 3 : 2) * sizeof(unsigned)));
    CHECK(axes[3] == 288 && axes[8] == 375);
    InputDeviceCaps caps;
    device->GetCaps(caps);
    CHECK(caps.type == DEVICE_JOYSTICK && caps.buttonMask == 1 && caps.axisMask == 1 && caps.unknown34 == 1);
    std::printf("loaded=%d bindings=%u speed=%d,%d pov=%08x,%08x\n", loaded, head[2], axes[3], axes[8],
                head[head[2] + 1], head[head[2] + 2]);
    done(device);
    CHECK(!head && !axes[3] && !axes[8] && !device->GetState().type && !device->IsValid());
    device->~EmuDevice();
}

int main()
{
    exercise(false); // Missing Y increment: Load returns false but retains the other bindings.
    exercise(true);
    std::puts("complete");
}
