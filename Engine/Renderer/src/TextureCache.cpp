#include "TextureCache.h"

#include "DX12Device.h"
#include "DeferredReleaseQueue.h"
#include "DescriptorAllocator.h"
#include "SrgbAverage.h"
#include "TextureLoader.h"

#include "Core/Log.h"

#include <d3dx12.h>

#include <cmath>

namespace le::renderer
{
    // scene::NormalMap 순서와 같다. 0번(None)은 파일 없이 평평한 노멀을 만든다
    static const wchar_t* kNormalMapFiles[] = { nullptr, L"normal_tiles.png", L"normal_bricks.png", L"normal_bumps.png" };
    static_assert(sizeof(kNormalMapFiles) / sizeof(kNormalMapFiles[0]) == static_cast<size_t>(scene::NormalMap::Count),
                  "scene::NormalMap을 추가하면 kNormalMapFiles에도 파일 이름을 추가해야 한다");
    static const wchar_t* kAlbedoMapFiles[] = { nullptr, L"albedo_tiles.png", L"albedo_bricks.png", L"albedo_bumps.png" };
    static_assert(sizeof(kAlbedoMapFiles) / sizeof(kAlbedoMapFiles[0]) == static_cast<size_t>(scene::AlbedoMap::Count),
                  "scene::AlbedoMap을 추가하면 kAlbedoMapFiles에도 파일 이름을 추가해야 한다");

    // 밉맵 단계 수의 최대값 (256 x 256이면 9단계면 충분하다)
    const uint32_t kMaxMipLevels = 12;

    // 0 ~ 255 색 → -1 ~ 1 노멀 성분
    static float ToSigned(uint8_t value)
    {
        return static_cast<float>(value) / 255.0f * 2.0f - 1.0f;
    }

    // -1 ~ 1 → 0 ~ 255
    static uint8_t ToUnsignedByte(float value)
    {
        float scaled = (value * 0.5f + 0.5f) * 255.0f + 0.5f;
        if (scaled < 0.0f)
        {
            scaled = 0.0f;
        }
        if (scaled > 255.0f)
        {
            scaled = 255.0f;
        }
        return static_cast<uint8_t>(scaled);
    }

    // 다음 밉 크기 (절반, 최소 1)
    static void GetNextMipSize(uint32_t sourceWidth, uint32_t sourceHeight, uint32_t& outWidth, uint32_t& outHeight)
    {
        outWidth = sourceWidth / 2;
        outHeight = sourceHeight / 2;
        if (outWidth == 0)
        {
            outWidth = 1;
        }
        if (outHeight == 0)
        {
            outHeight = 1;
        }
    }

    // 원본의 (x * 2 + dx, y * 2 + dy) 픽셀 시작 위치. 원본이 한 줄뿐이면 같은 픽셀을 다시 읽는다
    static size_t GetSourceOffset(uint32_t x, uint32_t y, uint32_t dx, uint32_t dy, uint32_t sourceWidth,
                                  uint32_t sourceHeight)
    {
        uint32_t sourceX = x * 2 + dx;
        uint32_t sourceY = y * 2 + dy;
        if (sourceX >= sourceWidth)
        {
            sourceX = sourceWidth - 1;
        }
        if (sourceY >= sourceHeight)
        {
            sourceY = sourceHeight - 1;
        }
        return (static_cast<size_t>(sourceY) * sourceWidth + sourceX) * 4;
    }

    // 색 텍스처 밉맵 한 단계 줄이기: 2 x 2 픽셀의 RGBA를 그냥 평균 낸다
    // [주의] sRGB 값을 그대로 평균 내서 작은 밉이 조금 어둡게 나올 수 있다 (하늘 큐브맵 밉과 같은 방식)
    static void MakeNextColorMip(const std::vector<uint8_t>& source, uint32_t sourceWidth, uint32_t sourceHeight,
                                 std::vector<uint8_t>& outPixels, uint32_t& outWidth, uint32_t& outHeight)
    {
        GetNextMipSize(sourceWidth, sourceHeight, outWidth, outHeight);
        outPixels.resize(static_cast<size_t>(outWidth) * outHeight * 4);
        for (uint32_t y = 0; y < outHeight; ++y)
        {
            for (uint32_t x = 0; x < outWidth; ++x)
            {
                // 1. 2 x 2 픽셀 위치
                size_t offsets[4];
                offsets[0] = GetSourceOffset(x, y, 0, 0, sourceWidth, sourceHeight);
                offsets[1] = GetSourceOffset(x, y, 1, 0, sourceWidth, sourceHeight);
                offsets[2] = GetSourceOffset(x, y, 0, 1, sourceWidth, sourceHeight);
                offsets[3] = GetSourceOffset(x, y, 1, 1, sourceWidth, sourceHeight);

                // 2. RGB는 linear로 바꿔서 평균 (sRGB 값 그대로 평균 내면 어두워진다)
                size_t outOffset = (static_cast<size_t>(y) * outWidth + x) * 4;
                for (int c = 0; c < 3; ++c)
                {
                    outPixels[outOffset + c] = AverageSrgb4(source[offsets[0] + c], source[offsets[1] + c],
                                                            source[offsets[2] + c], source[offsets[3] + c]);
                }

                // 3. 알파는 그냥 평균
                uint32_t alphaSum = 0;
                for (int i = 0; i < 4; ++i)
                {
                    alphaSum = alphaSum + source[offsets[i] + 3];
                }
                outPixels[outOffset + 3] = static_cast<uint8_t>((alphaSum + 2) / 4);
            }
        }
    }

