#include "app.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <sstream>
#include <string>

namespace {
#ifndef WDA_EXCLUDEFROMCAPTURE
#define WDA_EXCLUDEFROMCAPTURE 0x00000011
#endif

constexpr D3D_FEATURE_LEVEL kFeatureLevels[] = {
    D3D_FEATURE_LEVEL_11_1,
    D3D_FEATURE_LEVEL_11_0,
};

constexpr D3D_FEATURE_LEVEL kFallbackFeatureLevels[] = {
    D3D_FEATURE_LEVEL_11_0,
    D3D_FEATURE_LEVEL_10_1,
    D3D_FEATURE_LEVEL_10_0,
};

HMONITOR GetStartupMonitor() {
    HWND foregroundWindow = GetForegroundWindow();
    if (!foregroundWindow) {
        foregroundWindow = GetDesktopWindow();
    }

    return MonitorFromWindow(foregroundWindow, MONITOR_DEFAULTTOPRIMARY);
}
} // namespace

using Microsoft::WRL::ComPtr;

int App::Run(HINSTANCE instance, std::wstring_view commandLine) {
    if (commandLine.find(L"--stop") != std::wstring_view::npos) {
        HWND existingWindow = FindWindowW(kWindowClassName, nullptr);
        if (existingWindow) {
            PostMessageW(existingWindow, WM_CLOSE, 0, 0);
            return EXIT_SUCCESS;
        }

        MessageBoxW(nullptr, L"ASCII Filter is not currently running.", L"ASCII Filter", MB_OK | MB_ICONINFORMATION);
        return EXIT_FAILURE;
    }

    if (!Initialize(instance)) {
        Shutdown();
        return EXIT_FAILURE;
    }

    MSG message{};
    bool running = true;
    while (running) {
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            if (message.message == WM_QUIT) {
                running = false;
                break;
            }

            TranslateMessage(&message);
            DispatchMessageW(&message);
        }

        if (!running) {
            break;
        }

        RenderFrame();
    }

    Shutdown();
    return static_cast<int>(message.wParam);
}

bool App::Initialize(HINSTANCE instance) {
    if (!SelectOutputTarget(m_target)) {
        ReportFailure(L"Could not locate a DXGI output for the current monitor.");
        return false;
    }
    if (!CreateOverlayWindow(instance)) {
        ReportFailure(L"Failed to create the fullscreen overlay window.");
        return false;
    }
    if (!CreateDeviceAndSwapChain()) {
        return false;
    }

    m_capture = std::make_unique<DesktopCapture>();
    if (!m_capture->Initialize(m_device.Get(), m_target.output.Get())) {
        ReportFailure(L"Desktop Duplication initialization failed.");
        return false;
    }

    m_renderer = std::make_unique<AsciiRenderer>();
    if (!m_renderer->Initialize(m_device.Get())) {
        ReportFailure(L"ASCII renderer initialization failed.");
        return false;
    }

    const UINT width = static_cast<UINT>(m_target.desktopRect.right - m_target.desktopRect.left);
    const UINT height = static_cast<UINT>(m_target.desktopRect.bottom - m_target.desktopRect.top);
    m_renderer->Resize(width, height);

    if (!RegisterHotKey(m_hwnd, kQuitHotkeyId, MOD_CONTROL | MOD_SHIFT | MOD_NOREPEAT, 'Q')) {
        OutputDebugStringW(L"ASCII Filter: failed to register quit hotkey.\n");
    }
    if (!RegisterHotKey(m_hwnd, kToggleOverlayHotkeyId, MOD_CONTROL | MOD_SHIFT | MOD_NOREPEAT, VK_OEM_PERIOD)) {
        OutputDebugStringW(L"ASCII Filter: failed to register overlay toggle hotkey.\n");
    }
    if (!RegisterHotKey(m_hwnd, kToggleCrosshairHotkeyId, MOD_CONTROL | MOD_SHIFT | MOD_NOREPEAT, VK_OEM_COMMA)) {
        OutputDebugStringW(L"ASCII Filter: failed to register crosshair toggle hotkey.\n");
    }

    SetOverlayVisible(true);
    return true;
}

