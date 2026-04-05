#include "desktop_capture.h"

#include <array>

using Microsoft::WRL::ComPtr;

bool DesktopCapture::Initialize(ID3D11Device* device, IDXGIOutput1* output) {
    if (!device || !output) {
        return false;
    }

    m_output = output;
    m_duplication.Reset();
    m_frameTexture.Reset();
    m_frameSrv.Reset();
    m_hasFrame = false;

    DXGI_OUTPUT_DESC outputDesc{};
    if (FAILED(m_output->GetDesc(&outputDesc))) {
        return false;
    }

    m_frameSize.x = outputDesc.DesktopCoordinates.right - outputDesc.DesktopCoordinates.left;
    m_frameSize.y = outputDesc.DesktopCoordinates.bottom - outputDesc.DesktopCoordinates.top;

    if (!CreateFrameTexture(device)) {
        return false;
    }

    if (FAILED(m_output->DuplicateOutput(device, &m_duplication))) {
        return false;
    }

    return true;
}

FrameAcquireResult DesktopCapture::AcquireNextFrame(ID3D11DeviceContext* context) {
    if (!context || !m_duplication) {
        return FrameAcquireResult::Failure;
    }

    DXGI_OUTDUPL_FRAME_INFO frameInfo{};
    ComPtr<IDXGIResource> desktopResource;

    const HRESULT acquireResult = m_duplication->AcquireNextFrame(0, &frameInfo, &desktopResource);
    if (acquireResult == DXGI_ERROR_WAIT_TIMEOUT) {
        return FrameAcquireResult::Timeout;
    }
    if (acquireResult == DXGI_ERROR_ACCESS_LOST) {
        return FrameAcquireResult::AccessLost;
    }
    if (FAILED(acquireResult)) {
        return FrameAcquireResult::Failure;
    }

    FrameAcquireResult result = FrameAcquireResult::Failure;

    ComPtr<ID3D11Texture2D> capturedTexture;
    if (SUCCEEDED(desktopResource.As(&capturedTexture)) && capturedTexture && m_frameTexture) {
        context->CopyResource(m_frameTexture.Get(), capturedTexture.Get());
        m_hasFrame = true;
        result = FrameAcquireResult::Success;
    }

    m_duplication->ReleaseFrame();
    return result;
}

bool DesktopCapture::CreateFrameTexture(ID3D11Device* device) {
    D3D11_TEXTURE2D_DESC textureDesc{};
    textureDesc.Width = m_frameSize.x;
    textureDesc.Height = m_frameSize.y;
    textureDesc.MipLevels = 1;
    textureDesc.ArraySize = 1;
    textureDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    textureDesc.SampleDesc.Count = 1;
    textureDesc.Usage = D3D11_USAGE_DEFAULT;
    textureDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

    if (FAILED(device->CreateTexture2D(&textureDesc, nullptr, &m_frameTexture))) {
        return false;
    }

    D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc{};
    srvDesc.Format = textureDesc.Format;
    srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    srvDesc.Texture2D.MipLevels = 1;

    return SUCCEEDED(device->CreateShaderResourceView(m_frameTexture.Get(), &srvDesc, &m_frameSrv));
}
