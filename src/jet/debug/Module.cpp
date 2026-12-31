// Both debug DLLs intern one name on process attach and release it during CRT teardown.
#include <jet/KernelStandard.h>
#include <windows.h>

namespace {
Jet::PString nullName;

struct ModuleEvent {
    HINSTANCE instance;
    DWORD reason;
};

int __cdecl OnModuleEvent(void* arg)
{
    const DWORD reason = static_cast<ModuleEvent*>(arg)->reason;
    if (reason == DLL_PROCESS_ATTACH) nullName = Jet::PString("NULL");
    return reason <= DLL_THREAD_DETACH;
}
}  // namespace

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID)
{
    ModuleEvent event{instance, reason};
    return Jet::ExceptionHandler::Main(OnModuleEvent, &event, nullptr);
}