    // 노멀맵 밉맵 한 단계 줄이기: 2 x 2 픽셀의 노멀을 평균 내고 다시 길이 1로 만든다. 알파(높이)는 그냥 평균
    // [주의] 색을 그냥 평균 내면 노멀 길이가 1보다 짧아진다. 그래서 노멀로 바꿔서 평균 낸 뒤 정규화한다
    static void MakeNextNormalMip(const std::vector<uint8_t>& source, uint32_t sourceWidth, uint32_t sourceHeight,
                                  std::vector<uint8_t>& outPixels, uint32_t& outWidth, uint32_t& outHeight)
    {
        GetNextMipSize(sourceWidth, sourceHeight, outWidth, outHeight);
        outPixels.resize(static_cast<size_t>(outWidth) * outHeight * 4);

        for (uint32_t y = 0; y < outHeight; ++y)
        {
            for (uint32_t x = 0; x < outWidth; ++x)
            {
                // 1. 원본의 2 x 2
                float sum[3] = { 0.0f, 0.0f, 0.0f };
                uint32_t heightSum = 0;
                for (uint32_t dy = 0; dy < 2; ++dy)
                {
                    for (uint32_t dx = 0; dx < 2; ++dx)
                    {
                        size_t offset = GetSourceOffset(x, y, dx, dy, sourceWidth, sourceHeight);
                        sum[0] = sum[0] + ToSigned(source[offset + 0]);
                        sum[1] = sum[1] + ToSigned(source[offset + 1]);
                        sum[2] = sum[2] + ToSigned(source[offset + 2]);
                        heightSum = heightSum + source[offset + 3];
                    }
                }

                // 2. 정규화. 거의 0이면(서로 반대 방향) 위쪽(0, 0, 1)으로
                float length = std::sqrt(sum[0] * sum[0] + sum[1] * sum[1] + sum[2] * sum[2]);
                float normal[3] = { 0.0f, 0.0f, 1.0f };
                if (length > 0.0001f)
                {
                    normal[0] = sum[0] / length;
                    normal[1] = sum[1] / length;
                    normal[2] = sum[2] / length;
                }

                size_t outOffset = (static_cast<size_t>(y) * outWidth + x) * 4;
                outPixels[outOffset + 0] = ToUnsignedByte(normal[0]);
                outPixels[outOffset + 1] = ToUnsignedByte(normal[1]);
                outPixels[outOffset + 2] = ToUnsignedByte(normal[2]);
                outPixels[outOffset + 3] = static_cast<uint8_t>((heightSum + 2) / 4);
            }
        }
    }

    TextureCache::TextureCache(DX12Device& device, DescriptorAllocator& srvAllocator,
                               DeferredReleaseQueue& deferredRelease)
        : m_device(device)
        , m_srvAllocator(srvAllocator)
        , m_deferredRelease(deferredRelease)
        , m_uploaded(false)
    {
    }

    void TextureCache::Init(const std::wstring& textureDirectory)
    {
        m_textureDirectory = textureDirectory;
    }

    void TextureCache::Shutdown()
    {
        // 렌더러가 GPU를 기다린 뒤에 부르므로 바로 해제해도 된다
        for (int i = 0; i < static_cast<int>(scene::NormalMap::Count); ++i)
        {
            ReleaseTexture(m_normalMaps[i]);
        }
        for (int i = 0; i < static_cast<int>(scene::AlbedoMap::Count); ++i)
        {
            ReleaseTexture(m_albedoMaps[i]);
        }
        m_uploaded = false;
    }

    void TextureCache::ReleaseTexture(Texture& texture)
    {
        if (texture.hasSrv)
        {
            m_srvAllocator.Free(texture.srvIndex);
            texture.hasSrv = false;
        }
        texture.resource.Release();
    }

