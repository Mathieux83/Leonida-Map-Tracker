#include "game_capture.h"

namespace lmap {
double brightness(const Picture& p) {
    if (p.bgra.size() < 4) return 0.0;
    uint64_t sum = 0, count = 0;
    for (size_t i = 0; i + 3 < p.bgra.size(); i += 4 * 97, ++count) sum += (p.bgra[i] + p.bgra[i + 1] * 2u + p.bgra[i + 2]) / 4u;
    return static_cast<double>(sum) / static_cast<double>(count);
}
}  // namespace lmap

#ifndef _MSC_VER

namespace lmap {
std::unique_ptr<PictureSource> makeGameCapture(HWND) { return nullptr; }
std::vector<uint8_t> encodeJpeg(const Picture&, float) { return {}; }
bool decodePhoto(const std::filesystem::path&, int, Picture&) { return false; }
}  // namespace lmap

#else
#define WINRT_NO_SOURCE_LOCATION  // else the path of this file on the builder's PC, user name included, ends up in the mod
#include <unknwn.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <winrt/base.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Metadata.h>
#include <winrt/Windows.Graphics.h>
#include <winrt/Windows.Graphics.Capture.h>
#include <winrt/Windows.Graphics.DirectX.h>
#include <winrt/Windows.Graphics.DirectX.Direct3D11.h>
#include <windows.graphics.capture.interop.h>
#include <windows.graphics.directx.direct3d11.interop.h>
#include <algorithm>
#include <cstring>
#include "vicehook_dyn.h"

namespace lmap {
namespace {
using Microsoft::WRL::ComPtr;
namespace wgc = winrt::Windows::Graphics::Capture;
namespace wgd = winrt::Windows::Graphics::DirectX;

class GameCapture : public PictureSource {
public:
    ~GameCapture() override {
        try {
            if (m_session) m_session.Close();
            if (m_pool) m_pool.Close();
        } catch (...) {
        }
    }

    bool open(HWND window) {
        m_window = window;
        if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0,
                                     D3D11_SDK_VERSION, &m_device, nullptr, &m_ctx))) return false;
        ComPtr<IDXGIDevice> dxgi;
        winrt::check_hresult(m_device.As(&dxgi));
        winrt::com_ptr<::IInspectable> device;
        winrt::check_hresult(CreateDirect3D11DeviceFromDXGIDevice(dxgi.Get(), device.put()));
        m_rtDevice = device.as<wgd::Direct3D11::IDirect3DDevice>();
        auto interop = winrt::get_activation_factory<wgc::GraphicsCaptureItem, IGraphicsCaptureItemInterop>();
        winrt::check_hresult(interop->CreateForWindow(window, winrt::guid_of<ABI::Windows::Graphics::Capture::IGraphicsCaptureItem>(),
                                                      winrt::put_abi(m_item)));
        m_size = m_item.Size();
        // One buffer: Windows copies nothing more as long as it is not given back, so nothing between two pictures
        m_pool = wgc::Direct3D11CaptureFramePool::CreateFreeThreaded(m_rtDevice, kFormat, 1, m_size);
        m_session = m_pool.CreateCaptureSession(m_item);
        using Api = winrt::Windows::Foundation::Metadata::ApiInformation;
        const wchar_t* type = L"Windows.Graphics.Capture.GraphicsCaptureSession";
        if (Api::IsPropertyPresent(type, L"IsCursorCaptureEnabled")) m_session.IsCursorCaptureEnabled(false);
        m_session.IsBorderRequired(false);
        m_session.StartCapture();
        return true;
    }

    bool grab(Picture& out) override {
        try {
            return IsWindow(m_window) && !IsIconic(m_window) && take(out);
        } catch (const winrt::hresult_error&) {
            return false;
        }
    }

