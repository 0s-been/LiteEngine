#pragma once

#include "DX12Common.h"
#include "GpuResource.h"

#include "Core/Math.h"

#include <string>

namespace le::renderer
{
    class DX12Device;
    class DescriptorAllocator;
    class DeferredReleaseQueue;

    // 큐브맵 스카이박스 패스: 오브젝트를 그린 뒤, 아무것도 없는 곳(깊이 1)에 하늘을 그린다 (Render Settings > Skybox).
    // [설계] 하늘 이미지 파일이 없어서 큐브맵 6면을 코드로 만든다 (위는 파란 하늘, 수평선은 밝게, 아래는 땅색).
    //        이미지 로더가 생기면 CreateCubemap만 바꾸면 된다. 그리는 쪽(셰이더, PSO)은 그대로다.
    class SkyboxPass
    {
    public:
        SkyboxPass(DX12Device& device, DescriptorAllocator& srvAllocator, DeferredReleaseQueue& deferredRelease);

        SkyboxPass(const SkyboxPass&) = delete;
        SkyboxPass& operator=(const SkyboxPass&) = delete;

        // shaderDirectory: Skybox.hlsl이 있는 폴더 (끝에 \ 포함)
        bool Init(const std::wstring& shaderDirectory);
        void Shutdown();

        // view: 카메라 뷰 행렬 (이동은 여기서 뺀다), projection: 카메라 투영 행렬
        // [주의] 씬 뷰의 컬러 + 깊이가 묶인 상태에서, 오브젝트를 다 그린 다음에 부른다
        //        첫 호출에서 큐브맵을 올리는 복사 명령도 같이 기록한다
        // msaa: 씬 뷰를 4x MSAA로 그리는 중이면 true (PSO의 샘플 수를 맞춘다)
        // gammaCorrection: 큐브맵 색(sRGB)을 선형으로 바꿔서 쓸지 (톤 매핑 패스가 마지막에 다시 sRGB로 바꾼다)
        void Draw(ID3D12GraphicsCommandList* commandList, const core::Mat4& view, const core::Mat4& projection,
                  bool msaa, bool gammaCorrection);

    private:
        bool CreateRootSignature();
        bool CreatePipelineState(const std::wstring& shaderDirectory);
        bool CreateCubemap(ID3D12GraphicsCommandList* commandList);

        DX12Device& m_device;
        DescriptorAllocator& m_srvAllocator;
        DeferredReleaseQueue& m_deferredRelease;
        ComPtr<ID3D12RootSignature> m_rootSignature;
        ComPtr<ID3D12PipelineState> m_pipelineState[2]; // [0] 1x, [1] 4x MSAA
        GpuResource m_cubemap;
        uint32_t m_srvIndex;
        bool m_hasSrv;
        bool m_cubemapFailed; // 만들기에 실패하면 매 프레임 다시 시도하지 않는다
    };
}