bool App::SelectOutputTarget(OutputTarget& target) const {
    const HMONITOR startupMonitor = GetStartupMonitor();

    ComPtr<IDXGIFactory1> factory;
    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) {
        return false;
    }

    for (UINT adapterIndex = 0;; ++adapterIndex) {
        ComPtr<IDXGIAdapter1> adapter;
        if (factory->EnumAdapters1(adapterIndex, &adapter) == DXGI_ERROR_NOT_FOUND) {
            break;
        }

        for (UINT outputIndex = 0;; ++outputIndex) {
            ComPtr<IDXGIOutput> output;
            if (adapter->EnumOutputs(outputIndex, &output) == DXGI_ERROR_NOT_FOUND) {
                break;
            }

            DXGI_OUTPUT_DESC outputDesc{};
            if (FAILED(output->GetDesc(&outputDesc))) {
                continue;
            }

            if (outputDesc.Monitor != startupMonitor) {
                continue;
            }

            ComPtr<IDXGIOutput1> output1;
            if (FAILED(output.As(&output1))) {
                return false;
            }

            target.monitor = startupMonitor;
            target.outputDesc = outputDesc;
            target.desktopRect = outputDesc.DesktopCoordinates;
            target.adapter = adapter;
            target.output = output1;
            return true;
        }
    }

    return false;
}

bool App::CreateOverlayWindow(HINSTANCE instance) {
    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.hInstance = instance;
    windowClass.lpfnWndProc = &App::WindowProc;
    windowClass.lpszClassName = kWindowClassName;
    windowClass.hCursor = LoadCursor(nullptr, IDC_ARROW);

    if (!RegisterClassExW(&windowClass) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        ReportFailure(L"RegisterClassExW failed.", HRESULT_FROM_WIN32(GetLastError()));
        return false;
    }

    const LONG width = m_target.desktopRect.right - m_target.desktopRect.left;
    const LONG height = m_target.desktopRect.bottom - m_target.desktopRect.top;

    m_hwnd = CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT | WS_EX_LAYERED,
        kWindowClassName,
        L"ASCII Filter",
        WS_POPUP,
        m_target.desktopRect.left,
        m_target.desktopRect.top,
        width,
        height,
        nullptr,
        nullptr,
        instance,
        this);

    if (!m_hwnd) {
        ReportFailure(L"CreateWindowExW failed.", HRESULT_FROM_WIN32(GetLastError()));
        return false;
    }

    if (!SetLayeredWindowAttributes(m_hwnd, 0, 255, LWA_ALPHA)) {
        ReportFailure(L"SetLayeredWindowAttributes failed.", HRESULT_FROM_WIN32(GetLastError()));
        return false;
    }

    SetWindowPos(
        m_hwnd,
        HWND_TOPMOST,
        m_target.desktopRect.left,
        m_target.desktopRect.top,
        width,
        height,
        SWP_NOACTIVATE | SWP_SHOWWINDOW);

    SetWindowDisplayAffinity(m_hwnd, WDA_EXCLUDEFROMCAPTURE);
    return true;
}