private:
    static constexpr auto kFormat = wgd::DirectXPixelFormat::B8G8R8A8UIntNormalized;

    bool take(Picture& out) {
        // The frame waiting in the buffer is old. Given back, the next one is of now
        if (auto old = m_pool.TryGetNextFrame()) {
            old.Close();
            m_started = true;
        }
        wgc::Direct3D11CaptureFrame frame{nullptr};
        const int tries = m_started ? 50 : 250;  // the first one takes longer
        for (int i = 0; i < tries && !(frame = m_pool.TryGetNextFrame()); ++i) Sleep(2);
        if (!frame) return false;
        m_started = true;
        const auto size = frame.ContentSize();
        if (size.Width != m_size.Width || size.Height != m_size.Height) {
            frame.Close();
            if (size.Width > 0 && size.Height > 0) {
                m_size = size;
                m_pool.Recreate(m_rtDevice, kFormat, 1, m_size);
            }
            return false;
        }
        const int h = m_size.Height & ~1;
        const int w = std::min(m_size.Width, h * 16 / 9) & ~1;
        if (w < 16 || h < 16 || !textures(w, h)) {
            frame.Close();
            return false;
        }
        auto access = frame.Surface().as<::Windows::Graphics::DirectX::Direct3D11::IDirect3DDxgiInterfaceAccess>();
        ComPtr<ID3D11Texture2D> texture;
        winrt::check_hresult(access->GetInterface(IID_PPV_ARGS(&texture)));
        const UINT left = static_cast<UINT>((m_size.Width - w) / 2);
        const D3D11_BOX middle{left, 0, 0, left + static_cast<UINT>(w), static_cast<UINT>(h), 1};
        m_ctx->CopySubresourceRegion(m_mips.Get(), 0, 0, 0, 0, texture.Get(), 0, &middle);
        frame.Close();
        m_ctx->GenerateMips(m_view.Get());
        m_ctx->CopySubresourceRegion(m_staging.Get(), 0, 0, 0, 0, m_mips.Get(), m_level, nullptr);
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if (FAILED(m_ctx->Map(m_staging.Get(), 0, D3D11_MAP_READ, 0, &mapped))) return false;
        out.w = m_texW >> m_level;
        out.h = m_texH >> m_level;
        const size_t row = static_cast<size_t>(out.w) * 4;
        out.bgra.resize(row * out.h);
        for (int y = 0; y < out.h; ++y) {
            std::memcpy(out.bgra.data() + row * y, static_cast<const uint8_t*>(mapped.pData) + static_cast<size_t>(y) * mapped.RowPitch, row);
        }
        m_ctx->Unmap(m_staging.Get(), 0);
        return true;
    }

    bool textures(int w, int h) {
        if (m_staging && w == m_texW && h == m_texH) return true;
        m_mips.Reset();
        m_staging.Reset();
        m_view.Reset();
        m_level = 0;
        while ((w >> m_level) > 1280) ++m_level;
        D3D11_TEXTURE2D_DESC td{};
        td.Width = static_cast<UINT>(w);
        td.Height = static_cast<UINT>(h);
        td.MipLevels = m_level + 1;
        td.ArraySize = 1;
        td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        td.SampleDesc.Count = 1;
        td.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        td.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;
        if (FAILED(m_device->CreateTexture2D(&td, nullptr, &m_mips))) return false;
        if (FAILED(m_device->CreateShaderResourceView(m_mips.Get(), nullptr, &m_view))) return false;
        td.Width >>= m_level;
        td.Height >>= m_level;
        td.MipLevels = 1;
        td.BindFlags = 0;
        td.MiscFlags = 0;
        td.Usage = D3D11_USAGE_STAGING;
        td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        if (FAILED(m_device->CreateTexture2D(&td, nullptr, &m_staging))) return false;
        m_texW = w;
        m_texH = h;
        return true;
    }

    HWND m_window = nullptr;
    ComPtr<ID3D11Device> m_device;
    ComPtr<ID3D11DeviceContext> m_ctx;
    wgd::Direct3D11::IDirect3DDevice m_rtDevice{nullptr};
    wgc::GraphicsCaptureItem m_item{nullptr};
    wgc::Direct3D11CaptureFramePool m_pool{nullptr};
    wgc::GraphicsCaptureSession m_session{nullptr};
    winrt::Windows::Graphics::SizeInt32 m_size{};
    bool m_started = false;
    ComPtr<ID3D11Texture2D> m_mips, m_staging;
    ComPtr<ID3D11ShaderResourceView> m_view;
    int m_texW = 0, m_texH = 0;
    UINT m_level = 0;
};
}  // namespace

std::unique_ptr<PictureSource> makeGameCapture(HWND game) {
    static int told = 0;
    static bool never = false;  // one thread only
    if (never || !game || !IsWindow(game) || IsIconic(game)) return nullptr;
    try {
        // Without that property (Windows 10) a yellow frame would stay around the game: no pictures rather
        never = !winrt::Windows::Foundation::Metadata::ApiInformation::IsPropertyPresent(L"Windows.Graphics.Capture.GraphicsCaptureSession", L"IsBorderRequired") ||
                !wgc::GraphicsCaptureSession::IsSupported();
        if (never) {
            vh::log("Survey: this Windows cannot photograph the game's window alone, positions only");
            return nullptr;
        }
        auto capture = std::make_unique<GameCapture>();
        if (capture->open(game)) return capture;
    } catch (const winrt::hresult_error& e) {
        if (told++ < 3) vh::log("Survey: the game's window cannot be photographed (0x%08X)", static_cast<unsigned>(e.code()));
    }
    return nullptr;
}