    void TextureCache::UploadIfNeeded(ID3D12GraphicsCommandList* commandList)
    {
        if (m_uploaded)
        {
            return;
        }
        // 실패해도 다시 시도하지 않는다 (매 프레임 에러 로그가 쌓이지 않게)
        m_uploaded = true;

        // 1. 0번: 평평한 노멀 (0, 0, 1) = 색 (128, 128, 255), 높이 1(파인 곳 없음) / 흰색 알베도
        if (!CreateSolidTexture(commandList, 128, 128, 255, 255, L"NormalMap_Flat", m_normalMaps[0]))
        {
            return;
        }
        if (!CreateSolidTexture(commandList, 255, 255, 255, 255, L"AlbedoMap_White", m_albedoMaps[0]))
        {
            return;
        }

        // 2. 나머지 노멀맵: 파일에서 읽는다
        for (int i = 1; i < static_cast<int>(scene::NormalMap::Count); ++i)
        {
            std::wstring path = m_textureDirectory + kNormalMapFiles[i];
            uint32_t width = 0;
            uint32_t height = 0;
            std::vector<uint8_t> pixels;
            const char* name = scene::GetNormalMapName(static_cast<scene::NormalMap>(i));
            if (!LoadImageRgba8(path, width, height, pixels))
            {
                core::Log::Warn("노멀맵 파일이 없어서 평평한 노멀맵을 씁니다: %s", name);
                continue;
            }
            if (!CreateTexture(commandList, width, height, pixels, kNormalMapFiles[i], true, m_normalMaps[i]))
            {
                continue;
            }
            core::Log::Info("노멀맵 생성: %s (%u x %u)", name, width, height);
        }

        // 3. 알베도: 파일에서 읽는다
        for (int i = 1; i < static_cast<int>(scene::AlbedoMap::Count); ++i)
        {
            std::wstring path = m_textureDirectory + kAlbedoMapFiles[i];
            uint32_t width = 0;
            uint32_t height = 0;
            std::vector<uint8_t> pixels;
            const char* name = scene::GetAlbedoMapName(static_cast<scene::AlbedoMap>(i));
            if (!LoadImageRgba8(path, width, height, pixels))
            {
                core::Log::Warn("알베도 파일이 없어서 흰색을 씁니다: %s", name);
                continue;
            }
            if (!CreateTexture(commandList, width, height, pixels, kAlbedoMapFiles[i], false, m_albedoMaps[i]))
            {
                continue;
            }
            core::Log::Info("알베도 생성: %s (%u x %u)", name, width, height);
        }
    }

    D3D12_GPU_DESCRIPTOR_HANDLE TextureCache::GetAlbedoMapSrv(scene::AlbedoMap albedoMap) const
    {
        int index = static_cast<int>(albedoMap);
        if (index < 0 || index >= static_cast<int>(scene::AlbedoMap::Count) || !m_albedoMaps[index].hasSrv)
        {
            index = 0;
        }
        if (!m_albedoMaps[index].hasSrv)
        {
            return D3D12_GPU_DESCRIPTOR_HANDLE{};
        }
        return m_srvAllocator.GetGpuHandle(m_albedoMaps[index].srvIndex);
    }

    bool TextureCache::CreateSolidTexture(ID3D12GraphicsCommandList* commandList, uint8_t r, uint8_t g, uint8_t b,
                                          uint8_t a, const wchar_t* name, Texture& outTexture)
    {
        std::vector<uint8_t> pixel(4);
        pixel[0] = r;
        pixel[1] = g;
        pixel[2] = b;
        pixel[3] = a;
        return CreateTexture(commandList, 1, 1, pixel, name, false, outTexture);
    }

    D3D12_GPU_DESCRIPTOR_HANDLE TextureCache::GetNormalMapSrv(scene::NormalMap normalMap) const
    {
        int index = static_cast<int>(normalMap);
        if (index < 0 || index >= static_cast<int>(scene::NormalMap::Count) || !m_normalMaps[index].hasSrv)
        {
            index = 0;
        }
        // 평평한 노멀맵도 없으면(만들기 실패) ptr이 0인 핸들을 돌려준다. 그리는 쪽에서 바인딩을 건너뛴다
        if (!m_normalMaps[index].hasSrv)
        {
            return D3D12_GPU_DESCRIPTOR_HANDLE{};
        }
        return m_srvAllocator.GetGpuHandle(m_normalMaps[index].srvIndex);
    }

