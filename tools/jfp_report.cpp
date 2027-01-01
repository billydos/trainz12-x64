// Win32 61388: synthetic records only. Run in an empty disposable bin with a verified KS filter RVA.
#include <jet/Config.h>
#include <jet/KernelStandard.h>
#include <windows.h>
#include <intrin.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "report:%d: %s\n", __LINE__, #expr); ExitProcess(2); } } while (0)

static int prompt(void* value)
{
    const auto address = GetProcAddress(GetModuleHandleA("KernelStandard_7c.dll"),
                                        "?ProcessException@ExceptionHandler@Jet@@CAHAAVException@2@@Z");
    CHECK(address);
    using Process = int(__cdecl*)(Jet::Exception&);
    return 10 + reinterpret_cast<Process>(address)(*static_cast<Jet::Exception*>(value));
}

static void checkLog(const char* const* fields)
{
    FILE* f = nullptr;
    CHECK(!fopen_s(&f, "report\\ERRORLOG.TXT", "rb"));
    static char text[256 * 1024];
    const size_t n = std::fread(text, 1, sizeof text, f);
    CHECK(n && n < sizeof text && std::feof(f));
    std::fclose(f);
    text[n] = 0;
    const char* at = text;
    for (; *fields; ++fields) {
        at = std::strstr(at, *fields);
        CHECK(at);
        at += std::strlen(*fields);
    }
}

int main(int argc, char** argv)
{
    char path[MAX_PATH];
    const DWORD n = GetModuleFileNameA(nullptr, path, MAX_PATH);
    CHECK(n && n < MAX_PATH && !std::strchr(path, ' ')); // retail passes an unquoted executable
    const char* name = std::strrchr(path, '\\') + 1;
    char assertionName[48], faultName[48], id[16];
    const bool child = !_stricmp(name, "XCrashReport.exe");
    if (child) {
        const DWORD size = GetEnvironmentVariableA("JFP_REPORT_PID", id, sizeof id);
        CHECK(size && size < sizeof id);
    } else {
        std::snprintf(id, sizeof id, "%lu", GetCurrentProcessId());
        CHECK(SetEnvironmentVariableA("JFP_REPORT_PID", id));
    }
    std::snprintf(assertionName, sizeof assertionName, "Local\\JfpAssertSeen%s", id);
    std::snprintf(faultName, sizeof faultName, "Local\\JfpFaultSeen%s", id);
    if (child) {
        // The only child is another copy of this windowless probe. Never forward a report.
        CHECK((argc == 2 || (argc == 3 && !std::strcmp(argv[2], "-assert"))) && !std::strcmp(argv[1], "jfp_report.exe"));
        HANDLE marker = OpenEventA(EVENT_MODIFY_STATE, FALSE, argc == 3 ? assertionName : faultName);
        CHECK(marker && SetEvent(marker));
        CloseHandle(marker);
        return 0;
    }
    CHECK(argc == 2 && !std::strcmp(name, "jfp_report.exe") && !IsDebuggerPresent());
    const auto rva = std::strtoul(argv[1], nullptr, 16);
    CHECK(rva && !GetModuleHandleA("KernelStandard_7c_orig.dll"));
    char cwd[MAX_PATH];
    CHECK(GetCurrentDirectoryA(MAX_PATH, cwd) == size_t(name - path - 1) && !_strnicmp(path, cwd, name - path - 1));
    CHECK(n + 16 < MAX_PATH && CreateDirectoryA("report", nullptr));
    CHECK(CreateDirectoryA("report\\CRASH.DMP", nullptr)); // deny dump creation, even on the first call
    CHECK(!strcat_s(cwd, "\\report\\"));
    CHECK(SetEnvironmentVariableA("TMP", cwd) && SetEnvironmentVariableA("TEMP", cwd));
    char temp[MAX_PATH];
    CHECK(GetTempPathA(MAX_PATH, temp) == std::strlen(cwd) && !std::strcmp(temp, cwd));
    CHECK(CopyFileA(path, "XCrashReport.exe", TRUE));
    HANDLE assertion = CreateEventA(nullptr, FALSE, FALSE, assertionName);
    CHECK(assertion && GetLastError() != ERROR_ALREADY_EXISTS);
    HANDLE fault = CreateEventA(nullptr, FALSE, FALSE, faultName);
    CHECK(fault && GetLastError() != ERROR_ALREADY_EXISTS);

    Jet::Exception e("probe", 47, "guard");
    e.SetDescriptionf("witness");
    Jet::ExceptionHandler::SetAssertions(true);
    CHECK(Jet::ExceptionHandler::Main(prompt, &e, nullptr) == 10 && WaitForSingleObject(assertion, 0) == WAIT_OBJECT_0);
    const char* report[] = {"File: probe\r\nLine: 47\r\nClass: Unknown\r\nReason: guard\r\nwitness\r\n\r\n",
                            "Error occurred at ", "Operating system:  ", " processor(s), type ", " MBytes user address space free.", nullptr};
    checkLog(report);
    CHECK(DeleteFileA("report\\ERRORLOG.TXT"));

    EXCEPTION_RECORD record{};
    CONTEXT context{};
    EXCEPTION_POINTERS ep{&record, &context};
    record.ExceptionAddress = reinterpret_cast<void*>(&prompt);
    record.ExceptionCode = EXCEPTION_ACCESS_VIOLATION;
    record.NumberParameters = 2;
    record.ExceptionInformation[1] = 0x1234;
    context.Eip = reinterpret_cast<DWORD>(&prompt);
    context.Eax = 0x1234abcd;
    context.Esp = __readfsdword(4); // StackBase: no stack payload
    const auto base = reinterpret_cast<BYTE*>(GetModuleHandleA("KernelStandard_7c.dll"));
    const auto filter = reinterpret_cast<int(__cdecl*)(void*)>(base + rva);
    CHECK(filter(&ep) == 1 && WaitForSingleObject(fault, 5000) == WAIT_OBJECT_0);
    const char* hardware[] = {"jfp_report caused an Access Violation (0xc0000005)", "in module jfp_report.exe at ",
                              "Exception handler called in main thread.", "Error occurred at ", "location 00001234",
                              "Context:\r\n", "EAX:   0x1234abcd", "Bytes at CS:EIP:", "Stack:\r\n", "Module ",
                              "Image Base: ", "===== [end of ERRORLOG.TXT] =====\r\n", nullptr};
    checkLog(hardware);
    CHECK(DeleteFileA("report\\ERRORLOG.TXT"));
    CHECK(filter(&ep) == 0 && GetFileAttributesA("report\\ERRORLOG.TXT") == INVALID_FILE_ATTRIBUTES);
    CloseHandle(assertion);
    CloseHandle(fault);
    std::puts("assert=0 fault=1 repeat=0 complete");
}
