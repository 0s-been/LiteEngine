#pragma once

#include "DX12Common.h"
#include "GpuResource.h"

#include "Core/Math.h"

#include <string>
#include <vector>

namespace le::renderer
{
    class DX12Device;
    class DescriptorAllocator;
    class DeferredReleaseQueue;

    // 큐브맵 스카이박스 패스: 오브젝트를 그린 뒤, 아무것도 없는 곳(깊이 1)에 하늘을 그린다 (Render Settings > Skybox).
    // [설계] 큐브맵 6면은 textures 폴더의 sky_px.png ~ sky_nz.png에서 읽는다 (tools/make_sky_painting.py로 만든 그림).
    //        M8에서는 이미지 로더가 없어서 코드로 그라데이션을 만들었는데, 파일이 없을 때 그 그라데이션으로 대신한다.
    //        M10에서 생긴 TextureLoader(WIC)를 써서 CreateCubemap만 바꿨다. 그리는 쪽(셰이더, PSO)은 그대로다.
    class SkyboxPass
    {
    public:
        SkyboxPass(DX12Device& device, DescriptorAllocator& srvAllocator, DeferredReleaseQueue& deferredRelease);

        SkyboxPass(const SkyboxPass&) = delete;
        SkyboxPass& operator=(const SkyboxPass&) = delete;

        // shaderDirectory: Skybox.hlsl이 있는 폴더, textureDirectory: sky_*.png가 있는 폴더 (둘 다 끝에 \ 포함)
        bool Init(const std::wstring& shaderDirectory, const std::wstring& textureDirectory);
        void Shutdown();

        // view: 카메라 뷰 행렬 (이동은 여기서 뺀다), projection: 카메라 투영 행렬
        // [주의] 씬 뷰의 컬러 + 깊이가 묶인 상태에서, 오브젝트를 다 그린 다음에 부른다
        //        첫 호출에서 큐브맵을 올리는 복사 명령도 같이 기록한다
        // msaa: 씬 뷰를 4x MSAA로 그리는 중이면 true (PSO의 샘플 수를 맞춘다)
        // gammaCorrection: 큐브맵 색(sRGB)을 선형으로 바꿔서 쓸지 (톤 매핑 패스가 마지막에 다시 sRGB로 바꾼다)
        void Draw(ID3D12GraphicsCommandList* commandList, const core::Mat4& view, const core::Mat4& projection,
                  bool msaa, bool gammaCorrection);

        // 큐브맵이 아직 없으면 만들고 올리는 복사 명령을 기록한다. 렌더 타깃을 묶기 전에 부른다 (M12: IBL 계산이 먼저 읽는다)
        // 실패하면 false (다음 프레임에 다시 시도하지 않는다)
        bool UploadIfNeeded(ID3D12GraphicsCommandList* commandList);
        // 큐브맵이 올라갔는지. 올라간 뒤에는 픽셀 셰이더와 컴퓨트 셰이더 둘 다 읽을 수 있는 상태다
        bool IsCubemapReady() const;
        D3D12_GPU_DESCRIPTOR_HANDLE GetCubemapSrv() const;
        // 한 면의 크기 (밉 0)
        uint32_t GetCubemapFaceSize() const;

    private:
        bool CreateRootSignature();
        bool CreatePipelineState(const std::wstring& shaderDirectory);
        bool CreateCubemap(ID3D12GraphicsCommandList* commandList);
        // 6면 PNG를 읽는다. 하나라도 없거나 크기가 다르면 false
        bool LoadCubemapFaces(uint32_t& outFaceSize, std::vector<uint8_t>& outPixels) const;
        // 파일이 없을 때 쓰는 그라데이션 하늘 (M8 방식)
        void MakeGradientFaces(uint32_t& outFaceSize, std::vector<uint8_t>& outPixels) const;
        // 밉 0 픽셀(6면)로 밉 체인 전체를 만든다. 결과는 면마다 [밉 0, 밉 1, ...] 순서로 붙어 있다
        static void MakeCubemapMips(uint32_t faceSize, uint32_t mipCount, const std::vector<uint8_t>& level0,
                                    std::vector<uint8_t>& outAllLevels);

        DX12Device& m_device;
        DescriptorAllocator& m_srvAllocator;
        DeferredReleaseQueue& m_deferredRelease;
        ComPtr<ID3D12RootSignature> m_rootSignature;
        ComPtr<ID3D12PipelineState> m_pipelineState[2]; // [0] 1x, [1] 4x MSAA
        GpuResource m_cubemap;
        uint32_t m_srvIndex;
        bool m_hasSrv;
        bool m_cubemapFailed; // 만들기에 실패하면 매 프레임 다시 시도하지 않는다
        uint32_t m_faceSize;
        std::wstring m_textureDirectory;
    };
}
