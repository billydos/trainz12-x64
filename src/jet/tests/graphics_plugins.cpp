// Run next to plugins.ini and either the retail or standalone Win32 DLLs.
#include <jet/Plugin.h>
#include <jet/Render3DCoreMaterials.h>
#include <jet/VCall.h>
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <typeinfo>
#include <cstdlib>
#include <initializer_list>

namespace {
using namespace Jet;
struct Registry : PluginBase { using PluginBase::LookupPluginType; };

void Require(bool ok, const char* message)
{
    if (!ok) {
        std::fprintf(stderr, "FAIL: %s\n", message);
        std::exit(1);
    }
}

PluginType* Find(const char* group, const char* name)
{
    PluginType* factory = nullptr;
    auto result = Registry::LookupPluginType(&factory, UId(group), PString(name));
    Require(!result.code && factory && factory->GetName() == PString(name), name);
    return factory;
}

// Retail uses FF 25 import thunks for its inherited methods. The local factory copies the slots.
const void* Resolve(const void* ptr)
{
    const auto* code = static_cast<const unsigned char*>(ptr);
    if (code[0] != 0xff || code[1] != 0x25) return code;
    const void* const* imported;
    std::memcpy(&imported, code + 2, sizeof(imported));
    return *imported;
}

void CheckDX9()
{
    auto* factory = Find("FA4A2250-6BCC-4642-ADE6-FCDA23A80123", "DirectX9");
    auto* display = VCall<unsigned char*>(factory, 12);
    Require(display && !std::strcmp(VCall<const char*>(display, 24), "DirectX9"), "display name");
    auto* plugin = reinterpret_cast<PluginInstance*>(display + 4);
    auto* counted = static_cast<ReferenceCount*>(plugin);
    Require(!std::strcmp(typeid(*counted).raw_name(), ".?AVDisplayDirectX9@Jet@@") &&
            dynamic_cast<void*>(counted) == display && dynamic_cast<PluginInstance*>(counted) == plugin,
            "display RTTI through virtual ReferenceCount");
    Require(plugin->GetID() == factory->GetId(), "factory back pointer");
    Require(VCall<void*>(display, 0x150) == display + 0x1be8, "resident descriptor");
    Require(VCall<float>(display, 0x28) == 1.0f, "initial anisotropy");
    auto** slots = *reinterpret_cast<void***>(display);
    auto** base = reinterpret_cast<void**>(GetProcAddress(GetModuleHandleA("RenderSystem_7c.dll"),
                                                         "??_7Display@Jet@@6B01@@"));
    Require(base != nullptr, "base display slots");
    bool inherited[155]{};
    for (unsigned i : {12, 19, 27, 36, 39, 42, 43, 44, 45, 47, 48, 49, 51, 65, 66, 67, 68,
                       70, 78, 80, 87, 89, 90, 92, 93, 94, 136, 145, 146}) inherited[i] = true;
    for (unsigned i = 0; i < 155; ++i) {
        Require(slots[i] != nullptr, "display virtual slot");
        const void* target = Resolve(slots[i]);
        if (inherited[i]) {
            Require(target == Resolve(base[i]), "wrong inherited method");
        } else {
            HMODULE owner = nullptr;
            Require(GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                       static_cast<LPCSTR>(target), &owner) &&
                    owner == GetModuleHandleA("RenderDirectX9_7c.dll"), "missing backend override");
        }
    }
    factory->ReleaseReference();
    counted->ReleaseReference();
}

void CheckGL(bool xterm)
{
    auto* factory = Find("6174F22A-5087-4ec6-B82F-1C98A354777A", xterm ? "XTermOpenGL" : "StdOpenGL");
    auto* display = VCall<unsigned char*>(factory, 12);
    Require(display && !std::strcmp(VCall<const char*>(display, 24), "OpenGL"), "GL display name");
    auto* plugin = reinterpret_cast<PluginInstance*>(display + 4);
    auto* counted = static_cast<ReferenceCount*>(plugin);
    Require(reinterpret_cast<unsigned char*>(counted) == display + (xterm ? 0xfa4 : 0xfa0) &&
            !std::strcmp(typeid(*counted).raw_name(), xterm ? ".?AVDisplayOpenGLXTerm@Jet@@" : ".?AVDisplayOpenGL@Jet@@") &&
            dynamic_cast<void*>(counted) == display && dynamic_cast<PluginInstance*>(counted) == plugin &&
            plugin->GetID() == factory->GetId(), "GL display RTTI and factory");
    Require(VCall<bool>(display, 4, nullptr) != xterm && VCall<void*>(display, 0x150) == display + 0xf78,
            "GL Win32 probe and descriptor");
    if (xterm) Require(!VCall<void*>(display, 0x274, nullptr, nullptr), "XTerm should not open WGL");
    auto** slots = *reinterpret_cast<void***>(display);
    auto** base = reinterpret_cast<void**>(GetProcAddress(GetModuleHandleA("RenderSystem_7c.dll"),
                                                         "??_7Display@Jet@@6B01@@"));
    Require(base != nullptr, "GL base slots");
    bool inherited[161]{};
    for (unsigned i : {12, 19, 27, 36, 39, 42, 43, 47, 48, 49, 51, 56, 65, 66, 67, 68,
                       70, 78, 80, 87, 89, 90, 91, 92, 93, 94, 136, 145}) inherited[i] = true;
    for (unsigned i = 0; i < 161; ++i) {
        Require(slots[i] != nullptr, "GL null virtual slot");
        const void* target = Resolve(slots[i]);
        HMODULE owner = nullptr;
        const bool ok = inherited[i] ? target == Resolve(base[i]) :
            GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                               static_cast<LPCSTR>(target), &owner) && owner == GetModuleHandleA("RenderOpenGL_7c.dll");
        if (!ok) std::fprintf(stderr, "GL %s slot +%x\n", xterm ? "XTerm" : "Std", i * 4);
        Require(ok, "GL wrong display method");
    }
    factory->ReleaseReference();
    Require(counted->ReleaseReference(), "GL display release");
}
}

int main()
{
    PluginCollection keep(UId(0));
    CheckDX9();
    CheckGL(false);
    CheckGL(true);
    for (auto name : {"kin", "kintxt", "avi-tex", "mpg-tex", "mov-tex", "movie.txt"}) {
        auto* factory = Find("4C414E80-BBDA-11d4-9AD7-0001025364B8", name);
        Require(VCall<unsigned>(factory, 16) == (name[0] == 'k' ? 0x64 : 0x94), "resource size");
        factory->ReleaseReference();
    }
    auto* haze = Find("C58F5BDE-D667-43f9-8ACE-86BF5B3EEA08", "haze");
    Require(haze->GetId() == UId("F1ACDB98-FDF1-459b-BBD4-B4BD2FD43486"), "haze factory id");
    auto* material = static_cast<MaterialPlugin*>(haze)->CreateInstance(nullptr, nullptr);
    Require(material && material->GetID() == haze->GetId() && material->GetType() == PString("haze"),
            "registered haze material type and back pointer");
    material->ReleaseReference();
    haze->ReleaseReference();
    for (auto name : {"RenderDirectX9_7c_orig.dll", "RenderOpenGL_7c_orig.dll",
                      "Render3DFoundation_7c_orig.dll", "Render3DExtension_7c_orig.dll"})
        Require(!GetModuleHandleA(name), name);
    std::puts("DirectX9 (155 slots), Std/XTerm OpenGL (2 x 161 slots), 6 resource factories and haze: OK");
}
