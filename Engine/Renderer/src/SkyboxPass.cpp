#include "SkyboxPass.h"

#include "DX12Device.h"
#include "DeferredReleaseQueue.h"
#include "DescriptorAllocator.h"
#include "ShaderCompiler.h"
#include "SrgbAverage.h"
#include "TextureLoader.h"

#include "Core/Log.h"

#include <d3dx12.h>

#include <cmath>
#include <vector>

namespace le::renderer
{
    const wchar_t* kSkyboxShaderFileName = L"Skybox.hlsl";

    // 루트 시그니처 파라미터 번호. Skybox.hlsl의 register와 맞춘다
    const UINT kSkyRootParamConstants = 0; // b0: 이동을 뺀 view * projection 16개 + gammaCorrection 1개 (루트 상수)
    const UINT kSkyRootParamCubemap = 1;   // t0: 큐브맵 (디스크립터 테이블)
    const UINT kSkyMatrixConstantCount = 16;
    const UINT kSkyConstantCount = kSkyMatrixConstantCount + 1;

    // 파일이 없을 때 만드는 그라데이션 큐브맵 한 면의 크기(픽셀). 색이 부드럽게 바뀌기만 해서 작아도 된다
    const uint32_t kGradientFaceSize = 128;
    const uint32_t kCubemapFaceCount = 6;
    // 큐브맵 면 파일 이름. 순서는 D3D 큐브맵 면 순서(+X, -X, +Y, -Y, +Z, -Z)
    const wchar_t* kCubemapFaceFiles[kCubemapFaceCount] = { L"sky_px.png", L"sky_nx.png", L"sky_py.png",
                                                            L"sky_ny.png", L"sky_pz.png", L"sky_nz.png" };

    // 하늘 색 (0 ~ 1)
    const float kZenithColor[3] = { 0.18f, 0.36f, 0.70f };  // 바로 위
    const float kHorizonColor[3] = { 0.72f, 0.80f, 0.90f }; // 수평선
    const float kGroundColor[3] = { 0.30f, 0.27f, 0.24f };  // 수평선 아래

    // a와 b를 t(0 ~ 1)만큼 섞는다
    static float Lerp(float a, float b, float t)
    {
        return a + (b - a) * t;
    }

    static uint8_t ToByte(float value)
    {
        if (value < 0.0f)
        {
            value = 0.0f;
        }
        if (value > 1.0f)
        {
            value = 1.0f;
        }
        return static_cast<uint8_t>(value * 255.0f + 0.5f);
    }

    // 큐브맵 면(face)의 픽셀 (u, v)가 가리키는 방향. u, v는 -1 ~ 1 (u는 오른쪽, v는 아래로 커진다)
    // 면 순서와 축은 D3D 큐브맵 규칙을 따른다: +X, -X, +Y, -Y, +Z, -Z
    static core::Vec3 GetCubemapDirection(uint32_t face, float u, float v)
    {
        if (face == 0)
        {
            return core::Vec3(1.0f, -v, -u);
        }
        if (face == 1)
        {
            return core::Vec3(-1.0f, -v, u);
        }
        if (face == 2)
        {
            return core::Vec3(u, 1.0f, v);
        }
        if (face == 3)
        {
            return core::Vec3(u, -1.0f, -v);
        }
        if (face == 4)
        {
            return core::Vec3(u, -v, 1.0f);
        }
        return core::Vec3(-u, -v, -1.0f);
    }

    // 방향의 높이(y)로 하늘 색을 정한다
    static void GetSkyColor(const core::Vec3& direction, float outColor[3])
    {
        float height = core::Normalize(direction).y;
        for (int c = 0; c < 3; ++c)
        {
            if (height >= 0.0f)
            {
                // 위쪽: 수평선 → 꼭대기. 제곱근을 써서 수평선 근처의 밝은 띠를 좁게 만든다
                outColor[c] = Lerp(kHorizonColor[c], kZenithColor[c], std::sqrt(height));
            }
            else
            {
                // 아래쪽: 수평선에서 조금만 내려가도 땅색이 되게 한다
                float t = -height * 4.0f;
                if (t > 1.0f)
                {
                    t = 1.0f;
                }
                outColor[c] = Lerp(kHorizonColor[c], kGroundColor[c], t);
            }
        }
    }

