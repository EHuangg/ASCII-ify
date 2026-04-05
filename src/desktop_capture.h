#pragma once

#include <d3d11.h>
#include <dxgi1_2.h>
#include <wrl/client.h>

struct UInt2 {
    UINT x = 0;
    UINT y = 0;
};

enum class FrameAcquireResult {
    Success,
    Timeout,
    AccessLost,
    Failure,
};

class DesktopCapture {
public:
    bool Initialize(ID3D11Device* device, IDXGIOutput1* output);
    FrameAcquireResult AcquireNextFrame(ID3D11DeviceContext* context);

    [[nodiscard]] ID3D11ShaderResourceView* GetShaderResourceView() const { return m_frameSrv.Get(); }
    [[nodiscard]] UInt2 GetFrameSize() const { return m_frameSize; }
    [[nodiscard]] bool HasFrame() const { return m_hasFrame; }

private:
    bool CreateFrameTexture(ID3D11Device* device);

    Microsoft::WRL::ComPtr<IDXGIOutput1> m_output;
    Microsoft::WRL::ComPtr<IDXGIOutputDuplication> m_duplication;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> m_frameTexture;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> m_frameSrv;
    UInt2 m_frameSize;
    bool m_hasFrame = false;
};