    bool TextureCache::CreateTexture(ID3D12GraphicsCommandList* commandList, uint32_t width, uint32_t height,
                                     const std::vector<uint8_t>& pixels, const wchar_t* name, bool isNormalMap,
                                     Texture& outTexture)
    {
        ID3D12Device* device = m_device.GetDevice();

        // 1. 밉맵 체인: 0단계는 원본, 다음 단계는 앞 단계를 절반으로 (1 x 1이 될 때까지)
        //    밉맵이 없으면 멀리 있는 바닥에서 무늬가 반짝거린다 (화면 픽셀 하나에 텍셀 여러 개가 들어가서)
        std::vector<uint8_t> mipPixels[kMaxMipLevels];
        uint32_t mipWidths[kMaxMipLevels];
        uint32_t mipHeights[kMaxMipLevels];
        mipPixels[0] = pixels;
        mipWidths[0] = width;
        mipHeights[0] = height;
        uint32_t mipCount = 1;
        while (mipCount < kMaxMipLevels && (mipWidths[mipCount - 1] > 1 || mipHeights[mipCount - 1] > 1))
        {
            if (isNormalMap)
            {
                MakeNextNormalMip(mipPixels[mipCount - 1], mipWidths[mipCount - 1], mipHeights[mipCount - 1],
                                  mipPixels[mipCount], mipWidths[mipCount], mipHeights[mipCount]);
            }
            else
            {
                MakeNextColorMip(mipPixels[mipCount - 1], mipWidths[mipCount - 1], mipHeights[mipCount - 1],
                                 mipPixels[mipCount], mipWidths[mipCount], mipHeights[mipCount]);
            }
            mipCount = mipCount + 1;
        }

        // 2. GPU 텍스처 (복사 받을 상태로 만든다)
        CD3DX12_RESOURCE_DESC textureDesc = CD3DX12_RESOURCE_DESC::Tex2D(DXGI_FORMAT_R8G8B8A8_UNORM, width, height, 1,
                                                                         static_cast<UINT16>(mipCount));
        CD3DX12_HEAP_PROPERTIES defaultHeap(D3D12_HEAP_TYPE_DEFAULT);
        ComPtr<ID3D12Resource> texture;
        HRESULT hr = device->CreateCommittedResource(&defaultHeap, D3D12_HEAP_FLAG_NONE, &textureDesc,
                                                     D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&texture));
        if (FAILED(hr))
        {
            core::Log::Error("표면 텍스처 생성 실패 (hr = 0x%08X)", static_cast<unsigned int>(hr));
            return false;
        }
        texture->SetName(name);

        // 3. 업로드 버퍼 (텍스처 줄 간격 정렬 규칙 때문에 크기는 d3dx12 함수로 구한다)
        uint64_t uploadSize = GetRequiredIntermediateSize(texture.Get(), 0, mipCount);
        CD3DX12_HEAP_PROPERTIES uploadHeap(D3D12_HEAP_TYPE_UPLOAD);
        CD3DX12_RESOURCE_DESC uploadDesc = CD3DX12_RESOURCE_DESC::Buffer(uploadSize);
        ComPtr<ID3D12Resource> uploadBuffer;
        hr = device->CreateCommittedResource(&uploadHeap, D3D12_HEAP_FLAG_NONE, &uploadDesc,
                                             D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&uploadBuffer));
        if (FAILED(hr))
        {
            core::Log::Error("표면 텍스처 업로드 버퍼 생성 실패 (hr = 0x%08X)", static_cast<unsigned int>(hr));
            return false;
        }
        uploadBuffer->SetName(L"SurfaceTextureUploadBuffer");

        // 4. 밉맵 단계마다 데이터 위치를 알려 주고 복사 명령을 기록한다
        D3D12_SUBRESOURCE_DATA subresources[kMaxMipLevels];
        for (uint32_t mip = 0; mip < mipCount; ++mip)
        {
            subresources[mip].pData = mipPixels[mip].data();
            subresources[mip].RowPitch = static_cast<LONG_PTR>(mipWidths[mip]) * 4;
            subresources[mip].SlicePitch = static_cast<LONG_PTR>(mipWidths[mip]) * mipHeights[mip] * 4;
        }
        UpdateSubresources(commandList, texture.Get(), uploadBuffer.Get(), 0, 0, mipCount, subresources);

        outTexture.resource.Attach(texture.Get(), D3D12_RESOURCE_STATE_COPY_DEST);
        outTexture.resource.Transition(commandList, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);

        // 5. 업로드 버퍼는 복사가 GPU에서 끝난 뒤에 지운다
        m_deferredRelease.ReleaseResource(uploadBuffer.Get(), m_device.GetLastSignaledValue() + 1);

        // 6. SRV
        if (!m_srvAllocator.Allocate(outTexture.srvIndex))
        {
            core::Log::Error("표면 텍스처 SRV 슬롯이 없습니다");
            return false;
        }
        outTexture.hasSrv = true;
        D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
        srvDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        srvDesc.Texture2D.MipLevels = mipCount;
        device->CreateShaderResourceView(texture.Get(), &srvDesc, m_srvAllocator.GetCpuHandle(outTexture.srvIndex));
        return true;
    }
}
