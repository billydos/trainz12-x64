// KernelStandard_7c, Win32 61388: Main's SEH filter (1e920) and ProcessException's reporter (1ee20).
#include <jet/Config.h>
#include <jet/KernelStandard.h>

#include <windows.h>
#include <dbghelp.h>
#include <intrin.h>

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <cwchar>

namespace Jet::CrashReport {
namespace {

constexpr DWORD pathSize = MAX_PATH * 2;
constexpr char logName[] = "ERRORLOG.TXT";

// Keep the report off the faulting stack. Main is one-shot; ProcessException serializes its own writer.
struct ReportFile {
    char path[pathSize + sizeof logName];
    DWORD directory;
    HANDLE file;
    DWORD used;
    char text[0x1c00 + 0x1010];  // flush threshold plus room for a full Exception description

    template<size_t N>
    HANDLE Create(const char (&name)[N])
    {
        static_assert(N <= sizeof logName);
        std::memcpy(path + directory, name, N);
        return CreateFileA(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL | FILE_FLAG_WRITE_THROUGH, nullptr);
    }

    bool Open()
    {
        used = 0;
        directory = GetTempPathA(pathSize, path);
        if (!directory || directory >= pathSize || (file = Create(logName)) == INVALID_HANDLE_VALUE) {
            OutputDebugStringA("Error creating exception report\r\n");
            return false;
        }
        return true;
    }

    void Flush()
    {
        DWORD written;
        for (DWORD pos = 0; pos < used; pos += written) {
            if (!WriteFile(file, text + pos, used - pos, &written, nullptr) || !written) break;
        }
        used = 0;
    }

    void Print(const char* format, ...)
    {
        if (used > 0x1c00) Flush();
        const DWORD room = sizeof text - used;
        va_list args;
        va_start(args, format);
        const int n = std::vsnprintf(text + used, room, format, args);
        va_end(args);
        if (n > 0) used += static_cast<DWORD>(n) < room ? n : room - 1;
    }

