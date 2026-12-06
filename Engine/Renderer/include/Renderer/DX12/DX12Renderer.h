#pragma once

#include "Renderer/IRenderer.h"

#include <cstdint>
#include <memory>
#include <string>

// [설계] d3d12.h를 include 하지 않고 전방 선언만 한다. 이 헤더를 include 하는 App도 DX12 타입은
//        ImGui 백엔드를 연결할 때만 쓴다.
struct ID3D12Device;
struct ID3D12CommandQueue;
struct ID3D12GraphicsCommandList;
struct ID3D12DescriptorHeap;

namespace le::renderer
{
    class CommandContext;
    class DX12Device;
    class DeferredReleaseQueue;
    class DebugViewPass;
    class NormalDepthPass;
    class GBufferPass;
    class GpuTimer;
    class LightCullingPass;
    class SsaoPass;
    class SkyboxPass;
    class TextureCache;
    class ShadowMapPass;
    class DescriptorAllocator;
    class FrameConstants;
    class MeshBufferCache;
    class ScenePipeline;
    class SceneViewTarget;
    class SwapChain;
    class ToneMapPass;
    class FxaaPass;
    class GpuCullingPass;
    class IblPass;
    struct FrameContext;
    struct ScenePassBindings;
    enum class ScenePipelineKind; // ScenePipeline.h (기본 int 타입이라 앞 선언이 된다)

    // IRenderer의 DX12 구현.
    // [설계] 실제 일은 src/ 안의 작은 클래스들(디바이스, 스왑체인, 커맨드 등)이 하고,
    //        DX12Renderer는 그것들을 만들고 프레임 순서대로 부르는 조율만 한다.
    //        멤버를 전방 선언한 클래스의 unique_ptr로만 들고 있어서 이 헤더에 DX12 타입이 없다.
    // [주의] 이 헤더는 App에서만 include 한다. Editor는 IRenderer만 안다.
    class DX12Renderer : public IRenderer
    {
    public:
        DX12Renderer();
        ~DX12Renderer() override;

        DX12Renderer(const DX12Renderer&) = delete;
        DX12Renderer& operator=(const DX12Renderer&) = delete;

        // shaderDirectory: Mesh.hlsl이 있는 폴더 (끝에 \ 포함)
        bool Init(void* windowHandle, uint32_t width, uint32_t height, const std::wstring& shaderDirectory);
        void Shutdown();

        void BeginFrame() override;
        void RenderScene(const scene::Scene& scene, const scene::MeshLibrary& meshes,
                         const Camera& camera, const std::vector<core::ObjectId>& selected) override;
        void ResizeSceneView(uint32_t width, uint32_t height) override;
        uint64_t GetSceneViewTextureId() const override;
        void SetSettings(const RenderSettings& settings) override;
        RenderStats GetLastStats() const override;
        void EndFrame() override;

        // 창 크기가 바뀌면 스왑체인 버퍼를 다시 만든다. 0 x 0(최소화)이면 아무것도 하지 않는다.
        void ResizeSwapChain(uint32_t width, uint32_t height);

        // GPU가 지금까지 받은 일을 모두 끝낼 때까지 기다린다
        void WaitIdle();

        // ---- ImGui DX12 백엔드 연결용 (App의 ImGuiLayer만 쓴다) ----
        ID3D12Device* GetDevice() const;
        ID3D12CommandQueue* GetCommandQueue() const;
        ID3D12GraphicsCommandList* GetCommandList() const;
        ID3D12DescriptorHeap* GetSrvHeap() const;
        uint32_t GetFrameCount() const;
        // DXGI_FORMAT 값. 헤더에 dxgi 타입을 넣지 않으려고 uint32_t로 돌려준다
        uint32_t GetBackBufferFormat() const;

        // 공유 SRV 힙에서 슬롯 하나를 빌린다. 핸들은 D3D12_CPU/GPU_DESCRIPTOR_HANDLE의 ptr 값이다.
        bool AllocateSrv(uint64_t& outCpuHandle, uint64_t& outGpuHandle);
        // GPU가 다 쓴 뒤에 돌려주도록 DeferredRelease에 넣는다
        void FreeSrv(uint64_t cpuHandle);