std::vector<uint8_t> encodeJpeg(const Picture& p, float quality) {
    ComPtr<IWICImagingFactory> wic;
    ComPtr<IWICBitmap> bitmap;
    ComPtr<IWICFormatConverter> converted;
    ComPtr<IStream> stream;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> frame;
    ComPtr<IPropertyBag2> options;
    if (p.w <= 0 || p.h <= 0 || p.bgra.size() < static_cast<size_t>(p.w) * p.h * 4) return {};
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))) ||
        FAILED(wic->CreateBitmapFromMemory(p.w, p.h, GUID_WICPixelFormat32bppBGR, p.w * 4, static_cast<UINT>(p.bgra.size()),
                                           const_cast<BYTE*>(p.bgra.data()), &bitmap)) ||
        FAILED(wic->CreateFormatConverter(&converted)) ||
        FAILED(converted->Initialize(bitmap.Get(), GUID_WICPixelFormat24bppBGR, WICBitmapDitherTypeNone, nullptr, 0.0,
                                     WICBitmapPaletteTypeCustom)) ||
        FAILED(CreateStreamOnHGlobal(nullptr, TRUE, &stream)) ||
        FAILED(wic->CreateEncoder(GUID_ContainerFormatJpeg, nullptr, &encoder)) ||
        FAILED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache)) ||
        FAILED(encoder->CreateNewFrame(&frame, &options))) return {};
    wchar_t name[] = L"ImageQuality";
    PROPBAG2 option{};
    option.pstrName = name;
    VARIANT value{};
    value.vt = VT_R4;
    value.fltVal = quality;
    options->Write(1, &option, &value);
    WICPixelFormatGUID format = GUID_WICPixelFormat24bppBGR;
    if (FAILED(frame->Initialize(options.Get())) || FAILED(frame->SetSize(p.w, p.h)) || FAILED(frame->SetPixelFormat(&format)) ||
        FAILED(frame->WriteSource(converted.Get(), nullptr)) || FAILED(frame->Commit()) || FAILED(encoder->Commit())) return {};
    ULARGE_INTEGER end{};
    if (FAILED(stream->Seek({}, STREAM_SEEK_CUR, &end)) || FAILED(stream->Seek({}, STREAM_SEEK_SET, nullptr))) return {};
    std::vector<uint8_t> out(static_cast<size_t>(end.QuadPart));
    ULONG got = 0;
    if (FAILED(stream->Read(out.data(), static_cast<ULONG>(out.size()), &got)) || got != out.size()) return {};
    return out;
}

bool decodePhoto(const std::filesystem::path& file, int maxWidth, Picture& out) {
    ComPtr<IWICImagingFactory> wic;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICBitmapScaler> scaler;
    ComPtr<IWICFormatConverter> converted;
    UINT w = 0, h = 0;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))) ||
        FAILED(wic->CreateDecoderFromFilename(file.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &decoder)) ||
        FAILED(decoder->GetFrame(0, &frame)) || FAILED(frame->GetSize(&w, &h)) || w == 0 || h == 0 || w > 16384 || h > 16384) return false;
    const UINT toW = std::min<UINT>(w, static_cast<UINT>(maxWidth));
    const UINT toH = std::max<UINT>(1, static_cast<UINT>(static_cast<uint64_t>(h) * toW / w));
    if (FAILED(wic->CreateBitmapScaler(&scaler)) || FAILED(scaler->Initialize(frame.Get(), toW, toH, WICBitmapInterpolationModeFant)) ||
        FAILED(wic->CreateFormatConverter(&converted)) ||
        FAILED(converted->Initialize(scaler.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0.0,
                                     WICBitmapPaletteTypeCustom))) return false;
    out.w = static_cast<int>(toW);
    out.h = static_cast<int>(toH);
    out.bgra.resize(static_cast<size_t>(toW) * toH * 4);
    return SUCCEEDED(converted->CopyPixels(nullptr, toW * 4, static_cast<UINT>(out.bgra.size()), out.bgra.data()));
}

}  // namespace lmap
#endif