bool App::CreateDeviceAndSwapChain() {
    if (!InitializeDeviceForCurrentAdapter()) {
        return false;
    }

    ComPtr<IDXGIFactory2> factory;
    HRESULT hr = m_target.adapter->GetParent(IID_PPV_ARGS(&factory));
    if (FAILED(hr)) {
        ReportFailure(L"Failed to query IDXGIFactory2 from the selected adapter.", hr);
        return false;
    }

    const UINT width = static_cast<UINT>(m_target.desktopRect.right - m_target.desktopRect.left);
    const UINT height = static_cast<UINT>(m_target.desktopRect.bottom - m_target.desktopRect.top);

    DXGI_SWAP_CHAIN_DESC1 swapChainDesc{};
    swapChainDesc.Width = width;
    swapChainDesc.Height = height;
    swapChainDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    swapChainDesc.SampleDesc.Count = 1;
    swapChainDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    swapChainDesc.BufferCount = 2;
    swapChainDesc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
    swapChainDesc.Scaling = DXGI_SCALING_STRETCH;
    swapChainDesc.AlphaMode = DXGI_ALPHA_MODE_IGNORE;

    hr = factory->CreateSwapChainForHwnd(
        m_device.Get(),
        m_hwnd,
        &swapChainDesc,
        nullptr,
        nullptr,
        &m_swapChain);
    if (FAILED(hr)) {
        ReportFailure(L"CreateSwapChainForHwnd failed.", hr);
        return false;
    }

    factory->MakeWindowAssociation(m_hwnd, DXGI_MWA_NO_ALT_ENTER);
    return CreateRenderTargetView();
}

bool App::InitializeDeviceForCurrentAdapter() {
    UINT creationFlags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
#if defined(_DEBUG)
    creationFlags |= D3D11_CREATE_DEVICE_DEBUG;
#endif

    HRESULT hr = D3D11CreateDevice(
        m_target.adapter.Get(),
        D3D_DRIVER_TYPE_UNKNOWN,
        nullptr,
        creationFlags,
        kFeatureLevels,
        static_cast<UINT>(std::size(kFeatureLevels)),
        D3D11_SDK_VERSION,
        &m_device,
        nullptr,
        &m_context);

    if (hr == E_INVALIDARG) {
        hr = D3D11CreateDevice(
            m_target.adapter.Get(),
            D3D_DRIVER_TYPE_UNKNOWN,
            nullptr,
            creationFlags,
            kFallbackFeatureLevels,
            static_cast<UINT>(std::size(kFallbackFeatureLevels)),
            D3D11_SDK_VERSION,
            &m_device,
            nullptr,
            &m_context);
    }

    if (FAILED(hr)) {
        ReportFailure(L"D3D11CreateDevice failed.", hr);
        return false;
    }

    return true;
}

bool App::CreateRenderTargetView() {
    m_renderTargetView.Reset();

    ComPtr<ID3D11Texture2D> backBuffer;
    const HRESULT hr = m_swapChain->GetBuffer(0, IID_PPV_ARGS(&backBuffer));
    if (FAILED(hr)) {
        ReportFailure(L"Failed to fetch the swap chain back buffer.", hr);
        return false;
    }

    const HRESULT createViewHr = m_device->CreateRenderTargetView(backBuffer.Get(), nullptr, &m_renderTargetView);
    if (FAILED(createViewHr)) {
        ReportFailure(L"CreateRenderTargetView failed.", createViewHr);
        return false;
    }

    return true;
}

void App::RenderFrame() {
    if (!m_context || !m_renderTargetView || !m_capture || !m_renderer) {
        return;
    }

    const FrameAcquireResult acquireResult = m_capture->AcquireNextFrame(m_context.Get());
    if (acquireResult == FrameAcquireResult::AccessLost) {
        m_capture->Initialize(m_device.Get(), m_target.output.Get());
        Sleep(16);
        return;
    }
    if (acquireResult == FrameAcquireResult::Timeout) {
        Sleep(1);
        return;
    }
    if (acquireResult == FrameAcquireResult::Failure) {
        Sleep(8);
        return;
    }

    constexpr float clearColor[] = {0.0f, 0.0f, 0.0f, 1.0f};
    m_context->ClearRenderTargetView(m_renderTargetView.Get(), clearColor);

    if (m_overlayVisible && m_capture->HasFrame()) {
        m_renderer->Render(
            m_context.Get(),
            m_renderTargetView.Get(),
            m_capture->GetShaderResourceView(),
            m_capture->GetFrameSize());
    }

    if (m_overlayVisible) {
        m_swapChain->Present(1, 0);
    } else {
        Sleep(16);
    }
}

