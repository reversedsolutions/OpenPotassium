/*
 * [OpenPotassium] Drawing bridge: WIC image decode -> D3D11 SRV and
 * ImGui memory-font loading.
 *
 * Origin VA : @0x1802b3230 (`create_d3d_srv_from_image_bytes`)
 *             @0x1800d01e0 (`load_imgui_font_from_memory`)
 *             @0x1802b4c90 (`defer_release_d3d_srv`, released immediately in
 *             the reconstructed build because there is no frame queue)
 * Confidence: ALTA (0.95 - WIC decoder chain, DXGI_FORMAT_R8G8B8A8_UNORM
 *             texture, shader-resource-view bind flag and font-atlas ownership
 *             verified against the B5 decompilation)
 * Pending Blocks : 0
 */

#include "../executor_types.hpp"
#include "../environment/luau_internal.hpp"

#include <d3d11.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <imgui.h>

#include <cstring>
#include <mutex>
#include <string>

namespace open_potassium::luau {

namespace {

using Microsoft::WRL::ComPtr;

bool ensure_com_initialized() {
    static std::once_flag once;
    static HRESULT result = E_FAIL;
    std::call_once(once, [] {
        result = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        // The host may already own an MTA apartment; WIC works in either.
        if (result == RPC_E_CHANGED_MODE || result == S_FALSE) {
            result = S_OK;
        }
    });
    return SUCCEEDED(result);
}

// `@0x1802a2970`: WIC decode path used by Drawing.Image and
// DrawingImmediate. The original mirrors every stage of this chain.
HRESULT decode_image_rgba(const std::string& bytes,
                          std::string& rgba,
                          UINT& width,
                          UINT& height) {
    rgba.clear();
    width = 0;
    height = 0;
    if (bytes.empty()) return E_INVALIDARG;

    ComPtr<IWICImagingFactory> factory;
    HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr,
                                  CLSCTX_INPROC_SERVER,
                                  IID_PPV_ARGS(&factory));
    if (FAILED(hr)) return hr;

    ComPtr<IWICStream> stream;
    hr = factory->CreateStream(&stream);
    if (FAILED(hr)) return hr;
    hr = stream->InitializeFromMemory(
        reinterpret_cast<BYTE*>(const_cast<char*>(bytes.data())),
        static_cast<DWORD>(bytes.size()));
    if (FAILED(hr)) return hr;

    ComPtr<IWICBitmapDecoder> decoder;
    hr = factory->CreateDecoderFromStream(
        stream.Get(), nullptr, WICDecodeMetadataCacheOnLoad, &decoder);
    if (FAILED(hr)) return hr;

    ComPtr<IWICBitmapFrameDecode> frame;
    hr = decoder->GetFrame(0, &frame);
    if (FAILED(hr)) return hr;

    ComPtr<IWICFormatConverter> converter;
    hr = factory->CreateFormatConverter(&converter);
    if (FAILED(hr)) return hr;
    hr = converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppRGBA,
                               WICBitmapDitherTypeNone, nullptr, 0.0,
                               WICBitmapPaletteTypeCustom);
    if (FAILED(hr)) return hr;

    hr = converter->GetSize(&width, &height);
    if (FAILED(hr)) return hr;
    if (width == 0 || height == 0 || width > 16384 || height > 16384) {
        return E_INVALIDARG;
    }

    const size_t stride = static_cast<size_t>(width) * 4;
    rgba.resize(stride * height);
    hr = converter->CopyPixels(nullptr, static_cast<UINT>(stride),
                               static_cast<UINT>(rgba.size()),
                               reinterpret_cast<BYTE*>(rgba.data()));
    return hr;
}

} // namespace

// @0x1802b3230: Decode image bytes through WIC and upload an immutable
// DXGI_FORMAT_R8G8B8A8_UNORM texture, returning its shader resource view.
void* create_d3d_srv_from_image_bytes(const std::string& bytes) {
    if (bytes.empty() || !g_D3DDevice) return nullptr;
    if (!ensure_com_initialized()) return nullptr;

    std::string rgba;
    UINT width = 0;
    UINT height = 0;
    if (FAILED(decode_image_rgba(bytes, rgba, width, height))) {
        return nullptr;
    }

    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = width;
    desc.Height = height;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

    D3D11_SUBRESOURCE_DATA initial{};
    initial.pSysMem = rgba.data();
    initial.SysMemPitch = static_cast<UINT>(width) * 4;
    initial.SysMemSlicePitch = static_cast<UINT>(rgba.size());

    ID3D11Texture2D* texture = nullptr;
    if (FAILED(g_D3DDevice->CreateTexture2D(&desc, &initial, &texture))) {
        return nullptr;
    }

    ID3D11ShaderResourceView* srv = nullptr;
    const HRESULT hr = g_D3DDevice->CreateShaderResourceView(
        texture, nullptr, &srv);
    texture->Release();
    return SUCCEEDED(hr) ? srv : nullptr;
}

// @0x1800d01e0: Add a TTF/OTF payload from memory to the active ImGui atlas.
// The atlas takes ownership of the copied buffer, matching the original's
// FontDataOwnedByAtlas = true configuration.
void* load_imgui_font_from_memory(const void* data, size_t size, float px_size) {
    if (!data || size == 0 || px_size <= 0.0f) return nullptr;
    if (!ImGui::GetCurrentContext()) return nullptr;

    ImGuiIO& io = ImGui::GetIO();
    const int font_size = static_cast<int>(size);
    if (font_size <= 0) return nullptr;

    void* copy = ImGui::MemAlloc(size);
    if (!copy) return nullptr;
    std::memcpy(copy, data, size);

    ImFontConfig config;
    config.FontDataOwnedByAtlas = true;
    ImFont* font = io.Fonts->AddFontFromMemoryTTF(copy, font_size, px_size,
                                                  &config);
    if (!font) {
        ImGui::MemFree(copy);
        return nullptr;
    }
    io.Fonts->Build();
    return font;
}

} // namespace open_potassium::luau
