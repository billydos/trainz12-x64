#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d11.h>
#include <dwmapi.h>
#include <windows.graphics.capture.interop.h>
#include <windows.graphics.directx.direct3d11.interop.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.Capture.h>
#include <winrt/Windows.Graphics.DirectX.Direct3D11.h>

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <filesystem>
#include <memory>
#include <stdexcept>
#include <vector>

namespace fs = std::filesystem;
using namespace winrt::Windows::Graphics::Capture;
using winrt::Windows::Graphics::DirectX::DirectXPixelFormat;
using winrt::Windows::Graphics::DirectX::Direct3D11::IDirect3DDevice;
using Windows::Graphics::DirectX::Direct3D11::IDirect3DDxgiInterfaceAccess;

static winrt::handle OpenLabProcess(DWORD pid)
{
    if (!fs::is_regular_file("tools/trainz_frame.cpp") || !fs::is_regular_file("PORT_PLAN.md"))
        throw std::runtime_error("run from the repository root");
    const auto bin = fs::canonical(".") / LR"(.scratch\game61388\game\bin)";
    const auto expected = bin / "trainz.exe", manager = bin / "ContentManager.exe";
    if (fs::canonical(expected) != expected)
        throw std::runtime_error("lab executable path is redirected");

    winrt::handle process{OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, pid)};
    if (!process || GetProcessId(process.get()) != pid)
        throw std::runtime_error("cannot open the specified PID");
    wchar_t image[32768];
    DWORD length = ARRAYSIZE(image);
    winrt::check_bool(QueryFullProcessImageNameW(process.get(), 0, image, &length));
    const auto path = fs::canonical(image);
    if (path != expected && (path != manager || fs::canonical(manager) != manager))
        throw std::runtime_error("PID is not a lab client");
    return process;
}