void App::ReportFailure(const wchar_t* stage, HRESULT hr) const {
    std::wstringstream stream;
    stream << stage;
    if (FAILED(hr)) {
        stream << L"\nHRESULT: 0x" << std::hex << static_cast<unsigned long>(hr);
    }

    const std::wstring message = stream.str();
    OutputDebugStringW(message.c_str());
    OutputDebugStringW(L"\n");
    MessageBoxW(nullptr, message.c_str(), L"ASCII Filter Startup Error", MB_ICONERROR | MB_OK);
}

void App::SetOverlayVisible(bool visible) {
    if (!m_hwnd) {
        return;
    }

    m_overlayVisible = visible;
    ShowWindow(m_hwnd, visible ? SW_SHOWNA : SW_HIDE);
    if (visible) {
        UpdateWindow(m_hwnd);
    }
}

void App::ToggleOverlayVisibility() {
    SetOverlayVisible(!m_overlayVisible);
}

void App::ToggleCrosshair() {
    if (m_renderer) {
        m_renderer->ToggleCrosshair();
    }
}

void App::Shutdown() {
    if (m_hwnd) {
        UnregisterHotKey(m_hwnd, kQuitHotkeyId);
        UnregisterHotKey(m_hwnd, kToggleOverlayHotkeyId);
        UnregisterHotKey(m_hwnd, kToggleCrosshairHotkeyId);
    }

    m_renderer.reset();
    m_capture.reset();
    m_renderTargetView.Reset();
    m_swapChain.Reset();
    m_context.Reset();
    m_device.Reset();

    if (m_hwnd) {
        DestroyWindow(m_hwnd);
        m_hwnd = nullptr;
    }
}

void App::OnResize(UINT width, UINT height) {
    if (!m_swapChain || width == 0 || height == 0) {
        return;
    }

    m_renderTargetView.Reset();
    m_context->OMSetRenderTargets(0, nullptr, nullptr);

    if (FAILED(m_swapChain->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, 0))) {
        return;
    }
    if (!CreateRenderTargetView()) {
        return;
    }

    if (m_renderer) {
        m_renderer->Resize(width, height);
    }
}

LRESULT CALLBACK App::WindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    auto* app = reinterpret_cast<App*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    const bool isOverlayWindow = app && hwnd == app->m_hwnd;

    if (message == WM_NCCREATE) {
        auto* createStruct = reinterpret_cast<CREATESTRUCTW*>(lParam);
        auto* creatingApp = static_cast<App*>(createStruct->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(creatingApp));
        return TRUE;
    }

    switch (message) {
    case WM_HOTKEY:
        if (wParam == kQuitHotkeyId) {
            PostQuitMessage(0);
            return 0;
        }
        if (wParam == kToggleOverlayHotkeyId && app) {
            app->ToggleOverlayVisibility();
            return 0;
        }
        if (wParam == kToggleCrosshairHotkeyId && app) {
            app->ToggleCrosshair();
            return 0;
        }
        break;
    case WM_MOUSEACTIVATE:
        if (isOverlayWindow) {
            return MA_NOACTIVATE;
        }
        break;
    case WM_ERASEBKGND:
        if (isOverlayWindow) {
            return 1;
        }
        break;
    case WM_SIZE:
        if (isOverlayWindow && app) {
            app->OnResize(LOWORD(lParam), HIWORD(lParam));
        }
        return 0;
    case WM_CLOSE:
        if (isOverlayWindow) {
            PostQuitMessage(0);
            return 0;
        }
        break;
    case WM_DESTROY:
        if (isOverlayWindow) {
            PostQuitMessage(0);
        }
        return 0;
    default:
        break;
    }

    return DefWindowProcW(hwnd, message, wParam, lParam);
}