    SkyboxPass::SkyboxPass(DX12Device& device, DescriptorAllocator& srvAllocator, DeferredReleaseQueue& deferredRelease)
        : m_device(device)
        , m_srvAllocator(srvAllocator)
        , m_deferredRelease(deferredRelease)
        , m_srvIndex(0)
        , m_hasSrv(false)
        , m_cubemapFailed(false)
        , m_faceSize(0)
    {
    }

    bool SkyboxPass::Init(const std::wstring& shaderDirectory, const std::wstring& textureDirectory)
    {
        m_textureDirectory = textureDirectory;
        if (!CreateRootSignature())
        {
            return false;
        }
        if (!CreatePipelineState(shaderDirectory))
        {
            return false;
        }
        core::Log::Info("스카이박스 패스 생성 완료");
        return true;
    }

    void SkyboxPass::Shutdown()
    {
        // 렌더러가 GPU를 기다린 뒤에 부르므로 바로 해제해도 된다
        if (m_hasSrv)
        {
            m_srvAllocator.Free(m_srvIndex);
            m_hasSrv = false;
        }
        m_cubemap.Release();
        m_pipelineState[0].Reset();
        m_pipelineState[1].Reset();
        m_rootSignature.Reset();
    }

    void SkyboxPass::Draw(ID3D12GraphicsCommandList* commandList, const core::Mat4& view, const core::Mat4& projection,
                          bool msaa, bool gammaCorrection)
    {
        // 1. 큐브맵이 아직 없으면 만든다 (보통은 RenderScene이 먼저 UploadIfNeeded를 불러서 이미 있다)
        if (!UploadIfNeeded(commandList))
        {
            return;
        }

        // 2. 카메라가 움직여도 하늘이 따라오게 뷰 행렬에서 이동(4행)을 뺀다. 회전만 남는다
        core::Mat4 rotationOnlyView = view;
        rotationOnlyView.m[3][0] = 0.0f;
        rotationOnlyView.m[3][1] = 0.0f;
        rotationOnlyView.m[3][2] = 0.0f;
        core::Mat4 skyViewProjection = core::Mat4::Transpose(rotationOnlyView * projection);

        // 3. 그리기: 정점 버퍼 없이 큐브 정점 36개 (셰이더가 SV_VertexID로 만든다)
        commandList->SetGraphicsRootSignature(m_rootSignature.Get());
        if (msaa)
        {
            commandList->SetPipelineState(m_pipelineState[1].Get());
        }
        else
        {
            commandList->SetPipelineState(m_pipelineState[0].Get());
        }
        float gammaFlag = gammaCorrection ? 1.0f : 0.0f;
        commandList->SetGraphicsRoot32BitConstants(kSkyRootParamConstants, kSkyMatrixConstantCount,
                                                   &skyViewProjection.m[0][0], 0);
        // 행렬 다음 자리(17번째 값)에 감마 플래그
        commandList->SetGraphicsRoot32BitConstants(kSkyRootParamConstants, 1, &gammaFlag, kSkyMatrixConstantCount);
        commandList->SetGraphicsRootDescriptorTable(kSkyRootParamCubemap, m_srvAllocator.GetGpuHandle(m_srvIndex));
        commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        commandList->DrawInstanced(36, 1, 0, 0);
    }

    bool SkyboxPass::CreateRootSignature()
    {
        // 큐브맵은 선형 필터로 읽어서 픽셀 경계가 보이지 않게 한다 (정적 샘플러 s0)
        CD3DX12_DESCRIPTOR_RANGE cubemapRange;
        cubemapRange.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0);

        CD3DX12_ROOT_PARAMETER parameters[2];
        // 행렬은 VS가, 감마 플래그는 PS가 읽어서 양쪽에서 보이게 한다
        parameters[kSkyRootParamConstants].InitAsConstants(kSkyConstantCount, 0, 0, D3D12_SHADER_VISIBILITY_ALL);
        parameters[kSkyRootParamCubemap].InitAsDescriptorTable(1, &cubemapRange, D3D12_SHADER_VISIBILITY_PIXEL);

