#pragma once

#include "DX12Common.h"

#include <string>

namespace le::renderer
{
    class DX12Device;
    class TextureCache;

    // 루트 시그니처의 파라미터 번호. Mesh.hlsl의 register와 맞춘다
    const UINT kRootParamFrameConstants = 0;  // b0
    const UINT kRootParamObjectConstants = 1; // b1
    const UINT kRootParamInstances = 2;       // t0 (인스턴싱용 StructuredBuffer, 루트 SRV)
    const UINT kRootParamShadowMap = 3;       // t1 (섀도우맵, 디스크립터 테이블)
    const UINT kRootParamAoMap = 4;           // t2 (SSAO 결과, 디스크립터 테이블)
    const UINT kRootParamNormalMap = 5;       // t3 (노멀맵, 디스크립터 테이블. 오브젝트마다 바뀐다)
    const UINT kRootParamIrradiance = 6;      // t4 (IBL irradiance 큐브맵)
    const UINT kRootParamPrefiltered = 7;     // t5 (IBL prefiltered 큐브맵)
    const UINT kRootParamBrdfLut = 8;         // t6 (IBL BRDF LUT)
    const UINT kRootParamAlbedoMap = 9;       // t7 (알베도, 디스크립터 테이블. 오브젝트마다 바뀐다, M14)
    const UINT kRootParamLights = 10;         // t8 (점광원 / 스포트 목록, 루트 SRV, M17)
    // t9 ~ t12: G-Buffer (디퍼드 조명 패스만 읽는다, M18). 힙에서 붙어 있지 않아서 하나씩 테이블로
    const UINT kRootParamGBufferAlbedo = 11;
    const UINT kRootParamGBufferNormal = 12;
    const UINT kRootParamGBufferGeometryNormal = 13;
    const UINT kRootParamGBufferDepth = 14;
    const UINT kRootParamTileLights = 15;     // t13 (포워드+ 타일마다 빛 목록, 루트 SRV, M19)
    const UINT kRootParamCount = 16;

    // 어떤 방식으로 그릴지
    enum class ScenePipelineKind
    {
        Lit,            // 면을 채우고 방향광으로 셰이딩
        LitInstanced,   // Lit과 같지만 행렬 / 색을 인스턴스 배열(t0)에서 읽는다
        Highlight,      // 선택 하이라이트: 와이어프레임, 조명 없이 단색, 면보다 살짝 앞에 그려진다
        Transparent,    // 반투명 (M15): Lit과 같은 셰이더, 알파 블렌딩 켜고 깊이는 검사만 (쓰지 않음)
        TransparentBackFace, // 반투명의 뒷면(안쪽 면)만: Transparent와 같고 앞면을 컬링한다
        TintedGlass,         // 색 유리 반투명: 듀얼 소스 블렌딩 (뒤 색 x 통과색 + 표면 빛), 깊이는 검사만
        TintedGlassBackFace, // TintedGlass의 뒷면만
        LightIcon,           // 빛 아이콘: 면을 채우고 조명 없이 단색 (PSUnlit), 깊이 검사 / 쓰기 (M17)
        GBuffer,             // 디퍼드: 표면 정보를 G-Buffer 3장 + 깊이에 쓴다 (항상 1x, M18)
        GBufferInstanced,    // GBuffer의 인스턴싱 버전
        DeferredLighting,    // 디퍼드: 화면 전체 삼각형 하나로 G-Buffer를 읽어 조명 계산 (항상 1x, M18)
        ShadowDepth,          // 섀도우맵: 빛 시점 깊이만 쓴다 (픽셀 셰이더, 컬러 없음)
        ShadowDepthInstanced, // ShadowDepth의 인스턴싱 버전
        NormalDepth,          // 노멀 + 깊이 프리패스: 뷰 공간 노멀을 노멀 텍스처에, 깊이를 프리패스 깊이에
        NormalDepthInstanced  // NormalDepth의 인스턴싱 버전
    };

