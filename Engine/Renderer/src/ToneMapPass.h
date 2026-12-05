#pragma once

#include "DX12Common.h"

#include <string>

namespace le::renderer
{
    class DX12Device;

    // 톤 매핑 패스: 씬 뷰의 HDR 컬러를 읽어서 표시용 텍스처(0 ~ 1, 8비트)에 쓴다.
    // 프레임의 마지막 패스다. 이 결과를 ImGui가 Scene 패널에 그린다.
    // [설계] 씬 패스들은 1보다 밝은 값을 그대로 남기고, "화면에 보이는 0 ~ 1로 줄이기"는 여기서 딱 한 번 한다.
    //        이후의 후처리(FXAA 등)도 이 패스 앞뒤에 끼운다.
    // [주의] 표시용 텍스처가 렌더 타깃으로 묶인 상태(SceneViewTarget::BeginDisplay)에서 부른다.
    //        읽는 HDR 텍스처는 PIXEL_SHADER_RESOURCE 상태여야 한다.
    class ToneMapPass
    {
    public:
        explicit ToneMapPass(DX12Device& device);

        ToneMapPass(const ToneMapPass&) = delete;
        ToneMapPass& operator=(const ToneMapPass&) = delete;

        // shaderDirectory: ToneMap.hlsl이 있는 폴더 (끝에 \ 포함)
        bool Init(const std::wstring& shaderDirectory);
        void Shutdown();

        // exposure: EV (색에 2^exposure를 곱한다). toneMapping: ACES를 쓸지 (아니면 1에서 자른다)
        // gammaCorrection: 마지막에 선형 → sRGB로 바꿀지
        // passthrough: 디버그 화면일 때 true. 노출, 톤 매핑, 감마를 건너뛰고 값을 그대로 쓴다 (깊이 같은 값을 그대로 보여 주려고)
        void Draw(ID3D12GraphicsCommandList* commandList, D3D12_GPU_DESCRIPTOR_HANDLE hdrColorSrv, float exposure,
                  bool toneMapping, bool gammaCorrection, bool passthrough);

    private:
        bool CreateRootSignature();

        DX12Device& m_device;
        ComPtr<ID3D12RootSignature> m_rootSignature;
        ComPtr<ID3D12PipelineState> m_pipelineState;
    };
}
