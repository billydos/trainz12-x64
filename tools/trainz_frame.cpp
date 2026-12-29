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
    const auto expected = fs::canonical(".") / LR"(.scratch\game61388\game\bin\trainz.exe)";
    if (fs::canonical(expected) != expected)
        throw std::runtime_error("lab executable path is redirected");

    winrt::handle process{OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | SYNCHRONIZE, FALSE, pid)};
    if (!process || GetProcessId(process.get()) != pid)
        throw std::runtime_error("cannot open the specified PID");
    wchar_t image[32768];
    DWORD length = ARRAYSIZE(image);
    winrt::check_bool(QueryFullProcessImageNameW(process.get(), 0, image, &length));
    if (fs::canonical(image) != expected)
        throw std::runtime_error("PID is not the lab trainz.exe");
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

static winrt::com_ptr<ID3D11Texture2D> StageFrame(ID3D11Device* device, ID3D11DeviceContext* context,
                                                 const Direct3D11CaptureFrame& frame,
                                                 winrt::Windows::Graphics::SizeInt32 size)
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
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    desc.MiscFlags = 0;
    winrt::com_ptr<ID3D11Texture2D> staging;
    winrt::check_hresult(device->CreateTexture2D(&desc, nullptr, staging.put()));
    context->CopyResource(staging.get(), texture.get());
    context->Flush();
    return staging;
}

static Bitmap Capture(HANDLE process, HWND window)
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

    auto pool = Direct3D11CaptureFramePool::CreateFreeThreaded(inspectable.as<IDirect3DDevice>(),
                                                              DirectXPixelFormat::B8G8R8A8UIntNormalized, 1, size);
    auto session = pool.CreateCaptureSession(item);
    if (auto options = session.try_as<IGraphicsCaptureSession2>())
        options.IsCursorCaptureEnabled(false);
    CheckTarget(process, window);
    const ULONGLONG deadline = GetTickCount64() + 5000;
    session.StartCapture();
    winrt::com_ptr<ID3D11Texture2D> staging;
    while (GetTickCount64() < deadline) {
        if (auto frame = pool.TryGetNextFrame()) {
            staging = StageFrame(device.get(), context.get(), frame, size);
            frame.Close();
            break;
        }
        if (WaitForSingleObject(process, 10) != WAIT_TIMEOUT) break;
    }
    session.Close();
    pool.Close();
    if (!staging) throw std::runtime_error("no frame within five seconds or process exited");

    const size_t stride = static_cast<size_t>(size.Width) * 4;
    Bitmap bitmap{size.Width, size.Height, std::vector<BYTE>(stride * size.Height)};
    D3D11_MAPPED_SUBRESOURCE mapped;
    for (;;) {
        if (GetTickCount64() >= deadline) throw std::runtime_error("GPU readback timed out");
        HRESULT result = context->Map(staging.get(), 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &mapped);
        if (result != DXGI_ERROR_WAS_STILL_DRAWING) {
            winrt::check_hresult(result);
            break;
        }
        Sleep(5);
    }
    for (int row = 0; row < size.Height; ++row)
        std::memcpy(bitmap.pixels.data() + row * stride,
                    static_cast<BYTE*>(mapped.pData) + static_cast<size_t>(row) * mapped.RowPitch, stride);
    context->Unmap(staging.get(), 0);
    CheckTarget(process, window);
    return bitmap;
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
    if (argc != 3) {
        std::fprintf(stderr, "usage: trainz_frame.exe PID OUTPUT.bmp (absolute path)\n");
        return 2;
    }
    try {
        wchar_t* end = nullptr;
        errno = 0;
        const DWORD pid = std::wcstoul(argv[1], &end, 10);
        if (!pid || errno == ERANGE || *end || argv[1][0] < L'0' || argv[1][0] > L'9')
            throw std::runtime_error("expected a positive decimal PID");
        const fs::path output(argv[2]);
        if (!output.is_absolute() || _wcsicmp(output.extension().c_str(), L".bmp") != 0 ||
            output.relative_path().native().find(L':') != std::wstring::npos)
            throw std::runtime_error("expected an absolute .bmp path");
        auto process = OpenLabProcess(pid);
        if (!fs::is_directory(output.parent_path())) throw std::runtime_error("output directory not found");
        if (fs::exists(output)) throw std::runtime_error("output already exists");
        SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        const HWND window = FindGameWindow(pid);
        winrt::init_apartment();
        const auto bitmap = Capture(process.get(), window);
        winrt::uninit_apartment();
        SaveBmp(output, bitmap);
        std::printf("%dx%d PID %lu HWND %p\n", bitmap.width, bitmap.height, pid, static_cast<void*>(window));
        return 0;
    } catch (const winrt::hresult_error& error) {
        std::fwprintf(stderr, L"trainz_frame: 0x%08X %ls\n", static_cast<unsigned>(error.code()), error.message().c_str());
    } catch (const std::exception& error) {
        std::fprintf(stderr, "trainz_frame: %s\n", error.what());
    }
    return 1;
}