    // Bind할 때 같이 넣는 값. 루트 시그니처를 다시 지정하면 바인딩이 지워져서 Bind 안에서 다시 넣는다
    struct ScenePassBindings
    {
        uint64_t frameAddress = 0;               // b0 프레임 상수의 GPU 주소
        D3D12_GPU_DESCRIPTOR_HANDLE shadowMap = {}; // t1. ptr이 0이면 넣지 않는다 (섀도우 패스는 자기 자신을 읽지 않는다)
        D3D12_GPU_DESCRIPTOR_HANDLE aoMap = {};  // t2. ptr이 0이면 넣지 않는다 (메인 패스만 읽는다)
        bool msaa = false;                       // 씬 뷰를 4x MSAA로 그리는 중인지 (Lit / LitInstanced / Highlight만 해당)
        // 노멀맵(t3), 알베도(t7)를 오브젝트 / 묶음마다 넣을 때 쓴다. nullptr이면 넣지 않는다 (메인 패스만 읽는다)
        const TextureCache* surfaceTextures = nullptr;
        // t4 ~ t6 IBL 텍스처. ptr이 0이면 넣지 않는다 (메인 패스만 읽는다)
        D3D12_GPU_DESCRIPTOR_HANDLE irradianceMap = {};
        D3D12_GPU_DESCRIPTOR_HANDLE prefilteredMap = {};
        D3D12_GPU_DESCRIPTOR_HANDLE brdfLut = {};
        uint64_t lights = 0;                     // t8 빛 목록의 GPU 주소. 0이면 넣지 않는다 (메인 패스만 읽는다)
        // t9 ~ t12 G-Buffer. ptr이 0이면 넣지 않는다 (디퍼드 조명 패스만 읽는다)
        D3D12_GPU_DESCRIPTOR_HANDLE gBufferAlbedo = {};
        D3D12_GPU_DESCRIPTOR_HANDLE gBufferNormal = {};
        D3D12_GPU_DESCRIPTOR_HANDLE gBufferGeometryNormal = {};
        D3D12_GPU_DESCRIPTOR_HANDLE gBufferDepth = {};
        uint64_t tileLights = 0;                 // t13 타일 빛 목록의 GPU 주소. 0이면 넣지 않는다 (메인 패스만 읽는다)
    };

    // 샘플 수별 PSO 배열의 번호
    const int kPipeline1x = 0;
    const int kPipelineMsaa = 1;
    const int kPipelineSampleVariants = 2;

    // 씬 메시를 그리는 파이프라인: 셰이더 컴파일, 루트 시그니처, PSO.
    // [설계] 루트 시그니처와 셰이더 파일은 하나를 같이 쓰고, PSO만 그리는 방식별로 하나씩 둔다.
    class ScenePipeline
    {
    public:
        explicit ScenePipeline(DX12Device& device);

        ScenePipeline(const ScenePipeline&) = delete;
        ScenePipeline& operator=(const ScenePipeline&) = delete;

        // shaderDirectory: Mesh.hlsl이 있는 폴더 (끝에 \ 포함)
        bool Init(const std::wstring& shaderDirectory);
        void Shutdown();

        // 루트 시그니처, PSO, 기본 도형 종류(삼각형 목록), 프레임 상수, 섀도우맵을 커맨드 리스트에 지정한다
        void Bind(ID3D12GraphicsCommandList* commandList, ScenePipelineKind kind, const ScenePassBindings& bindings);

    private:
        bool CreateRootSignature();
        // pixelShader가 nullptr이면 깊이만 쓰는 섀도우 PSO로 만든다
        // sampleCount: 렌더 타깃의 샘플 수 (1 또는 kSceneMsaaSampleCount)
        bool CreatePipelineState(ID3DBlob* vertexShader, ID3DBlob* pixelShader, ScenePipelineKind kind,
                                 UINT sampleCount, const wchar_t* name,
                                 ComPtr<ID3D12PipelineState>& outPipelineState);

        DX12Device& m_device;
        ComPtr<ID3D12RootSignature> m_rootSignature;
        // 씬 뷰에 그리는 PSO는 1x / 4x MSAA 두 벌 (MSAA를 끄고 켤 때 다시 만들지 않으려고 처음에 다 만든다)
        ComPtr<ID3D12PipelineState> m_litPipelineState[kPipelineSampleVariants];
        ComPtr<ID3D12PipelineState> m_litInstancedPipelineState[kPipelineSampleVariants];
        ComPtr<ID3D12PipelineState> m_highlightPipelineState[kPipelineSampleVariants];
        ComPtr<ID3D12PipelineState> m_transparentPipelineState[kPipelineSampleVariants];
        ComPtr<ID3D12PipelineState> m_transparentBackFacePipelineState[kPipelineSampleVariants];
        ComPtr<ID3D12PipelineState> m_tintedGlassPipelineState[kPipelineSampleVariants];
        ComPtr<ID3D12PipelineState> m_tintedGlassBackFacePipelineState[kPipelineSampleVariants];
        ComPtr<ID3D12PipelineState> m_lightIconPipelineState[kPipelineSampleVariants];
        // 섀도우맵 / 프리패스는 항상 1x
        ComPtr<ID3D12PipelineState> m_shadowPipelineState;
        ComPtr<ID3D12PipelineState> m_shadowInstancedPipelineState;
        ComPtr<ID3D12PipelineState> m_normalPipelineState;
        ComPtr<ID3D12PipelineState> m_normalInstancedPipelineState;
        // 디퍼드 (M18): G-Buffer는 MSAA 없이 1x만
        ComPtr<ID3D12PipelineState> m_gBufferPipelineState;
        ComPtr<ID3D12PipelineState> m_gBufferInstancedPipelineState;
        ComPtr<ID3D12PipelineState> m_deferredLightingPipelineState;
    };
}
