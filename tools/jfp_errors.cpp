// Win32 61388: synthetic records only. Never enter Main's hardware-fault filter.
#include <jet/Config.h>
#include <jet/KernelStandard.h>
#include <windows.h>
#include <cstdio>
#include <cstring>

namespace {
using EH = Jet::ExceptionHandler;
using Hardware = Jet::HardwareException;

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "errors:%d: %s\n", __LINE__, #expr); ExitProcess(2); } } while (0)

template<class T>
T symbol(const char* name)
{
    const auto address = GetProcAddress(GetModuleHandleA("KernelStandard_7c.dll"), name);
    CHECK(address);
    T value;
    static_assert(sizeof value == sizeof address);
    std::memcpy(&value, &address, sizeof value);
    return value;
}

char image[MAX_PATH];
char events[16];
unsigned count;
int mark(void* arg)
{
    CHECK(count + 1 < sizeof events);
    events[count++] = *static_cast<char*>(arg);
    events[count] = 0;
    return 17;
}

int assertion(void*)
{
    EH::AssertInit("probe", 47, "guard");
    EH::Assert("guard %d", 47);
    return 19;
}

void inspect(const Hardware& h, EXCEPTION_POINTERS& ep, const char* reason)
{
    const auto scratch = symbol<const char*>("?tmpDescription@HardwareException@Jet@@0PADA");
    const char* desc = h.Description();
    CHECK(desc == reinterpret_cast<const char*>(&h) + 4);
    CHECK(std::memchr(desc, 0, 0x1000) && std::memchr(scratch, 0, 0x400));
    CHECK(!std::strcmp(h.Class(), "Hardware") && !std::strcmp(h.Reason(), reason));
    CHECK(!h.IsHardwareException());
    EXCEPTION_POINTERS* borrowed;
    std::memcpy(&borrowed, reinterpret_cast<const char*>(&h) + 0x1110, sizeof borrowed);
    CHECK(borrowed == &ep);

    CHECK(*desc);
    char header[MAX_PATH + 96];
    const auto& record = *ep.ExceptionRecord;
    const char* recovery = record.ExceptionFlags ? "No" : "Yes";
    std::snprintf(header, sizeof header, " \r\nException @ %08X in %s\r\n \r\nRecoverable exception: %s\r\n",
                  reinterpret_cast<unsigned>(record.ExceptionAddress), image, recovery);
    CHECK(!std::strncmp(desc, header, std::strlen(header)));
    CHECK(std::strstr(desc, "EAX: 1234ABCD") && std::strstr(desc, "EBP: 00000000"));
    constexpr char stack[] = "Call Stack:\r\n \r\n";
    const char* frames = std::strstr(desc, stack);
    CHECK(frames);
    frames += sizeof stack - 1;
    const bool frame = record.ExceptionCode != EXCEPTION_STACK_OVERFLOW;
    if (frame) {
        const auto base = reinterpret_cast<DWORD>(GetModuleHandleA(nullptr));
        const auto dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
        const auto nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
        const auto code = IMAGE_FIRST_SECTION(nt);
        const DWORD offset = ep.ContextRecord->Eip - base - code->VirtualAddress;
        CHECK(offset < code->Misc.VirtualSize && (code->Characteristics & IMAGE_SCN_CNT_CODE));
        char line[MAX_PATH + 64];
        std::snprintf(line, sizeof line, " %08X - 00000001(+%lX) %s\r\n", ep.ContextRecord->Eip, offset, image);
        CHECK(!std::strcmp(frames, scratch) && !std::strcmp(frames, line));
    } else {
        CHECK(!*frames && !*scratch);
    }
    std::printf("%s description=registers scratch=%s recovery=%s eip-frame=%d hardware=%d\n", reason,
                frame ? "frame" : "empty", recovery, frame, h.IsHardwareException());
}

void walk(EXCEPTION_POINTERS& ep)
{
    const auto scratch = symbol<const char*>("?tmpDescription@HardwareException@Jet@@0PADA");
    const DWORD pc = ep.ContextRecord->Eip;
    DWORD links[53][2]{};
    for (unsigned i = 0; i < 52; ++i) {
        links[i][0] = reinterpret_cast<DWORD>(links[i + 1]);
        links[i][1] = 0x1234;
    }
    ep.ContextRecord->Ebp = reinterpret_cast<DWORD>(links);
    constexpr char unknown[] = " 00001234 - 00001234(+0) Unknown\r\n";
    Hardware deep(&ep);
    const char* frame = std::strstr(deep.Description(), unknown);
    CHECK(frame && !std::strcmp(scratch, unknown));
    for (int i = 0; i < 50; ++i, frame += sizeof unknown - 1)
        CHECK(!std::strncmp(frame, unknown, sizeof unknown - 1));
    CHECK(!*frame);
    ep.ExceptionRecord->ExceptionCode = EXCEPTION_STACK_OVERFLOW;
    Hardware overflow(&ep);
    CHECK(!std::strcmp(scratch, unknown) && !std::strstr(overflow.Description(), unknown));
    ep.ExceptionRecord->ExceptionCode = EXCEPTION_INT_DIVIDE_BY_ZERO;
    links[1][0] = links[0][0];  // self-link: do not emit its saved return
    links[1][1] = pc;
    Hardware cycle(&ep);
    frame = std::strstr(cycle.Description(), unknown);
    CHECK(frame && !std::strcmp(frame, unknown) && !std::strcmp(scratch, unknown));
    ep.ContextRecord->Ebp = 0;
    std::puts("walk saved=50 overflow-preserved=1 cycle-saved=1");
}

int filter(void* arg)
{
    const auto call = symbol<int(__cdecl*)(void*)>("?FilterException@ExceptionHandler@Jet@@CAHPAX@Z");
    return call(arg);
}

// Observe the writer's failure diagnostic without handling any exception.
constexpr char failure[] = "Error creating exception report\r\n";
constexpr char control[] = "JFP debug channel control\r\n";
volatile LONG controls;
volatile LONG diagnostics;
LONG CALLBACK observe(EXCEPTION_POINTERS* ep)
{
    const auto& r = *ep->ExceptionRecord;
    if (r.ExceptionCode == DBG_PRINTEXCEPTION_C && r.NumberParameters == 2 &&
        r.ExceptionInformation[0] == sizeof failure &&
        !std::memcmp(reinterpret_cast<const char*>(r.ExceptionInformation[1]), failure, sizeof failure))
        ++diagnostics;
    if (r.ExceptionCode == DBG_PRINTEXCEPTION_C && r.NumberParameters == 2 &&
        r.ExceptionInformation[0] == sizeof control &&
        !std::memcmp(reinterpret_cast<const char*>(r.ExceptionInformation[1]), control, sizeof control))
        ++controls;
    return EXCEPTION_CONTINUE_SEARCH;
}

int process(void* arg)
{
    const auto call = symbol<int(__cdecl*)(Jet::Exception&)>("?ProcessException@ExceptionHandler@Jet@@CAHAAVException@2@@Z");
    return 10 + call(*static_cast<Jet::Exception*>(arg));
}
} // namespace

