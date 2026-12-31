#pragma once

#include <windows.h>
#include <jet/KernelStandard.h>
#include <jet/VCall.h>
#include <cstdio>
#include <cstdlib>

// Overlay construction reads the parent view, even for an explicitly null group.
struct UiRenderFixture {
    Jet::OS os{"ui-test", "", nullptr, nullptr};
    alignas(void*) unsigned char storage[0xe8]{};
    void* kernel;
    using Drop = void(__thiscall*)(void*);
    Drop drop;

    UiRenderFixture()
    {
        os.GetOptions()->ProcessRaw("-NullRender");
        auto render = LoadLibraryA("RenderSystem_7c.dll");
        using Make = void*(__thiscall*)(void*, void*, float);
        auto make = reinterpret_cast<Make>(GetProcAddress(render, "??0RenderKernel@Jet@@QAE@PAVSceneGraph@1@M@Z"));
        drop = reinterpret_cast<Drop>(GetProcAddress(render, "??1RenderKernel@Jet@@UAE@XZ"));
        if (!make || !drop || !(kernel = make(storage, nullptr, 0)) || !Jet::VCall<bool>(kernel, 0x14, &os, nullptr)) {
            std::fprintf(stderr, "Cannot initialize the null renderer\n");
            std::exit(1);
        }
    }
    ~UiRenderFixture() { drop(kernel); }
};