    void Close()
    {
        Flush();
        CloseHandle(file);
    }
};

// 1de00: DOS local times have two-second resolution.
void FileDate(FILETIME time, char (&date)[32])
{
    FILETIME local;
    WORD day, clock;
    date[0] = 0;
    if (FileTimeToLocalFileTime(&time, &local) && FileTimeToDosDateTime(&local, &day, &clock))
        std::snprintf(date, sizeof date, "%d/%d/%d %02d:%02d:%02d", (day >> 5) & 15, day & 31,
                      1980 + (day >> 9), clock >> 11, (clock >> 5) & 63, (clock & 31) * 2);
}

// 2a800: names stop at Server 2003. The version is the one Windows reports to the host EXE.
const char* SystemName(const OSVERSIONINFOA& os)
{
    const DWORD major = os.dwMajorVersion, minor = os.dwMinorVersion;
    const WORD build = LOWORD(os.dwBuildNumber);
    if (os.dwPlatformId == VER_PLATFORM_WIN32_WINDOWS && major == 4) {
        if (minor < 10 && build >= 950)
            return build == 950 ? "Windows 95" : build <= 1080 ? "Windows 95 SP1" : "Windows 95 OSR2";
        if (minor == 10 && build >= 1998)
            return build == 1998 ? "Windows 98" : build <= 2182 ? "Windows 98 SP1" : "Windows 98 SE";
        if (minor == 90) return "Windows ME";
    } else if (os.dwPlatformId == VER_PLATFORM_WIN32_NT) {
        if (major == 3 && minor == 51) return "Windows NT 3.51";
        if (major == 4 && minor == 0) return "Windows NT 4";
        if (major == 5 && minor == 0) return "Windows 2000";
        if (major == 5 && minor == 1) return "Windows XP";
        if (major == 5 && minor == 2) return "Windows 2003 Server";
    } else if (os.dwPlatformId == 3) {  // VER_PLATFORM_WIN32_CE is absent from the desktop SDK.
        return "Windows CE";
    }
    return "unknown Windows version";
}

void SystemDetails(ReportFile& log)
{
    FILETIME now;
    char date[32], host[pathSize], user[198];
    GetSystemTimeAsFileTime(&now);
    FileDate(now, date);
    log.Print("Error occurred at %s.\r\n", date);
    const DWORD length = GetModuleFileNameA(nullptr, host, pathSize);
    DWORD size = sizeof user;
    log.Print("%s, run by %s.\r\n", length && length < pathSize ? host : "Unknown",
              GetUserNameA(user, &size) ? user : "Unknown");

    OSVERSIONINFOA os = {};
    os.dwOSVersionInfoSize = sizeof os;
#pragma warning(suppress : 4996)  // GetVersionExA, including compatibility mode, is part of the report format.
    if (GetVersionExA(&os))
        log.Print("Operating system:  %s (%lu.%lu.%u).\r\n", SystemName(os), os.dwMajorVersion,
                  os.dwMinorVersion, LOWORD(os.dwBuildNumber));
    else
        log.Print("Operating system:  unknown Windows version ().\r\n");
    SYSTEM_INFO cpu;
    GetSystemInfo(&cpu);
    log.Print("%lu processor(s), type %lu.\r\n", cpu.dwNumberOfProcessors, cpu.dwProcessorType);

    MEMORYSTATUS m;
    m.dwLength = sizeof m;
    GlobalMemoryStatus(&m);
    // Keep the 32-bit wrap in the original's round-up, even for saturated memory fields.
    auto mb = [](DWORD bytes) { return (bytes + 0xfffff) >> 20; };
    log.Print("%lu%% memory in use.\r\n", m.dwMemoryLoad);
    log.Print("%lu MBytes physical memory.\r\n", mb(m.dwTotalPhys));
    log.Print("%lu MBytes physical memory free.\r\n", mb(m.dwAvailPhys));
    log.Print("%lu MBytes paging file.\r\n", mb(m.dwTotalPageFile));
    log.Print("%lu MBytes paging file free.\r\n", mb(m.dwAvailPageFile));
    log.Print("%lu MBytes user address space.\r\n", mb(m.dwTotalVirtual));
    log.Print("%lu MBytes user address space free.\r\n", mb(m.dwAvailVirtual));
}

const char* VersionText(void* data, const WORD* translation, const char* field)
{
    if (!translation) return "";
    char key[64];
    std::snprintf(key, sizeof key, "\\StringFileInfo\\%04x%04x\\%s", translation[0], translation[1], field);
    void* value;
    UINT length;
    return VerQueryValueA(data, key, &value, &length) && length ? static_cast<const char*>(value) : "";
}

// 32710..329d5: first translation only; fixed versions are independent of the localized strings.
void VersionDetails(ReportFile& log, const char* path)
{
    DWORD handle;
    const DWORD size = GetFileVersionInfoSizeA(path, &handle);
    // Alloc stores the number of eight-byte units in a 23-bit tag, including its four-byte header.
    constexpr DWORD maxSize = 0x7fffff * 8 - 4 - 1;
    void* data = size && size <= maxSize ? Alloc::New(size + 1) : nullptr;
    __try {
        VS_FIXEDFILEINFO fixed = {};
        const WORD* translation = nullptr;
        void* value;
        UINT length;
        if (data && GetFileVersionInfoA(path, handle, size, data) && VerQueryValueA(data, "\\", &value, &length) &&
            length >= sizeof fixed) {
            fixed = *static_cast<const VS_FIXEDFILEINFO*>(value);
            if (VerQueryValueA(data, "\\VarFileInfo\\Translation", &value, &length) && length >= 2 * sizeof(WORD))
                translation = static_cast<const WORD*>(value);
        }
        log.Print("   Company:    %.197s\r\n", VersionText(data, translation, "CompanyName"));
        log.Print("   Product:    %.197s\r\n", VersionText(data, translation, "ProductName"));
        log.Print("   FileDesc:   %.197s\r\n", VersionText(data, translation, "FileDescription"));
        log.Print("   FileVer:    %d.%d.%d.%d\r\n", HIWORD(fixed.dwFileVersionMS), LOWORD(fixed.dwFileVersionMS),
                  HIWORD(fixed.dwFileVersionLS), LOWORD(fixed.dwFileVersionLS));
        log.Print("   ProdVer:    %d.%d.%d.%d\r\n\r\n", HIWORD(fixed.dwProductVersionMS), LOWORD(fixed.dwProductVersionMS),
                  HIWORD(fixed.dwProductVersionLS), LOWORD(fixed.dwProductVersionLS));
    } __finally {
        if (data) Alloc::Delete(data);
    }
}

bool ModuleDetails(ReportFile& log, HMODULE module, int number)
{
    __try {
        char path[pathSize];
        const DWORD length = GetModuleFileNameA(module, path, pathSize);
        if (!length || length >= pathSize) return false;
        const auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(module);
        if (dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
        const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS32*>(reinterpret_cast<const BYTE*>(module) + dos->e_lfanew);
        if (nt->Signature != IMAGE_NT_SIGNATURE) return false;

        DWORD size = 0;
        char date[32] = {};
        HANDLE file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file != INVALID_HANDLE_VALUE) {
            size = GetFileSize(file, nullptr);
            FILETIME modified;
            if (GetFileTime(file, nullptr, nullptr, &modified)) FileDate(modified, date);
            CloseHandle(file);
        }
        log.Print("Module %d\r\n%s\r\n", number, path);
        log.Print("Image Base: 0x%08lx  Image Size: 0x%08lx\r\n", nt->OptionalHeader.ImageBase, nt->OptionalHeader.SizeOfImage);
        log.Print("Checksum:   0x%08lx  Time Stamp: 0x%08lx\r\n", nt->OptionalHeader.CheckSum, nt->FileHeader.TimeDateStamp);
        log.Print("File Size:  %-10ld  File Time:  %s\r\nVersion Information:\r\n", static_cast<LONG>(size), date);
        VersionDetails(log, path);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;  // A module may have unloaded since VirtualQuery.
    }
}

void Modules(ReportFile& log)
{
    SYSTEM_INFO info;
    GetSystemInfo(&info);
    const DWORD limit = reinterpret_cast<DWORD>(info.lpMaximumApplicationAddress);
    DWORD last = 0;
    int number = 1;
    for (DWORD address = 0;;) {
        MEMORY_BASIC_INFORMATION region;
        DWORD step = 0x10000;
        if (VirtualQuery(reinterpret_cast<void*>(address), &region, sizeof region) && region.RegionSize) {
            step = region.RegionSize;
            const DWORD base = reinterpret_cast<DWORD>(region.AllocationBase);
            if (region.State == MEM_COMMIT && base > last) {
                last = base;
                if (ModuleDetails(log, static_cast<HMODULE>(region.AllocationBase), number)) ++number;
            }
        }
        if (step > limit - address) break;
        address += step;
    }
}

// 1e4a0 is not HardwareException::exceptionTypes: even the names for common codes differ.
const char* FaultName(DWORD code)
{
    switch (code) {
    case DBG_CONTROL_C: return "a Control-C";
    case DBG_CONTROL_BREAK: return "a Control-Break";
    case EXCEPTION_DATATYPE_MISALIGNMENT: return "a Datatype Misalignment";
    case EXCEPTION_BREAKPOINT: return "a Breakpoint";
    case EXCEPTION_ACCESS_VIOLATION: return "an Access Violation";
    case EXCEPTION_IN_PAGE_ERROR: return "an In Page Error";
    case STATUS_NO_MEMORY: return "a No Memory";
    case EXCEPTION_ILLEGAL_INSTRUCTION: return "an Illegal Instruction";
    case EXCEPTION_NONCONTINUABLE_EXCEPTION: return "a Noncontinuable Exception";
    case EXCEPTION_INVALID_DISPOSITION: return "an Invalid Disposition";
    case EXCEPTION_ARRAY_BOUNDS_EXCEEDED: return "a Array Bounds Exceeded";
    case EXCEPTION_FLT_DENORMAL_OPERAND: return "a Float Denormal Operand";
    case EXCEPTION_FLT_DIVIDE_BY_ZERO: return "a Float Divide by Zero";
    case EXCEPTION_FLT_INEXACT_RESULT: return "a Float Inexact Result";
    case EXCEPTION_FLT_INVALID_OPERATION: return "a Float Invalid Operation";
    case EXCEPTION_FLT_OVERFLOW: return "a Float Overflow";
    case EXCEPTION_FLT_STACK_CHECK: return "a Float Stack Check";
    case EXCEPTION_FLT_UNDERFLOW: return "a Float Underflow";
    case EXCEPTION_INT_DIVIDE_BY_ZERO: return "an Integer Divide by Zero";
    case EXCEPTION_INT_OVERFLOW: return "an Integer Overflow";
    case EXCEPTION_PRIV_INSTRUCTION: return "a Privileged Instruction";
    case EXCEPTION_STACK_OVERFLOW: return "a Stack Overflow";
    case 0xc0000142: return "a DLL Initialization Failed";
    case 0xe06d7363: return "a Microsoft C++ Exception";
    default: return "an Unknown exception type";
    }
}

void FaultDetails(ReportFile& log, const EXCEPTION_RECORD& fault, const CONTEXT& c)
{
    char host[pathSize], path[pathSize];
    const DWORD length = GetModuleFileNameA(nullptr, host, pathSize);
    if (!length || length >= pathSize) std::strcpy(host, "Unknown");
    char* name = std::strrchr(host, '\\');
    name = name ? name + 1 : host;
    if (char* ext = std::strrchr(name, '.')) *ext = 0;
    const char* module = "Unknown";
    MEMORY_BASIC_INFORMATION region;
    if (VirtualQuery(reinterpret_cast<void*>(c.Eip), &region, sizeof region)) {
        const DWORD n = GetModuleFileNameA(static_cast<HMODULE>(region.AllocationBase), path, pathSize);
        if (n && n < pathSize) {
            const char* slash = std::strrchr(path, '\\');
            module = slash ? slash + 1 : path;
        }
    }
    log.Print("%s caused %s (0x%08lx) \r\nin module %s at %04lx:%08lx.\r\n\r\n", name, FaultName(fault.ExceptionCode),
              fault.ExceptionCode, module, c.SegCs, c.Eip);
    log.Print("Exception handler called in main thread.\r\n");
    SystemDetails(log);
    if (fault.ExceptionCode == EXCEPTION_ACCESS_VIOLATION && fault.NumberParameters >= 2)
        log.Print("%s location %08lx caused an access violation.\r\n", fault.ExceptionInformation[0] ? "Write to" : "Read from",
                  fault.ExceptionInformation[1]);
    log.Print("\r\nContext:\r\nEDI:    0x%08lx  ESI: 0x%08lx  EAX:   0x%08lx\r\n", c.Edi, c.Esi, c.Eax);
    log.Print("EBX:    0x%08lx  ECX: 0x%08lx  EDX:   0x%08lx\r\n", c.Ebx, c.Ecx, c.Edx);
    log.Print("EIP:    0x%08lx  EBP: 0x%08lx  SegCs: 0x%08lx\r\n", c.Eip, c.Ebp, c.SegCs);
    log.Print("EFlags: 0x%08lx  ESP: 0x%08lx  SegSs: 0x%08lx\r\n", c.EFlags, c.Esp, c.SegSs);
    log.Print("\r\nBytes at CS:EIP:\r\n");
    for (DWORD i = 0; i < 16; ++i) {
        __try {
            log.Print("%02x ", *reinterpret_cast<const volatile BYTE*>(c.Eip + i));
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            log.Print("?? ");
        }
    }
}

// 1e6b0: raw DWORDs and their printable bytes, not a walk of the EBP chain.
void Stack(ReportFile& log, DWORD esp)
{
    log.Print("\r\n\r\nStack:\r\n");
    const DWORD top = __readfsdword(4);  // NT_TIB.StackBase
    DWORD bytes = esp < top ? top - esp : 0;
    if (bytes > 0x3000) bytes = 0x3000;
    __try {
        while (bytes >= 4) {
            log.Print("0x%08lx: ", esp);
            char ascii[17];
            int count = 0;
            for (int i = 0; i < 4; ++i) {
                if (bytes < 4) {
                    log.Print("         ");
                    continue;
                }
                DWORD word = *reinterpret_cast<const volatile DWORD*>(esp);
                log.Print("%08lx ", word);
                for (int j = 0; j < 4; ++j, word >>= 8) {
                    const BYTE ch = static_cast<BYTE>(word);
                    ascii[count++] = ch >= ' ' && ch <= '~' ? ch : '.';
                }
                esp += 4;
                bytes -= 4;
            }
            ascii[count] = 0;
            log.Print("%s\r\n", ascii);
        }
        log.Print("\r\n");
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        log.Print("Exception encountered during stack dump.\r\n");
    }
}

bool Launch(bool assertion)
{
    // Never let spaces, the current directory or PATH select a different reporter.
    wchar_t host[pathSize];
    const DWORD length = GetModuleFileNameW(nullptr, host, pathSize);
    if (!length || length >= pathSize) return false;
    const wchar_t* slash = std::wcsrchr(host, L'\\');
    if (!slash) return false;
    const wchar_t* name = slash + 1;
    wchar_t reporter[pathSize + 17], command[pathSize + 32];
    if (std::swprintf(reporter, _countof(reporter), L"%.*lsXCrashReport.exe", int(name - host), host) < 0 ||
        std::swprintf(command, _countof(command), L"\"%ls\" \"%ls\"%ls", reporter, name, assertion ? L" -assert" : L"") < 0)
        return false;
    STARTUPINFOW startup = {};
    startup.cb = sizeof startup;
    startup.dwFlags = STARTF_USESHOWWINDOW;
    startup.wShowWindow = SW_SHOW;
    PROCESS_INFORMATION process;
    if (!CreateProcessW(reporter, command, nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &process)) return false;
    CloseHandle(process.hThread);
    DWORD code;
    const bool terminate = assertion && WaitForSingleObject(process.hProcess, INFINITE) == WAIT_OBJECT_0 &&
                           GetExitCodeProcess(process.hProcess, &code) && code != 0;
    CloseHandle(process.hProcess);
    if (terminate) TerminateProcess(GetCurrentProcess(), 0);
    return true;
}

}  // namespace

int __cdecl Filter(void* pointers)
{
    static LONG armed = 1;
    static ReportFile log;
    if (!InterlockedExchange(&armed, 0) || !log.Open()) return EXCEPTION_CONTINUE_SEARCH;
    auto* fault = static_cast<EXCEPTION_POINTERS*>(pointers);
    FaultDetails(log, *fault->ExceptionRecord, *fault->ContextRecord);
    Stack(log, fault->ContextRecord->Esp);
    Modules(log);
    log.Print("\r\n===== [end of %s] =====\r\n", logName);
    log.Close();

    HANDLE dump = log.Create("CRASH.DMP");
    if (dump != INVALID_HANDLE_VALUE) {
        OutputDebugStringA("ExceptionHandlerXCrashReport> writing minidump\r\n");
        MINIDUMP_EXCEPTION_INFORMATION info = {GetCurrentThreadId(), fault, FALSE};
        MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), dump, MiniDumpNormal, &info, nullptr, nullptr);
        CloseHandle(dump);
    }
    return !IsDebuggerPresent() && Launch(false) ? EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH;
}

int __cdecl Report(Exception& e)
{
    static ReportFile log;
    if (!log.Open()) return 0;
    __try {
        const char* file = e.File();
        log.Print("File: %.4095s\r\n", file ? file : "(null)");
        log.Print("Line: %d\r\n", e.Line());
        log.Print("Class: %.4095s\r\n", e.Class());
        log.Print("Reason: %.4095s\r\n", e.Reason());
        log.Print("%.4095s\r\n\r\n", e.Description());
        SystemDetails(log);
    } __finally {
        log.Close();
    }
    if (!Launch(true))
        MessageBoxA(nullptr, "An error occurred trying to display the fatal error window!", "Fatal Error", MB_ICONHAND);
    return 0;
}

}  // namespace Jet::CrashReport