    private:
        // RenderScene을 나눈 단계들 (순서는 RenderScene에 적혀 있다. FrameContext는 src/FrameContext.h)
        // 카메라 행렬, 그릴 목록(컬링), 빛 행렬, 프레임 상수를 채운다. 프레임 상수를 못 올리면 false
        bool PrepareFrame(FrameContext& frame);
        // 프레임 상수 두 벌(섀도우 패스용 빛 시점, 나머지 패스용 카메라 시점)을 올린다. 업로드 영역이 모자라면 false
        bool PushFrameConstants(FrameContext& frame);
        void RenderShadowPass(FrameContext& frame);
        // GPU 컬링: 불투명 묶음을 올리고 컴퓨트 셰이더로 컬링한다 (frame.gpuCulling일 때만)
        void RunGpuCulling(FrameContext& frame);
        // GPU 컬링 결과로 불투명 묶음을 그린다 (프리패스, 메인 패스가 같이 쓴다)
        void DrawGpuCulledBatches(FrameContext& frame, ScenePipelineKind kind, const ScenePassBindings& bindings,
                                  RenderStats& stats);
        void RenderPrepass(FrameContext& frame);
        void PrepareEnvironment(FrameContext& frame);
        void RenderMainPass(FrameContext& frame);
        void RenderPostProcess(FrameContext& frame);
        void DrawHighlights(FrameContext& frame, const ScenePassBindings& bindings);
        void DrawLightIcons(FrameContext& frame, const ScenePassBindings& bindings);
        // SSAO를 돌려야 하는지 (켜져 있거나, SSAO 디버그 화면을 보는 중)
        bool NeedsSsao() const;
        // 노멀 + 깊이 프리패스가 필요한지 (SSAO, 또는 프리패스 텍스처를 보여 주는 디버그 화면)
        bool NeedsPrepass() const;
        // 이번 프레임을 디퍼드로 그리는지 (설정 + G-Buffer 준비됨, M18)
        bool UseDeferred() const;
        // 이번 프레임에 씬 뷰를 MSAA로 그리는지 (디퍼드면 끈다)
        bool UseMsaa() const;
        // 이번 프레임을 포워드+로 그리는지 (설정 + 빛 컬링 / 프리패스 준비됨, M19)
        bool UseForwardPlus() const;
        void RunLightCulling(FrameContext& frame);
        void RenderGBufferPass(FrameContext& frame);
        void DrawDeferredLighting(FrameContext& frame, const ScenePassBindings& bindings);
        // Debug View가 Final이 아니면 씬 뷰 컬러를 디버그 화면으로 덮어쓴다
        // cascadeCount: 이번 프레임 섀도우맵 장 수 (섀도우맵 보기에서 몇 장을 보여 줄지)
        void DrawDebugView(ID3D12GraphicsCommandList* commandList, const Camera& camera, uint32_t cascadeCount);

        // 선언 순서 = 생성 순서. 아래쪽이 위쪽을 참조한다
        std::unique_ptr<DX12Device> m_device;
        std::unique_ptr<DescriptorAllocator> m_rtvAllocator;
        std::unique_ptr<DescriptorAllocator> m_dsvAllocator;
        std::unique_ptr<DescriptorAllocator> m_srvAllocator;   // 셰이더에서 보이는 힙. ImGui와 공유한다
        std::unique_ptr<DeferredReleaseQueue> m_deferredRelease;
        std::unique_ptr<SwapChain> m_swapChain;
        std::unique_ptr<CommandContext> m_commands;
        std::unique_ptr<SceneViewTarget> m_sceneView;
        std::unique_ptr<FrameConstants> m_frameConstants;
        std::unique_ptr<ScenePipeline> m_pipeline;
        std::unique_ptr<DebugViewPass> m_debugViewPass;
        std::unique_ptr<NormalDepthPass> m_normalDepthPass;
        std::unique_ptr<GBufferPass> m_gBufferPass;
        std::unique_ptr<GpuTimer> m_gpuTimer;
        std::unique_ptr<LightCullingPass> m_lightCullingPass;
        std::unique_ptr<SsaoPass> m_ssaoPass;
        std::unique_ptr<ShadowMapPass> m_shadowMapPass;
        std::unique_ptr<SkyboxPass> m_skyboxPass;
        std::unique_ptr<ToneMapPass> m_toneMapPass;
        std::unique_ptr<FxaaPass> m_fxaaPass;
        std::unique_ptr<GpuCullingPass> m_gpuCullingPass;
        std::unique_ptr<IblPass> m_iblPass;
        std::unique_ptr<TextureCache> m_textureCache;
        std::unique_ptr<MeshBufferCache> m_meshCache;

        uint32_t m_frameIndex;
        RenderSettings m_settings;
        RenderStats m_stats;
        bool m_initialized;
    };
}