static bool IsGameWindow(HWND window, DWORD pid)
{
    DWORD owner = 0;
    DWORD cloaked = 0;
    return GetWindowThreadProcessId(window, &owner) && owner == pid && IsWindowVisible(window) &&
           !IsIconic(window) && !GetWindow(window, GW_OWNER) &&
           !(GetWindowLongPtrW(window, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) &&
           SUCCEEDED(DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && !cloaked;
}

static HWND FindGameWindow(DWORD pid)
{
    struct Search {
        DWORD pid;
        HWND window;
        int count;
    } search{pid, nullptr, 0};
    winrt::check_bool(EnumWindows([](HWND window, LPARAM param) -> BOOL {
        auto& state = *reinterpret_cast<Search*>(param);
        if (IsGameWindow(window, state.pid)) {
            state.window = window;
            ++state.count;
        }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&search)));
    if (search.count != 1)
        throw std::runtime_error("expected one visible, non-minimized main window for this PID");
    return search.window;
}

static void CheckTarget(HANDLE process, HWND window)
{
    if (WaitForSingleObject(process, 0) != WAIT_TIMEOUT || !IsGameWindow(window, GetProcessId(process)))
        throw std::runtime_error("lab process or window changed");
}

struct Bitmap {
    int width;
    int height;
    std::vector<BYTE> pixels;
};

static void SaveBmp(const fs::path& output, const Bitmap& bitmap);

static void StageFrame(ID3D11Device* device, ID3D11DeviceContext* context, const Direct3D11CaptureFrame& frame,
                       winrt::Windows::Graphics::SizeInt32 size, winrt::com_ptr<ID3D11Texture2D>& staging)
{
    const auto content = frame.ContentSize();
    if (content.Width != size.Width || content.Height != size.Height)
        throw std::runtime_error("window resized during capture");

    winrt::com_ptr<ID3D11Texture2D> texture;
    auto access = frame.Surface().as<IDirect3DDxgiInterfaceAccess>();
    winrt::check_hresult(access->GetInterface(winrt::guid_of<ID3D11Texture2D>(), texture.put_void()));
    D3D11_TEXTURE2D_DESC desc;
    texture->GetDesc(&desc);
    if (desc.Width < static_cast<UINT>(size.Width) || desc.Height < static_cast<UINT>(size.Height) ||
        desc.Format != DXGI_FORMAT_B8G8R8A8_UNORM)
        throw std::runtime_error("unexpected capture surface");
    if (!staging) {
        desc.Usage = D3D11_USAGE_STAGING;
        desc.BindFlags = 0;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        desc.MiscFlags = 0;
        winrt::check_hresult(device->CreateTexture2D(&desc, nullptr, staging.put()));
    } else {
        D3D11_TEXTURE2D_DESC previous;
        staging->GetDesc(&previous);
        if (previous.Width != desc.Width || previous.Height != desc.Height)
            throw std::runtime_error("capture surface dimensions changed");
    }
    context->CopyResource(staging.get(), texture.get());
    context->Flush();
}

static void Capture(HANDLE process, HWND window, const fs::path& output, unsigned count)
{
    if (!GraphicsCaptureSession::IsSupported())
        throw std::runtime_error("Windows Graphics Capture unavailable");

    winrt::com_ptr<ID3D11Device> device;
    winrt::com_ptr<ID3D11DeviceContext> context;
    winrt::check_hresult(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                                          nullptr, 0, D3D11_SDK_VERSION, device.put(), nullptr, context.put()));
    winrt::com_ptr<IInspectable> inspectable;
    winrt::check_hresult(CreateDirect3D11DeviceFromDXGIDevice(device.as<IDXGIDevice>().get(), inspectable.put()));

    auto factory = winrt::get_activation_factory<GraphicsCaptureItem, IGraphicsCaptureItemInterop>();
    GraphicsCaptureItem item{nullptr};
    CheckTarget(process, window);
    winrt::check_hresult(factory->CreateForWindow(window, winrt::guid_of<GraphicsCaptureItem>(), winrt::put_abi(item)));
    const auto size = item.Size();
    if (size.Width <= 0 || size.Height <= 0 || size.Width > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION ||
        size.Height > D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION)
        throw std::runtime_error("invalid window dimensions");
    const size_t stride = static_cast<size_t>(size.Width) * 4;
    const size_t bytes = stride * size.Height;
    if (count > 1 && bytes * count > 512ull * 1024 * 1024)
        throw std::runtime_error("burst exceeds 512 MiB of pixels; request fewer frames");
    Bitmap bitmap{size.Width, size.Height, std::vector<BYTE>(bytes)};

    auto pool = Direct3D11CaptureFramePool::CreateFreeThreaded(inspectable.as<IDirect3DDevice>(),
                                                              DirectXPixelFormat::B8G8R8A8UIntNormalized, count > 1 ? 3 : 1, size);
    // The callback can outlive the last wait. Keep only the event alive, not the pool.
    auto ready = std::make_shared<winrt::handle>(CreateEventW(nullptr, FALSE, FALSE, nullptr));
    if (!*ready) winrt::throw_last_error();
    pool.FrameArrived([ready](auto&&, auto&&) { SetEvent(ready->get()); });
    const HANDLE handles[]{process, ready->get()};
    auto session = pool.CreateCaptureSession(item);
    if (auto options = session.try_as<IGraphicsCaptureSession2>())
        options.IsCursorCaptureEnabled(false);
    CheckTarget(process, window);
    if (count > 1) std::puts("frame,compositor_100ns");
    session.StartCapture();
    winrt::com_ptr<ID3D11Texture2D> staging;
    for (unsigned index = 0; index < count; ++index) {
        const auto deadline = GetTickCount64() + 5000;
        auto frame = pool.TryGetNextFrame();
        while (!frame) {
            const auto now = GetTickCount64();
            if (now >= deadline || WaitForMultipleObjects(2, handles, FALSE, static_cast<DWORD>(deadline - now)) != WAIT_OBJECT_0 + 1)
                throw std::runtime_error("no frame within five seconds or process exited");
            frame = pool.TryGetNextFrame();
        }
        CheckTarget(process, window);
        const auto stamp = frame.SystemRelativeTime().count();
        StageFrame(device.get(), context.get(), frame, size, staging);
        frame.Close();
        D3D11_MAPPED_SUBRESOURCE mapped;
        for (;;) {
            if (GetTickCount64() >= deadline) throw std::runtime_error("GPU readback timed out");
            HRESULT result = context->Map(staging.get(), 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &mapped);
            if (result != DXGI_ERROR_WAS_STILL_DRAWING) {
                winrt::check_hresult(result);
                break;
            }
            Sleep(0);
        }
        for (int row = 0; row < size.Height; ++row)
            std::memcpy(bitmap.pixels.data() + row * stride,
                        static_cast<BYTE*>(mapped.pData) + static_cast<size_t>(row) * mapped.RowPitch, stride);
        context->Unmap(staging.get(), 0);
        CheckTarget(process, window);
        if (count == 1) {
            SaveBmp(output, bitmap);
            std::printf("%dx%d PID %lu HWND %p\n", size.Width, size.Height, GetProcessId(process), static_cast<void*>(window));
        } else {
            wchar_t name[16];
            swprintf_s(name, L"%03u.bmp", index);
            SaveBmp(output / name, bitmap);
            std::printf("%u,%lld\n", index, static_cast<long long>(stamp));
        }
    }
    session.Close();
    pool.Close();
}

static void SaveBmp(const fs::path& output, const Bitmap& bitmap)
{
    BITMAPINFOHEADER info{};
    info.biSize = sizeof(info);
    info.biWidth = bitmap.width;
    info.biHeight = -bitmap.height;
    info.biPlanes = 1;
    info.biBitCount = 32;
    info.biCompression = BI_RGB;
    info.biSizeImage = static_cast<DWORD>(bitmap.pixels.size());
    BITMAPFILEHEADER header{};
    header.bfType = 0x4d42;
    header.bfOffBits = sizeof(header) + sizeof(info);
    header.bfSize = header.bfOffBits + info.biSizeImage;

    winrt::file_handle file{CreateFileW(output.c_str(), GENERIC_WRITE | DELETE, 0, nullptr, CREATE_NEW,
                                        FILE_ATTRIBUTE_NORMAL, nullptr)};
    if (!file) winrt::throw_last_error();
    if (GetFileType(file.get()) != FILE_TYPE_DISK) throw std::runtime_error("expected a disk file");
    auto write = [&](const void* data, DWORD size) {
        DWORD written = 0;
        if (!WriteFile(file.get(), data, size, &written, nullptr) || written != size) {
            FILE_DISPOSITION_INFO discard{TRUE};
            SetFileInformationByHandle(file.get(), FileDispositionInfo, &discard, sizeof(discard));
            throw std::runtime_error("cannot write BMP");
        }
    };
    write(&header, sizeof(header));
    write(&info, sizeof(info));
    write(bitmap.pixels.data(), info.biSizeImage);
}

int wmain(int argc, wchar_t** argv)
{
    if (argc != 3 && argc != 4) {
        std::fprintf(stderr, "usage: trainz_frame.exe PID OUTPUT.bmp | PID DIRECTORY COUNT (absolute path)\n");
        return 2;
    }
    try {
        wchar_t* end = nullptr;
        errno = 0;
        const DWORD pid = std::wcstoul(argv[1], &end, 10);
        if (!pid || errno == ERANGE || *end || argv[1][0] < L'0' || argv[1][0] > L'9')
            throw std::runtime_error("expected a positive decimal PID");
        unsigned count = 1;
        if (argc == 4) {
            count = std::wcstoul(argv[3], &end, 10);
            if (count < 2 || count > 120 || *end || argv[3][0] < L'0' || argv[3][0] > L'9')
                throw std::runtime_error("expected a burst of 2 to 120 frames");
        }
        const fs::path output(argv[2]);
        if (!output.is_absolute() || (count == 1 && _wcsicmp(output.extension().c_str(), L".bmp") != 0) ||
            output.relative_path().native().find(L':') != std::wstring::npos)
            throw std::runtime_error("expected an absolute output path");
        auto process = OpenLabProcess(pid);
        if (count == 1) {
            if (!fs::is_directory(output.parent_path())) throw std::runtime_error("output directory not found");
            if (fs::exists(output)) throw std::runtime_error("output already exists");
        } else if (!fs::is_directory(output) || fs::canonical(output) != output) {
            throw std::runtime_error("burst directory missing or redirected");
        }
        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        const HWND window = FindGameWindow(pid);
        winrt::init_apartment();
        Capture(process.get(), window, output, count);
        winrt::uninit_apartment();
        return 0;
    } catch (const winrt::hresult_error& error) {
        std::fwprintf(stderr, L"trainz_frame: 0x%08X %ls\n", static_cast<unsigned>(error.code()), error.message().c_str());
    } catch (const std::exception& error) {
        std::fprintf(stderr, "trainz_frame: %s\n", error.what());
    }
    return 1;
}
