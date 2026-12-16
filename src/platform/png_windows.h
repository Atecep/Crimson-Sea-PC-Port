#pragma once

// The SDK exposes app::DecodePng only on Linux. Use the same straight RGBA8
// format for controller icons with the Windows Imaging Component.
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <cstdint>
#include <filesystem>
#include <vector>

namespace app {
inline bool DecodePng(const std::filesystem::path& path, std::vector<uint8_t>& rgba,
                      uint32_t& width, uint32_t& height) {
    using Microsoft::WRL::ComPtr;
    struct Apartment {
        HRESULT result = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        ~Apartment() { if (SUCCEEDED(result)) CoUninitialize(); }
    } apartment;
    if (FAILED(apartment.result) && apartment.result != RPC_E_CHANGED_MODE) return false;

    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICBitmapSource> pixels;
    UINT w = 0, h = 0;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                IID_PPV_ARGS(&factory))) ||
        FAILED(factory->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ,
                                                   WICDecodeMetadataCacheOnLoad, &decoder)) ||
        FAILED(decoder->GetFrame(0, &frame)) ||
        FAILED(WICConvertBitmapSource(GUID_WICPixelFormat32bppRGBA, frame.Get(), &pixels)) ||
        FAILED(pixels->GetSize(&w, &h)) || !w || !h || uint64_t(w) * h > UINT32_MAX / 4)
        return false;
    rgba.resize(size_t(w) * h * 4);
    if (FAILED(pixels->CopyPixels(nullptr, w * 4, UINT(rgba.size()), rgba.data()))) return false;
    width = w;
    height = h;
    return true;
}
}  // namespace app