int main()
{
    // Use the running executable as a non-directory. Verify the writer's exact ANSI prefix.
    const DWORD n = GetModuleFileNameA(nullptr, image, MAX_PATH);
    CHECK(n && n + sizeof "\\ERRORLOG.TXT" < MAX_PATH);
    CHECK(GetFileAttributesA(image) != INVALID_FILE_ATTRIBUTES && !(GetFileAttributesA(image) & FILE_ATTRIBUTE_DIRECTORY));
    CHECK(SetEnvironmentVariableA("TMP", image) && SetEnvironmentVariableA("TEMP", image));
    char temp[MAX_PATH];
    CHECK(GetTempPathA(MAX_PATH, temp) == n + 1 && !std::memcmp(temp, image, n) && temp[n] == '\\');
    CHECK(!IsDebuggerPresent());
    auto observer = AddVectoredExceptionHandler(1, observe);
    CHECK(observer);
    OutputDebugStringA(control);
    CHECK(controls == 1 && !diagnostics);

    const auto prompt = symbol<const bool*>("?isPromptAssertions@ExceptionHandler@Jet@@0_NA");
    const auto ignore = symbol<const bool*>("?ignore@ExceptionHandler@Jet@@0_NA");
    EH::SetAssertions(false);
    CHECK(!*prompt && !*ignore);
    EXCEPTION_RECORD record{};
    CONTEXT context{};
    EXCEPTION_POINTERS ep{&record, &context};
    record.ExceptionAddress = reinterpret_cast<void*>(&mark);
    record.ExceptionCode = EXCEPTION_STACK_OVERFLOW;
    record.ExceptionFlags = EXCEPTION_NONCONTINUABLE;
    context.Eip = reinterpret_cast<DWORD>(&filter);
    context.Eax = 0x1234abcd;
    Hardware overflow(&ep);
    inspect(overflow, ep, "Stack Overflow");

    char first = 'A', second = 'B', startup = 'S';
    auto a = EH::AddCriticalShutdown(mark, &first);
    auto b = EH::AddCriticalShutdown(mark, &second);
    auto s = EH::AddCriticalStartup(mark, &startup);
    CHECK(a && b && s);
    record.ExceptionCode = EXCEPTION_INT_DIVIDE_BY_ZERO;
    record.ExceptionFlags = 0;
    const int filtered = EH::Main(filter, &ep, nullptr);
    CHECK(filtered == 1 && !std::strcmp(events, "BA"));
    const auto block = symbol<Hardware*>("?hardwareExceptionBlock@ExceptionHandler@Jet@@0PADA");
    inspect(*block, ep, "Integer Divide By Zero");
    walk(ep);
    EH::RemoveCriticalShutdown(b);
    const int caught = EH::Main(assertion, nullptr, nullptr);
    CHECK(caught == 0 && !std::strcmp(events, "BAA"));
    EH::CriticalStartup();
    CHECK(!std::strcmp(events, "BAAS"));
    EH::RemoveCriticalShutdown(a);
    EH::RemoveCriticalStartup(s);
    Jet::Exception* exception = block;
    const int off = EH::Main(process, exception, nullptr) - 10;
    CHECK(off == 1 && !*prompt && !*ignore && !diagnostics);
    std::printf("off filter=%d assert-main=%d events=%s process=%d diagnostic=%ld\n", filtered, caught, events, off, diagnostics);

    EH::SetAssertions(true);
    CHECK(*prompt);
    const int on = EH::Main(process, exception, nullptr) - 10;
    CHECK(RemoveVectoredExceptionHandler(observer));
    CHECK(on == 0 && *prompt && !*ignore && diagnostics == 1);
    std::printf("blocked process=%d prompt=%d ignore=%d diagnostic=%ld\n", on, *prompt, *ignore, diagnostics);
    std::puts("complete");
}
