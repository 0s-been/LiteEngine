#include "TextureLoader.h"

#include "DX12Common.h"

#include "Core/Log.h"

#include <wincodec.h>

namespace le::renderer
{
    bool LoadImageRgba8(const std::wstring& filePath, uint32_t& outWidth, uint32_t& outHeight,
                        std::vector<uint8_t>& outPixels)
    {
        // 1. WIC는 COM이라 COM 초기화가 필요하다. 다른 곳에서 이미 다른 방식으로 초기화했으면
        //    RPC_E_CHANGED_MODE가 오는데, 그래도 WIC는 쓸 수 있어서 계속한다 (그때는 Uninitialize를 하지 않는다)
        HRESULT comResult = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        bool needUninitialize = SUCCEEDED(comResult);

        bool loaded = false;
        {
            // [주의] ComPtr들이 CoUninitialize 전에 해제되도록 블록 안에 둔다
            ComPtr<IWICImagingFactory> factory;
            ComPtr<IWICBitmapDecoder> decoder;
            ComPtr<IWICBitmapFrameDecode> frame;
            ComPtr<IWICFormatConverter> converter;

            HRESULT hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory));

            // 2. 파일 열기 → 첫 프레임
            if (SUCCEEDED(hr))
            {
                hr = factory->CreateDecoderFromFilename(filePath.c_str(), nullptr, GENERIC_READ,
                                                        WICDecodeMetadataCacheOnDemand, &decoder);
            }
            if (SUCCEEDED(hr))
            {
                hr = decoder->GetFrame(0, &frame);
            }

            // 3. 어떤 형식이든 RGBA 8비트로 바꾼다 (PNG가 RGB여도 A = 255가 채워진다)
            if (SUCCEEDED(hr))
            {
                hr = factory->CreateFormatConverter(&converter);
            }
            if (SUCCEEDED(hr))
            {
                hr = converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppRGBA, WICBitmapDitherTypeNone, nullptr,
                                           0.0, WICBitmapPaletteTypeCustom);
            }

            // 4. 픽셀 복사
            UINT width = 0;
            UINT height = 0;
            if (SUCCEEDED(hr))
            {
                hr = converter->GetSize(&width, &height);
            }
            if (SUCCEEDED(hr))
            {
                UINT stride = width * 4;
                outPixels.resize(static_cast<size_t>(stride) * height);
                hr = converter->CopyPixels(nullptr, stride, static_cast<UINT>(outPixels.size()), outPixels.data());
            }

            if (SUCCEEDED(hr))
            {
                outWidth = width;
                outHeight = height;
                loaded = true;
            }
            else
            {
                core::Log::Error("이미지를 읽지 못했습니다 (hr = 0x%08X)", static_cast<unsigned int>(hr));
            }
        }

        if (needUninitialize)
        {
            CoUninitialize();
        }
        return loaded;
    }
}