        CD3DX12_STATIC_SAMPLER_DESC sampler(0, D3D12_FILTER_MIN_MAG_MIP_LINEAR,
                                            D3D12_TEXTURE_ADDRESS_MODE_CLAMP, D3D12_TEXTURE_ADDRESS_MODE_CLAMP,
                                            D3D12_TEXTURE_ADDRESS_MODE_CLAMP);
        sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

        CD3DX12_ROOT_SIGNATURE_DESC desc;
        desc.Init(2, parameters, 1, &sampler, D3D12_ROOT_SIGNATURE_FLAG_NONE);

        ComPtr<ID3DBlob> serialized;
        ComPtr<ID3DBlob> errors;
        HRESULT hr = D3D12SerializeRootSignature(&desc, D3D_ROOT_SIGNATURE_VERSION_1, &serialized, &errors);
        if (FAILED(hr))
        {
            if (errors != nullptr)
            {
                core::Log::Error("스카이박스 루트 시그니처 직렬화 실패: %s",
                                 static_cast<const char*>(errors->GetBufferPointer()));
            }
            return false;
        }

        LE_HR(m_device.GetDevice()->CreateRootSignature(0, serialized->GetBufferPointer(), serialized->GetBufferSize(),
                                                       IID_PPV_ARGS(&m_rootSignature)));
        m_rootSignature->SetName(L"SkyboxRootSignature");
        return true;
    }

    bool SkyboxPass::CreatePipelineState(const std::wstring& shaderDirectory)
    {
        // 1. 셰이더
        std::wstring shaderPath = shaderDirectory + kSkyboxShaderFileName;
        ComPtr<ID3DBlob> vertexShader;
        ComPtr<ID3DBlob> pixelShader;
        if (!CompileShaderFromFile(shaderPath, "VSSkybox", "vs_5_1", vertexShader))
        {
            return false;
        }
        if (!CompileShaderFromFile(shaderPath, "PSSkybox", "ps_5_1", pixelShader))
        {
            return false;
        }

        // 2. 카메라가 큐브 안에 있어서 안쪽 면을 봐야 한다. 감기 순서를 신경 쓰지 않으려고 컬링을 끈다
        CD3DX12_RASTERIZER_DESC rasterizer(D3D12_DEFAULT);
        rasterizer.CullMode = D3D12_CULL_MODE_NONE;

        // 3. 하늘의 깊이는 셰이더에서 항상 1(가장 먼 곳)로 만든다.
        //    LESS_EQUAL이면 아무것도 안 그려진 곳(깊이 1)에만 그려지고, 오브젝트 뒤로 숨는다. 깊이는 쓰지 않는다
        CD3DX12_DEPTH_STENCIL_DESC depthStencil(D3D12_DEFAULT);
        depthStencil.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
        depthStencil.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;

        D3D12_GRAPHICS_PIPELINE_STATE_DESC desc = {};
        desc.pRootSignature = m_rootSignature.Get();
        desc.VS = CD3DX12_SHADER_BYTECODE(vertexShader.Get());
        desc.PS = CD3DX12_SHADER_BYTECODE(pixelShader.Get());
        desc.InputLayout.pInputElementDescs = nullptr;
        desc.InputLayout.NumElements = 0;
        desc.RasterizerState = rasterizer;
        desc.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);
        desc.DepthStencilState = depthStencil;
        desc.SampleMask = UINT_MAX;
        desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        desc.NumRenderTargets = 1;
        desc.RTVFormats[0] = kSceneColorFormat;
        desc.DSVFormat = kSceneDepthFormat;

        // 씬 뷰가 1x일 때와 4x MSAA일 때 PSO를 하나씩 (샘플 수만 다르다)
        UINT sampleCounts[2] = { 1, kSceneMsaaSampleCount };
        for (int i = 0; i < 2; ++i)
        {
            desc.SampleDesc.Count = sampleCounts[i];
            HRESULT hr = m_device.GetDevice()->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&m_pipelineState[i]));
            if (FAILED(hr))
            {
                core::Log::Error("스카이박스 PSO 생성 실패 (hr = 0x%08X)", static_cast<unsigned int>(hr));
                return false;
            }
            m_pipelineState[i]->SetName(L"SkyboxPSO");
        }
        return true;
    }

    bool SkyboxPass::CreateCubemap(ID3D12GraphicsCommandList* commandList)
    {
        ID3D12Device* device = m_device.GetDevice();

        // 1. 6면의 픽셀 (RGBA 8비트, 면 6개를 이어 붙인 배열). 파일이 없으면 그라데이션으로 대신한다
        uint32_t faceSize = 0;
        std::vector<uint8_t> pixels;
        if (!LoadCubemapFaces(faceSize, pixels))
        {
            core::Log::Warn("하늘 이미지(sky_*.png)를 읽지 못해서 그라데이션 하늘을 씁니다");
            MakeGradientFaces(faceSize, pixels);
        }

        // 1-1. 밉맵: 512 → 256 → ... → 1. IBL 반사 계산이 거친 면에서 흐린 하늘(작은 밉)을 읽는다 (M12)
        uint32_t mipCount = 1;
        uint32_t mipSize = faceSize;
        while (mipSize > 1)
        {
            mipSize = mipSize / 2;
            mipCount = mipCount + 1;
        }
        std::vector<uint8_t> allLevels;
        MakeCubemapMips(faceSize, mipCount, pixels, allLevels);

        // 2. GPU 텍스처: 배열 크기 6인 2D 텍스처를 만들고, SRV에서 큐브로 본다
        CD3DX12_RESOURCE_DESC textureDesc = CD3DX12_RESOURCE_DESC::Tex2D(
            DXGI_FORMAT_R8G8B8A8_UNORM, faceSize, faceSize, kCubemapFaceCount, static_cast<UINT16>(mipCount));
        CD3DX12_HEAP_PROPERTIES defaultHeap(D3D12_HEAP_TYPE_DEFAULT);
        ComPtr<ID3D12Resource> texture;
        HRESULT hr = device->CreateCommittedResource(&defaultHeap, D3D12_HEAP_FLAG_NONE, &textureDesc,
                                                     D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&texture));
        if (FAILED(hr))
        {
            core::Log::Error("스카이박스 큐브맵 생성 실패 (hr = 0x%08X)", static_cast<unsigned int>(hr));
            return false;
        }
        texture->SetName(L"SkyboxCubemap");

        // 3. 업로드 버퍼. 텍스처는 줄 간격 정렬 규칙이 있어서 필요한 크기를 d3dx12 함수로 구한다
        uint32_t subresourceCount = kCubemapFaceCount * mipCount;
        uint64_t uploadSize = GetRequiredIntermediateSize(texture.Get(), 0, subresourceCount);
        CD3DX12_HEAP_PROPERTIES uploadHeap(D3D12_HEAP_TYPE_UPLOAD);
        CD3DX12_RESOURCE_DESC uploadDesc = CD3DX12_RESOURCE_DESC::Buffer(uploadSize);
        ComPtr<ID3D12Resource> uploadBuffer;
        hr = device->CreateCommittedResource(&uploadHeap, D3D12_HEAP_FLAG_NONE, &uploadDesc,
                                             D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&uploadBuffer));
        if (FAILED(hr))
        {
            core::Log::Error("스카이박스 업로드 버퍼 생성 실패 (hr = 0x%08X)", static_cast<unsigned int>(hr));
            return false;
        }
        uploadBuffer->SetName(L"SkyboxUploadBuffer");

        // 4. 서브리소스(면 x 밉)마다 데이터 위치를 알려 주고 복사 명령을 기록한다
        //    서브리소스 번호 = 밉 + 면 x 밉 개수 (D3D 규칙). allLevels도 면마다 [밉 0, 밉 1, ...] 순서라서 차례대로 맞는다
        std::vector<D3D12_SUBRESOURCE_DATA> subresources(subresourceCount);
        size_t offset = 0;
        for (uint32_t face = 0; face < kCubemapFaceCount; ++face)
        {
            uint32_t size = faceSize;
            for (uint32_t mip = 0; mip < mipCount; ++mip)
            {
                D3D12_SUBRESOURCE_DATA& data = subresources[mip + face * mipCount];
                data.pData = allLevels.data() + offset;
                data.RowPitch = static_cast<LONG_PTR>(size) * 4;
                data.SlicePitch = static_cast<LONG_PTR>(size) * size * 4;
                offset = offset + static_cast<size_t>(size) * size * 4;
                if (size > 1)
                {
                    size = size / 2;
                }
            }
        }
        UpdateSubresources(commandList, texture.Get(), uploadBuffer.Get(), 0, 0, subresourceCount,
                           subresources.data());

        m_cubemap.Attach(texture.Get(), D3D12_RESOURCE_STATE_COPY_DEST);
        // 하늘 그리기(픽셀 셰이더)와 IBL 계산(컴퓨트 셰이더)이 둘 다 읽어서 두 상태를 같이 켠다
        m_cubemap.Transition(commandList, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE |
                                              D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);

        // 5. 업로드 버퍼는 복사가 GPU에서 끝난 뒤에 지운다
        uint64_t fenceValue = m_device.GetLastSignaledValue() + 1;
        m_deferredRelease.ReleaseResource(uploadBuffer.Get(), fenceValue);

        // 6. 큐브 SRV
        if (!m_srvAllocator.Allocate(m_srvIndex))
        {
            core::Log::Error("스카이박스 SRV 슬롯이 없습니다");
            return false;
        }
        m_hasSrv = true;
        D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
        srvDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURECUBE;
        srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        srvDesc.TextureCube.MipLevels = mipCount;
        device->CreateShaderResourceView(m_cubemap.Get(), &srvDesc, m_srvAllocator.GetCpuHandle(m_srvIndex));

        m_faceSize = faceSize;
        core::Log::Info("스카이박스 큐브맵 생성: 면 %u x %u, 6면, 밉 %u단계", faceSize, faceSize, mipCount);
        return true;
    }

    bool SkyboxPass::UploadIfNeeded(ID3D12GraphicsCommandList* commandList)
    {
        if (m_cubemap.IsValid())
        {
            return true;
        }
        if (m_cubemapFailed)
        {
            return false;
        }
        if (!CreateCubemap(commandList))
        {
            m_cubemapFailed = true;
            return false;
        }
        return true;
    }

    bool SkyboxPass::IsCubemapReady() const
    {
        return m_cubemap.IsValid() && m_hasSrv;
    }

    D3D12_GPU_DESCRIPTOR_HANDLE SkyboxPass::GetCubemapSrv() const
    {
        return m_srvAllocator.GetGpuHandle(m_srvIndex);
    }

    uint32_t SkyboxPass::GetCubemapFaceSize() const
    {
        return m_faceSize;
    }

    void SkyboxPass::MakeCubemapMips(uint32_t faceSize, uint32_t mipCount, const std::vector<uint8_t>& level0,
                                     std::vector<uint8_t>& outAllLevels)
    {
        outAllLevels.clear();
        size_t level0FaceBytes = static_cast<size_t>(faceSize) * faceSize * 4;
        for (uint32_t face = 0; face < kCubemapFaceCount; ++face)
        {
            // 1. 밉 0은 그대로 복사
            std::vector<uint8_t> previous(level0.begin() + face * level0FaceBytes,
                                          level0.begin() + (face + 1) * level0FaceBytes);
            for (size_t i = 0; i < previous.size(); ++i)
            {
                outAllLevels.push_back(previous[i]);
            }

            // 2. 밉 1부터: 앞 단계의 2 x 2 픽셀 평균 (면 경계는 넘지 않아서 큐브 모서리가 아주 조금 다를 수 있다)
            //    RGB는 linear로 바꿔서 평균 낸다 (AverageSrgb4). 알파는 그냥 평균
            uint32_t previousSize = faceSize;
            for (uint32_t mip = 1; mip < mipCount; ++mip)
            {
                uint32_t size = previousSize / 2;
                std::vector<uint8_t> current(static_cast<size_t>(size) * size * 4);
                for (uint32_t y = 0; y < size; ++y)
                {
                    for (uint32_t x = 0; x < size; ++x)
                    {
                        for (uint32_t c = 0; c < 4; ++c)
                        {
                            uint8_t topLeft = previous[((y * 2) * previousSize + (x * 2)) * 4 + c];
                            uint8_t topRight = previous[((y * 2) * previousSize + (x * 2 + 1)) * 4 + c];
                            uint8_t bottomLeft = previous[((y * 2 + 1) * previousSize + (x * 2)) * 4 + c];
                            uint8_t bottomRight = previous[((y * 2 + 1) * previousSize + (x * 2 + 1)) * 4 + c];
                            size_t outIndex = (static_cast<size_t>(y) * size + x) * 4 + c;
                            if (c < 3)
                            {
                                current[outIndex] = AverageSrgb4(topLeft, topRight, bottomLeft, bottomRight);
                            }
                            else
                            {
                                uint32_t sum = topLeft + topRight + bottomLeft + bottomRight;
                                current[outIndex] = static_cast<uint8_t>((sum + 2) / 4);
                            }
                        }
                    }
                }
                for (size_t i = 0; i < current.size(); ++i)
                {
                    outAllLevels.push_back(current[i]);
                }
                previous = current;
                previousSize = size;
            }
        }
    }

    bool SkyboxPass::LoadCubemapFaces(uint32_t& outFaceSize, std::vector<uint8_t>& outPixels) const
    {
        outFaceSize = 0;
        outPixels.clear();
        for (uint32_t face = 0; face < kCubemapFaceCount; ++face)
        {
            // 1. 면 하나 읽기
            std::wstring path = m_textureDirectory + kCubemapFaceFiles[face];
            uint32_t width = 0;
            uint32_t height = 0;
            std::vector<uint8_t> facePixels;
            if (!LoadImageRgba8(path, width, height, facePixels))
            {
                return false;
            }

            // 2. 큐브맵 면은 정사각형이고 6면 크기가 같아야 한다
            if (width != height)
            {
                core::Log::Warn("하늘 이미지가 정사각형이 아닙니다 (%u x %u)", width, height);
                return false;
            }
            if (face == 0)
            {
                outFaceSize = width;
            }
            else if (width != outFaceSize)
            {
                core::Log::Warn("하늘 이미지 6장의 크기가 다릅니다 (%u, %u)", outFaceSize, width);
                return false;
            }

            // 3. 뒤에 이어 붙이기
            for (size_t i = 0; i < facePixels.size(); ++i)
            {
                outPixels.push_back(facePixels[i]);
            }
        }
        return true;
    }

    void SkyboxPass::MakeGradientFaces(uint32_t& outFaceSize, std::vector<uint8_t>& outPixels) const
    {
        outFaceSize = kGradientFaceSize;
        uint32_t pixelsPerFace = kGradientFaceSize * kGradientFaceSize;
        outPixels.assign(static_cast<size_t>(pixelsPerFace) * kCubemapFaceCount * 4, 0);
        for (uint32_t face = 0; face < kCubemapFaceCount; ++face)
        {
            for (uint32_t y = 0; y < kGradientFaceSize; ++y)
            {
                for (uint32_t x = 0; x < kGradientFaceSize; ++x)
                {
                    // 픽셀 중심을 -1 ~ 1로
                    float u = (static_cast<float>(x) + 0.5f) / static_cast<float>(kGradientFaceSize) * 2.0f - 1.0f;
                    float v = (static_cast<float>(y) + 0.5f) / static_cast<float>(kGradientFaceSize) * 2.0f - 1.0f;
                    float color[3];
                    GetSkyColor(GetCubemapDirection(face, u, v), color);

                    size_t offset = (static_cast<size_t>(face) * pixelsPerFace + y * kGradientFaceSize + x) * 4;
                    outPixels[offset + 0] = ToByte(color[0]);
                    outPixels[offset + 1] = ToByte(color[1]);
                    outPixels[offset + 2] = ToByte(color[2]);
                    outPixels[offset + 3] = 255;
                }
            }
        }
    }
}
