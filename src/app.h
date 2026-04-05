#pragma once

#include "ascii_renderer.h"
#include "desktop_capture.h"

#include <d3d11.h>
#include <dxgi1_2.h>
#include <string_view>
#include <memory>
#include <wrl/client.h>

class App {
public:
    int Run(HINSTANCE instance, std::wstring_view commandLine);

private:
    struct OutputTarget {
        HMONITOR monitor = nullptr;
        RECT desktopRect{};
        DXGI_OUTPUT_DESC outputDesc{};
        Microsoft::WRL::ComPtr<IDXGIAdapter1> adapter;
        Microsoft::WRL::ComPtr<IDXGIOutput1> output;
    };

    static constexpr wchar_t kWindowClassName[] = L"AsciiFilterOverlayWindow";
    static constexpr int kQuitHotkeyId = 1;
    static constexpr int kToggleOverlayHotkeyId = 2;
    static constexpr int kToggleCrosshairHotkeyId = 3;

    static LRESULT CALLBACK WindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);

    bool Initialize(HINSTANCE instance);
    bool InitializeDeviceForCurrentAdapter();
    bool SelectOutputTarget(OutputTarget& target) const;
    bool CreateOverlayWindow(HINSTANCE instance);
    bool CreateDeviceAndSwapChain();
    bool CreateRenderTargetView();
    void RenderFrame();
    void Shutdown();
    void OnResize(UINT width, UINT height);
    void ReportFailure(const wchar_t* stage, HRESULT hr = S_OK) const;
    void SetOverlayVisible(bool visible);
    void ToggleOverlayVisibility();
    void ToggleCrosshair();

    HWND m_hwnd = nullptr;
    OutputTarget m_target;
    Microsoft::WRL::ComPtr<ID3D11Device> m_device;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> m_context;
    Microsoft::WRL::ComPtr<IDXGISwapChain1> m_swapChain;
    Microsoft::WRL::ComPtr<ID3D11RenderTargetView> m_renderTargetView;
    std::unique_ptr<DesktopCapture> m_capture;
    std::unique_ptr<AsciiRenderer> m_renderer;
    bool m_overlayVisible = true;
};
