#include "Renderer/DX12/DX12Renderer.h"

#include "CommandContext.h"
#include "DX12Device.h"
#include "DeferredReleaseQueue.h"
#include "DebugViewPass.h"
#include "DescriptorAllocator.h"
#include "FrameContext.h"
#include "IblPass.h"
#include "FrameConstants.h"
#include "MeshBufferCache.h"
#include "NormalDepthPass.h"
#include "GBufferPass.h"
#include "GpuTimer.h"
#include "LightCullingPass.h"
#include "SsaoPass.h"
#include "TextureCache.h"
#include "SceneDrawing.h"
#include "ScenePipeline.h"
#include "SceneViewTarget.h"
#include "ShadowMapPass.h"
#include "ShadowCascades.h"
#include "SkyboxPass.h"
#include "ShaderConstants.h"
#include "SwapChain.h"
#include "ToneMapPass.h"
#include "FxaaPass.h"
#include "GpuCullingPass.h"

#include "Core/Assert.h"
#include "Core/Frustum.h"
#include "Core/Log.h"
#include "Scene/MeshLibrary.h"
#include "Scene/Scene.h"

namespace le::renderer
{
    const uint32_t kRtvHeapCapacity = 16;
    const uint32_t kDsvHeapCapacity = 8; // 씬 뷰, 섀도우맵, 프리패스 깊이, MSAA 깊이 + 여유
    const uint32_t kSrvHeapCapacity = 256;
    const float kBackBufferClearColor[4] = { 0.10f, 0.10f, 0.12f, 1.0f };
    // 한 프레임에 쓸 업로드 영역 크기. 오브젝트 상수(256바이트 단위)와 인스턴스 배열이 같이 쓴다. 인스턴싱을 끄고 오브젝트 약 4000개까지 들어간다
    const uint32_t kConstantBytesPerFrame = 1024 * 1024;
    // 깊이맵 보기에서 이 거리(월드 단위)부터 흰색. 기본 씬과 Test Grid가 잘 보이는 값으로 정했다
    const float kDepthViewMaxDistance = 30.0f;

    // 조명: ambient 밝기 (빛 방향은 RenderSettings의 lightYaw / lightPitch)
    const float kAmbient = 0.2f;
    // 그림자 비교 위치를 노멀 방향으로 미는 거리 (섀도우맵 텍셀 몇 개 크기만큼). 화면을 보면서 정했다
    const float kShadowNormalOffsetTexels = 1.5f;
    // CSM 구간 수 (섀도우맵 배열 장 수 kMaxShadowCascades까지)
    const uint32_t kShadowCascadeCount = 3;
    // 선택 하이라이트 색 (주황)
    const scene::Color kHighlightColor = { 1.0f, 0.6f, 0.1f, 1.0f };

    DX12Renderer::DX12Renderer()
        : m_frameIndex(0)
        , m_settings()
        , m_stats()
        , m_initialized(false)
    {
    }

    DX12Renderer::~DX12Renderer()
    {
        Shutdown();
    }

    bool DX12Renderer::Init(void* windowHandle, uint32_t width, uint32_t height, const std::wstring& shaderDirectory)
    {
        // 1. 디바이스, 큐, 펜스
        m_device = std::make_unique<DX12Device>();
        if (!m_device->Init())
        {
            return false;
        }
        ID3D12Device* device = m_device->GetDevice();

        // 2. 디스크립터 힙
        m_rtvAllocator = std::make_unique<DescriptorAllocator>();
        if (!m_rtvAllocator->Init(device, D3D12_DESCRIPTOR_HEAP_TYPE_RTV, kRtvHeapCapacity, false, L"RtvHeap"))
        {
            return false;
        }
        m_dsvAllocator = std::make_unique<DescriptorAllocator>();
        if (!m_dsvAllocator->Init(device, D3D12_DESCRIPTOR_HEAP_TYPE_DSV, kDsvHeapCapacity, false, L"DsvHeap"))
        {
            return false;
        }
        m_srvAllocator = std::make_unique<DescriptorAllocator>();
        if (!m_srvAllocator->Init(device, D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, kSrvHeapCapacity, true, L"SharedSrvHeap"))
        {
            return false;
        }
        m_deferredRelease = std::make_unique<DeferredReleaseQueue>(*m_srvAllocator);

        // 3. 스왑체인
        m_swapChain = std::make_unique<SwapChain>(*m_device, *m_rtvAllocator);
        if (!m_swapChain->Init(static_cast<HWND>(windowHandle), width, height))
        {
            return false;
        }

        // 4. 커맨드 리스트
        m_commands = std::make_unique<CommandContext>(*m_device);
        if (!m_commands->Init())
        {
            return false;
        }

        // 5. 씬 뷰 오프스크린 타깃 (텍스처는 패널 크기를 알게 되는 첫 ResizeSceneView에서 만든다)
        m_sceneView = std::make_unique<SceneViewTarget>(*m_device, *m_rtvAllocator, *m_dsvAllocator,
                                                        *m_srvAllocator, *m_deferredRelease);
        if (!m_sceneView->Init())
        {
            return false;
        }

        // 6. 메시 그리기에 필요한 것: 상수 버퍼, 파이프라인, 메시 GPU 버퍼 캐시
        m_frameConstants = std::make_unique<FrameConstants>(*m_device);
        if (!m_frameConstants->Init(kConstantBytesPerFrame))
        {
            return false;
        }
        m_pipeline = std::make_unique<ScenePipeline>(*m_device);
        if (!m_pipeline->Init(shaderDirectory))
        {
            return false;
        }
        m_debugViewPass = std::make_unique<DebugViewPass>(*m_device);
        if (!m_debugViewPass->Init(shaderDirectory))
        {
            return false;
        }
        m_normalDepthPass = std::make_unique<NormalDepthPass>(*m_device, *m_rtvAllocator, *m_dsvAllocator,
                                                              *m_srvAllocator, *m_deferredRelease);
        if (!m_normalDepthPass->Init())
        {
            return false;
        }
        m_lightCullingPass = std::make_unique<LightCullingPass>(*m_device, *m_deferredRelease);
        if (!m_lightCullingPass->Init(shaderDirectory))
        {
            return false;
        }
        m_gpuTimer = std::make_unique<GpuTimer>(*m_device);
        if (!m_gpuTimer->Init())
        {
            return false;
        }
        m_gBufferPass = std::make_unique<GBufferPass>(*m_device, *m_rtvAllocator, *m_dsvAllocator, *m_srvAllocator,
                                                      *m_deferredRelease);
        if (!m_gBufferPass->Init())
        {
            return false;
        }
        m_ssaoPass = std::make_unique<SsaoPass>(*m_device, *m_rtvAllocator, *m_srvAllocator, *m_deferredRelease);
        if (!m_ssaoPass->Init(shaderDirectory))
        {
            return false;
        }
        m_shadowMapPass = std::make_unique<ShadowMapPass>(*m_device, *m_dsvAllocator, *m_srvAllocator);
        if (!m_shadowMapPass->Init())
        {
            return false;
        }
        // 텍스처(하늘, 노멀맵)는 셰이더 폴더 옆의 textures 폴더에 복사된다 (App/CMakeLists.txt)
        std::wstring textureDirectory = shaderDirectory + L"..\\textures\\";
        m_skyboxPass = std::make_unique<SkyboxPass>(*m_device, *m_srvAllocator, *m_deferredRelease);
        if (!m_skyboxPass->Init(shaderDirectory, textureDirectory))
        {
            return false;
        }
        m_toneMapPass = std::make_unique<ToneMapPass>(*m_device);
        if (!m_toneMapPass->Init(shaderDirectory))
        {
            return false;
        }
        m_fxaaPass = std::make_unique<FxaaPass>(*m_device, *m_rtvAllocator, *m_srvAllocator, *m_deferredRelease);
        if (!m_fxaaPass->Init(shaderDirectory))
        {
            return false;
        }
        m_iblPass = std::make_unique<IblPass>(*m_device, *m_srvAllocator);
        if (!m_iblPass->Init(shaderDirectory))
        {
            return false;
        }
        m_gpuCullingPass = std::make_unique<GpuCullingPass>(*m_device, *m_deferredRelease);
        if (!m_gpuCullingPass->Init(shaderDirectory))
        {
            return false;
        }
        m_meshCache = std::make_unique<MeshBufferCache>(*m_device, *m_deferredRelease);
        m_textureCache = std::make_unique<TextureCache>(*m_device, *m_srvAllocator, *m_deferredRelease);
        m_textureCache->Init(textureDirectory);

        m_frameIndex = m_swapChain->GetCurrentBackBufferIndex();
        m_initialized = true;
        core::Log::Info("DX12 렌더러 초기화 완료: %u x %u", width, height);
        m_device->FlushDebugMessages();
        return true;
    }

    void DX12Renderer::Shutdown()
    {
        if (m_device == nullptr)
        {
            return;
        }

        // 1. GPU가 하던 일을 다 끝낸 뒤에 해제한다
        WaitIdle();
        if (m_deferredRelease != nullptr)
        {
            m_deferredRelease->ReleaseAll();
        }

        // 2. 만든 순서의 반대로 해제한다
        if (m_meshCache != nullptr)
        {
            m_meshCache->Shutdown();
        }
        m_meshCache.reset();
        if (m_gpuCullingPass != nullptr)
        {
            m_gpuCullingPass->Shutdown();
        }
        m_gpuCullingPass.reset();
        if (m_iblPass != nullptr)
        {
            m_iblPass->Shutdown();
        }
        m_iblPass.reset();
        if (m_fxaaPass != nullptr)
        {
            m_fxaaPass->Shutdown();
        }
        m_fxaaPass.reset();
        if (m_toneMapPass != nullptr)
        {
            m_toneMapPass->Shutdown();
        }
        m_toneMapPass.reset();
        if (m_skyboxPass != nullptr)
        {
            m_skyboxPass->Shutdown();
        }
        if (m_textureCache != nullptr)
        {
            m_textureCache->Shutdown();
        }
        m_skyboxPass.reset();
        m_textureCache.reset();
        if (m_shadowMapPass != nullptr)
        {
            m_shadowMapPass->Shutdown();
        }
        m_shadowMapPass.reset();
        if (m_ssaoPass != nullptr)
        {
            m_ssaoPass->Shutdown();
        }
        m_ssaoPass.reset();
        if (m_gBufferPass != nullptr)
        {
            m_gBufferPass->Shutdown();
        }
        m_gBufferPass.reset();
        if (m_gpuTimer != nullptr)
        {
            m_gpuTimer->Shutdown();
        }
        m_gpuTimer.reset();
        if (m_lightCullingPass != nullptr)
        {
            m_lightCullingPass->Shutdown();
        }
        m_lightCullingPass.reset();
        if (m_normalDepthPass != nullptr)
        {
            m_normalDepthPass->Shutdown();
        }
        m_normalDepthPass.reset();
        if (m_debugViewPass != nullptr)
        {
            m_debugViewPass->Shutdown();
        }
        m_debugViewPass.reset();
        if (m_pipeline != nullptr)
        {
            m_pipeline->Shutdown();
        }
        m_pipeline.reset();
        m_frameConstants.reset();
        if (m_sceneView != nullptr)
        {
            m_sceneView->Shutdown();
        }
        m_sceneView.reset();
        m_commands.reset();
        m_swapChain.reset();
        m_deferredRelease.reset();
        m_srvAllocator.reset();
        m_dsvAllocator.reset();
        m_rtvAllocator.reset();
        m_device.reset();
        m_initialized = false;
        core::Log::Info("DX12 렌더러 종료");

        // 3. 남은 객체(누수)를 보고한다. 결과는 Visual Studio 출력 창에 나온다
        DX12Device::ReportLiveObjects();
    }

    void DX12Renderer::BeginFrame()
    {
        // 1. 이번 백버퍼(프레임)의 지난 명령을 GPU가 다 끝내기를 기다리고 기록 시작
        m_frameIndex = m_swapChain->GetCurrentBackBufferIndex();
        m_commands->Begin(m_frameIndex);
        ID3D12GraphicsCommandList* commandList = m_commands->GetList();
        // 이 프레임 영역의 상수 버퍼는 GPU가 다 썼으니(위에서 기다림) 처음부터 다시 쓴다
        m_frameConstants->BeginFrame(m_frameIndex);

        // 2. GPU가 끝낸 리소스는 이제 해제해도 된다
        m_deferredRelease->Process(m_device->GetCompletedFenceValue());

        // 3. 백버퍼: PRESENT → RENDER_TARGET, 지우고 렌더 타깃으로 지정
        m_swapChain->GetBackBuffer(m_frameIndex).Transition(commandList, D3D12_RESOURCE_STATE_RENDER_TARGET);
        D3D12_CPU_DESCRIPTOR_HANDLE rtv = m_swapChain->GetRtv(m_frameIndex);
        commandList->ClearRenderTargetView(rtv, kBackBufferClearColor, 0, nullptr);
        commandList->OMSetRenderTargets(1, &rtv, FALSE, nullptr);

        // 4. 셰이더에서 보이는 힙은 ImGui와 공유하는 하나뿐이다
        ID3D12DescriptorHeap* heaps[1] = { m_srvAllocator->GetHeap() };
        commandList->SetDescriptorHeaps(1, heaps);
    }

    void DX12Renderer::RenderScene(const scene::Scene& scene, const scene::MeshLibrary& meshes,
                                   const Camera& camera, const std::vector<core::ObjectId>& selected)
    {
        // 패널 크기를 아직 모르면(첫 프레임) 텍스처가 없다
        if (!m_sceneView->IsReady())
        {
            return;
        }

        // 프레임 렌더링 파이프라인: 아래 순서가 곧 한 프레임을 만드는 순서다.
        // 각 단계가 무엇을 읽고 쓰는지는 함수 위의 주석에 적었다
        FrameContext frame;
        frame.scene = &scene;
        frame.meshes = &meshes;
        frame.camera = &camera;
        frame.selected = &selected;
        frame.commandList = m_commands->GetList();

        // 1. CPU 준비: 카메라 행렬, 그릴 목록(컬링), 빛 행렬, 프레임 상수
        if (!PrepareFrame(frame))
        {
            return;
        }
        // 1-1. GPU 시간 (M18): 같은 프레임 번호로 지난번에 잰 결과를 통계에 넣고, 이번 프레임의 첫 시각을 찍는다.
        //      아래 Mark 사이사이가 Stats에 나오는 패스별 시간이다
        float gpuMilliseconds[6] = {};
        if (m_gpuTimer->ReadMilliseconds(m_frameIndex, gpuMilliseconds, 6))
        {
            m_stats.gpuTimes = true;
            m_stats.gpuShadowMs = gpuMilliseconds[0];
            m_stats.gpuPrepassMs = gpuMilliseconds[1];
            m_stats.gpuLightCullingMs = gpuMilliseconds[2];
            m_stats.gpuGBufferMs = gpuMilliseconds[3];
            m_stats.gpuMainMs = gpuMilliseconds[4];
            m_stats.gpuPostMs = gpuMilliseconds[5];
        }
        m_gpuTimer->Mark(frame.commandList, m_frameIndex, 0);

        // 2. 섀도우 패스: 빛 시점 깊이 → 섀도우맵
        RenderShadowPass(frame);
        m_gpuTimer->Mark(frame.commandList, m_frameIndex, 1);
        // 2-1. GPU 컬링: 불투명 묶음 → 보인 인스턴스 배열 + 그리기 인자 (켜져 있을 때만)
        RunGpuCulling(frame);
        // 3. 프리패스 + SSAO: 뷰 공간 노멀 / 깊이 → AO (필요할 때만)
        RenderPrepass(frame);
        // 3-1. 환경: 하늘 큐브맵 올리기, IBL 텍스처 계산 (둘 다 처음 한 번만)
        PrepareEnvironment(frame);
        m_gpuTimer->Mark(frame.commandList, m_frameIndex, 2);
        // 3-2. 빛 컬링: 프리패스 깊이 + 빛 목록 → 타일마다 빛 목록 (포워드+일 때만, M19)
        RunLightCulling(frame);
        m_gpuTimer->Mark(frame.commandList, m_frameIndex, 3);
        // 3-3. G-Buffer 패스: 불투명 오브젝트의 표면 정보 → G-Buffer (디퍼드일 때만, M18)
        RenderGBufferPass(frame);
        m_gpuTimer->Mark(frame.commandList, m_frameIndex, 4);
        // 4. 메인 패스: 오브젝트, 스카이박스, 디버그 화면, 하이라이트 → HDR 씬 텍스처 (MSAA면 resolve까지)
        //    디퍼드면 오브젝트 대신 G-Buffer를 읽는 조명 패스를 그린다
        RenderMainPass(frame);
        m_gpuTimer->Mark(frame.commandList, m_frameIndex, 5);
        // 5. 후처리: HDR 씬 텍스처 → 톤 매핑 → 표시용 텍스처 (Scene 패널이 보여 주는 것)
        RenderPostProcess(frame);
        m_gpuTimer->Mark(frame.commandList, m_frameIndex, 6);
        m_gpuTimer->Resolve(frame.commandList, m_frameIndex, 7);

        // 6. 이 다음에 ImGui가 백버퍼에 그리기 때문에 렌더 타깃을 백버퍼로 되돌려 둔다
        D3D12_CPU_DESCRIPTOR_HANDLE rtv = m_swapChain->GetRtv(m_frameIndex);
        frame.commandList->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
    }

    bool DX12Renderer::PrepareFrame(FrameContext& frame)
    {
        const Camera& camera = *frame.camera;

        // 1. 카메라 행렬: 투영 행렬은 씬 뷰 텍스처의 종횡비로 만든다 (패널 크기가 바뀌어도 찌그러지지 않게)
        float aspectRatio = static_cast<float>(m_sceneView->GetWidth()) / static_cast<float>(m_sceneView->GetHeight());
        frame.projection = core::Mat4::PerspectiveFovLH(core::ToRadians(camera.verticalFovDegrees), aspectRatio,
                                                        camera.nearPlane, camera.farPlane);
        frame.viewProjection = camera.view * frame.projection;

        // 2. 그릴 오브젝트를 고른다
        //    drawableObjects: 불투명 전부 (섀도우 패스용. 화면 밖 오브젝트도 화면 안에 그림자를 드리울 수 있다)
        //    visibleObjects: 그중 카메라 절두체 안 (프리패스, 메인 패스용. 컬링이 꺼져 있으면 전부)
        //    transparentObjects: 반투명이면서 절두체 안. 그림자를 드리우지 않고 프리패스(SSAO)에도 들어가지 않는다
        //    GPU 컬링을 쓰면 불투명은 여기서 컬링하지 않고 전부 visibleObjects에 넣는다 (컴퓨트 셰이더가 고른다)
        m_stats = RenderStats();
        frame.frustum = core::Frustum::FromViewProjection(frame.viewProjection);
        frame.gpuCulling = m_settings.gpuCulling && m_settings.frustumCulling && m_settings.instancing &&
                           m_gpuCullingPass->IsReady();
        m_stats.gpuCulling = frame.gpuCulling;
        std::vector<const scene::SceneObject*> allObjects = CollectDrawableObjects(*frame.scene);
        for (size_t i = 0; i < allObjects.size(); ++i)
        {
            const scene::SceneObject* object = allObjects[i];
            m_stats.totalObjects = m_stats.totalObjects + 1;
            bool transparent = IsTransparentObject(*object, m_settings.alphaBlending);
            if (!transparent)
            {
                frame.drawableObjects.push_back(object);
            }
            bool cullOnCpu = m_settings.frustumCulling && (transparent || !frame.gpuCulling);
            if (cullOnCpu && !IsInFrustum(*object, *frame.meshes, frame.frustum))
            {
                m_stats.culledObjects = m_stats.culledObjects + 1;
                continue;
            }
            if (transparent)
            {
                frame.transparentObjects.push_back(object);
            }
            else
            {
                frame.visibleObjects.push_back(object);
            }
        }
        // 반투명은 뒤에서 앞으로 그려야 해서 카메라 거리로 정렬한다
        core::Mat4 cameraToWorld = core::Mat4::Inverse(camera.view);
        core::Vec3 cameraPosition(cameraToWorld.m[3][0], cameraToWorld.m[3][1], cameraToWorld.m[3][2]);
        SortBackToFront(frame.transparentObjects, cameraPosition);

        // 2-1. 빛 목록 (M17): 점광원 / 스포트. 끄면 빈 목록이라 방향광만 남는다
        if (m_settings.pointLights)
        {
            frame.lights = CollectLights(*frame.scene, kMaxLights);
        }
        m_stats.lightCount = static_cast<uint32_t>(frame.lights.size());

        // 3. 빛 행렬: CSM이면 카메라 절두체를 구간으로 나눠서, 아니면 씬 전체 상자에 맞춘다.
        //    그릴 것이 없으면 그림자도 없다
        frame.lightDirection = MakeLightDirection(m_settings.lightYaw, m_settings.lightPitch);
        core::AABB sceneBounds;
        frame.drawShadows = m_settings.shadows && ComputeObjectsBounds(frame.drawableObjects, *frame.meshes, sceneBounds);
        frame.shadowCascades = MakeEmptyShadowCascades();
        if (frame.drawShadows)
        {
            if (m_settings.cascadedShadows)
            {
                frame.shadowCascades = MakeShadowCascades(camera, aspectRatio, m_settings.shadowDistance,
                                                          kShadowCascadeCount, frame.lightDirection, sceneBounds,
                                                          m_shadowMapPass->GetSize());
            }
            else
            {
                frame.shadowCascades = MakeSingleShadowCascade(frame.lightDirection, sceneBounds,
                                                               m_shadowMapPass->GetSize());
            }
        }

        // 4. 프레임 상수: 섀도우 패스(구간마다 빛 시점)와 나머지 패스(카메라 시점)
        return PushFrameConstants(frame);
    }

    bool DX12Renderer::PushFrameConstants(FrameContext& frame)
    {
        const core::Mat4& view = frame.camera->view;

        // 1. 공통 값. 그림자 비교 같은 기능은 일단 다 끈다
        FrameConstantData baseData;
        baseData.viewProjection = core::Mat4::Transpose(frame.viewProjection);
        baseData.view = core::Mat4::Transpose(view);
        const ShadowCascades& cascades = frame.shadowCascades;
        for (uint32_t i = 0; i < kMaxShadowCascades; ++i)
        {
            baseData.lightViewProjections[i] = core::Mat4::Transpose(cascades.lightViewProjections[i]);
        }
        baseData.lightDirection = frame.lightDirection;
        baseData.ambient = kAmbient;
        baseData.shadowEnabled = 0.0f;
        baseData.softShadows = 0.0f;
        baseData.shadowBias = 0.0f;
        baseData.shadowTexelSize = 0.0f;
        baseData.ssaoEnabled = 0.0f;
        baseData.pbrEnabled = 0.0f;
        baseData.normalMapping = 0.0f;
        baseData.cascadeCount = static_cast<float>(cascades.count);
        // 카메라 위치 = 뷰 행렬의 역행렬(카메라 → 월드)의 이동 부분 (4번째 행)
        core::Mat4 cameraToWorld = core::Mat4::Inverse(view);
        baseData.cameraPosition = core::Vec3(cameraToWorld.m[3][0], cameraToWorld.m[3][1], cameraToWorld.m[3][2]);
        baseData.gammaCorrection = 0.0f;
        baseData.iblEnabled = 0.0f;
        baseData.iblIntensity = 0.0f;
        baseData.prefilteredMaxMip = 0.0f;
        baseData.showCascades = 0.0f;
        for (uint32_t i = 0; i < kMaxShadowCascades; ++i)
        {
            baseData.cascadeSplits[i] = cascades.splitDepths[i];
            // normal offset: 텍셀 kShadowNormalOffsetTexels개만큼. PCF 3x3은 옆 텍셀까지 읽어서 1개보다 조금 더 민다
            baseData.cascadeNormalOffsets[i] = cascades.texelWorldSizes[i] * kShadowNormalOffsetTexels;
        }
        baseData.cascadeSplits[3] = cascades.fadeStartDepth;
        baseData.cascadeNormalOffsets[3] = 0.0f;
        baseData.parallaxEnabled = 0.0f;
        baseData.parallaxScale = 0.0f;
        baseData.lightCount = 0.0f;
        baseData.sunIntensity = 0.0f;
        baseData.inverseViewProjection = core::Mat4::Transpose(core::Mat4::Inverse(frame.viewProjection));
        for (int i = 0; i < 4; ++i)
        {
            baseData.forwardPlus[i] = 0.0f;
        }

        // 2. 섀도우 패스용: 구간마다 viewProjection 자리에 그 구간의 빛 행렬을 넣는다
        for (uint32_t i = 0; i < cascades.count; ++i)
        {
            FrameConstantData shadowFrameData = baseData;
            shadowFrameData.viewProjection = core::Mat4::Transpose(cascades.lightViewProjections[i]);
            frame.shadowFrameAddresses[i] = m_frameConstants->Push(&shadowFrameData, sizeof(shadowFrameData));
            if (frame.shadowFrameAddresses[i] == 0)
            {
                return false;
            }
        }

        // 3. 메인 패스용: 카메라 행렬과 그림자 / 조명 설정
        FrameConstantData frameData = baseData;
        frameData.shadowEnabled = frame.drawShadows ? 1.0f : 0.0f;
        frameData.softShadows = m_settings.softShadows ? 1.0f : 0.0f;
        frameData.shadowBias = m_settings.shadowBias;
        frameData.shadowTexelSize = 1.0f / static_cast<float>(m_shadowMapPass->GetSize());
        // 프리패스 / SSAO 텍스처가 아직 없으면(첫 프레임) 읽지 않는다
        bool useSsao = m_settings.ssao && m_normalDepthPass->IsReady() && m_ssaoPass->IsReady();
        frameData.ssaoEnabled = useSsao ? 1.0f : 0.0f;
        frameData.pbrEnabled = m_settings.pbr ? 1.0f : 0.0f;
        frameData.normalMapping = m_settings.normalMapping ? 1.0f : 0.0f;
        frameData.gammaCorrection = m_settings.gammaCorrection ? 1.0f : 0.0f;
        // IBL은 계산 명령이 기록된 뒤에만 읽는다 (하늘 큐브맵을 못 만들었으면 예전 ambient로)
        bool useIbl = m_settings.ibl && m_iblPass->IsReady();
        frameData.iblEnabled = useIbl ? 1.0f : 0.0f;
        frameData.iblIntensity = m_settings.iblIntensity;
        frameData.prefilteredMaxMip = static_cast<float>(m_iblPass->GetPrefilteredMipCount() - 1);
        frameData.showCascades = m_settings.showCascades ? 1.0f : 0.0f;
        frameData.parallaxEnabled = m_settings.parallax ? 1.0f : 0.0f;
        frameData.parallaxScale = m_settings.parallaxScale;
        frameData.lightCount = static_cast<float>(frame.lights.size());
        frameData.sunIntensity = m_settings.sunIntensity;
        // 포워드+ (M19): 빛 컬링 결과(타일 목록)를 쓸지, 한 줄에 타일이 몇 개인지
        frame.forwardPlus = UseForwardPlus();
        frameData.forwardPlus[0] = frame.forwardPlus ? 1.0f : 0.0f;
        frameData.forwardPlus[1] = static_cast<float>(LightCullingPass::GetTileCountX(m_sceneView->GetWidth()));
        frameData.forwardPlus[2] = (frame.forwardPlus && m_settings.showLightTiles) ? 1.0f : 0.0f;

        frame.frameAddress = m_frameConstants->Push(&frameData, sizeof(frameData));
        if (frame.frameAddress == 0)
        {
            return false;
        }

        // 3-1. 빛 목록 (t8). 빛이 없어도 셰이더가 읽는 루트 SRV는 항상 채워야 해서 빈 빛 하나를 올린다
        if (frame.lights.empty())
        {
            LightData emptyLight = {};
            frame.lightsAddress = m_frameConstants->Push(&emptyLight, sizeof(emptyLight));
        }
        else
        {
            uint32_t lightBytes = static_cast<uint32_t>(sizeof(LightData) * frame.lights.size());
            frame.lightsAddress = m_frameConstants->Push(frame.lights.data(), lightBytes);
        }
        if (frame.lightsAddress == 0)
        {
            return false;
        }

        // 4. 반투명 패스용: SSAO만 끈다. AO 텍스처에는 반투명 물체 "뒤"의 가림이 들어 있어서 그대로 읽으면 틀린다
        FrameConstantData transparentFrameData = frameData;
        transparentFrameData.ssaoEnabled = 0.0f;
        // 타일 빛 목록은 불투명 표면의 깊이 범위로 골라서, 그 앞에 떠 있는 반투명 물체에는 빠진 빛이 있을 수 있다.
        // 그래서 반투명은 포워드+에서도 빛 전체를 계산한다
        transparentFrameData.forwardPlus[0] = 0.0f;
        transparentFrameData.forwardPlus[2] = 0.0f;
        frame.transparentFrameAddress = m_frameConstants->Push(&transparentFrameData, sizeof(transparentFrameData));
        if (frame.transparentFrameAddress == 0)
        {
            return false;
        }
        return true;
    }

    // 섀도우 패스
    //   읽기: drawableObjects(컬링 전 전부), shadowFrameAddresses
    //   쓰기: 섀도우맵 배열 (끝나면 셰이더가 읽을 수 있는 상태)
    void DX12Renderer::RenderShadowPass(FrameContext& frame)
    {
        // 그림자를 꺼도 상태 전환은 해서 메인 패스가 항상 "읽을 수 있는 상태"의 섀도우맵을 받게 한다
        m_shadowMapPass->Begin(frame.commandList);
        const ShadowCascades& cascades = frame.shadowCascades;
        std::vector<const scene::SceneObject*> cascadeObjects;
        for (uint32_t i = 0; i < cascades.count; ++i)
        {
            // 그림자를 꺼도 지우기는 한다
            m_shadowMapPass->BeginCascade(frame.commandList, i);
            if (!frame.drawShadows)
            {
                continue;
            }

            // 이 구간의 빛 절두체(직교 상자) 밖 오브젝트는 건너뛴다. 구간이 3개라 드로우콜이 그대로 3배가 되지 않게
            const std::vector<const scene::SceneObject*>* objects = &frame.drawableObjects;
            if (m_settings.frustumCulling)
            {
                core::Frustum lightFrustum = core::Frustum::FromViewProjection(cascades.lightViewProjections[i]);
                cascadeObjects.clear();
                for (size_t k = 0; k < frame.drawableObjects.size(); ++k)
                {
                    const scene::SceneObject* object = frame.drawableObjects[k];
                    if (IsInFrustum(*object, *frame.meshes, lightFrustum))
                    {
                        cascadeObjects.push_back(object);
                    }
                }
                objects = &cascadeObjects;
            }

            ScenePassBindings shadowBindings;
            shadowBindings.frameAddress = frame.shadowFrameAddresses[i];
            RenderStats shadowStats;
            DrawObjectList(frame.commandList, *m_pipeline, ScenePipelineKind::ShadowDepth,
                           ScenePipelineKind::ShadowDepthInstanced, shadowBindings, *m_meshCache, *m_frameConstants,
                           *frame.meshes, *objects, m_settings.instancing, shadowStats);
            m_stats.shadowDrawCalls = m_stats.shadowDrawCalls + shadowStats.drawCalls;
        }
        m_shadowMapPass->End(frame.commandList);
    }

    // GPU 컬링 (M16)
    //   읽기: visibleObjects(불투명 전부), frustum
    //   쓰기: gpuBatches, gpuBatchBuffers, GPU 컬링 결과 버퍼
    void DX12Renderer::RunGpuCulling(FrameContext& frame)
    {
        if (!frame.gpuCulling)
        {
            return;
        }

        // 1. 같은 프레임 번호의 지난 결과(GPU가 이미 끝냄)로 통계를 채운다. 이번 결과는 CPU가 아직 모른다
        uint32_t opaqueCount = static_cast<uint32_t>(frame.visibleObjects.size());
        uint32_t visibleCount = 0;
        if (m_gpuCullingPass->ReadVisibleCount(m_frameIndex, visibleCount))
        {
            // 오브젝트 수가 그사이 줄었으면 지난 값이 더 클 수 있다
            if (visibleCount > opaqueCount)
            {
                visibleCount = opaqueCount;
            }
            m_stats.drawnObjects = m_stats.drawnObjects + visibleCount;
            m_stats.culledObjects = m_stats.culledObjects + (opaqueCount - visibleCount);
        }

        // 2. 묶음마다 메시 버퍼(처음이면 여기서 업로드), 인덱스 수, 로컬 상자
        frame.gpuBatches = BuildInstanceBatches(frame.visibleObjects);
        std::vector<uint32_t> indexCounts;
        std::vector<core::AABB> localBounds;
        for (size_t b = 0; b < frame.gpuBatches.size(); ++b)
        {
            const MeshGpuBuffers* buffers = nullptr;
            const core::MeshData* meshData = frame.meshes->GetMesh(frame.gpuBatches[b].mesh);
            if (meshData != nullptr)
            {
                buffers = m_meshCache->GetOrCreate(frame.commandList, frame.gpuBatches[b].mesh, *meshData);
            }
            frame.gpuBatchBuffers.push_back(buffers);

            // 버퍼가 없으면 인덱스 0개로 (그려도 아무것도 안 나온다)
            uint32_t indexCount = 0;
            if (buffers != nullptr)
            {
                indexCount = buffers->indexCount;
            }
            indexCounts.push_back(indexCount);

            // 상자를 모르면 아주 큰 상자로 (CPU 컬링처럼 "모르면 그린다")
            core::AABB bounds;
            if (!frame.meshes->GetMeshBounds(frame.gpuBatches[b].mesh, bounds))
            {
                bounds.min = core::Vec3(-1.0e6f, -1.0e6f, -1.0e6f);
                bounds.max = core::Vec3(1.0e6f, 1.0e6f, 1.0e6f);
            }
            localBounds.push_back(bounds);
        }

        // 3. 컴퓨트 셰이더 기록. 실패하면 이번 프레임은 CPU 경로로 (컬링 없이 전부 그린다)
        if (!m_gpuCullingPass->Cull(frame.commandList, *m_frameConstants, frame.gpuBatches, indexCounts, localBounds,
                                    frame.frustum, m_frameIndex))
        {
            frame.gpuCulling = false;
            frame.gpuBatches.clear();
            frame.gpuBatchBuffers.clear();
        }
    }

    void DX12Renderer::DrawGpuCulledBatches(FrameContext& frame, ScenePipelineKind kind,
                                            const ScenePassBindings& bindings, RenderStats& stats)
    {
        m_pipeline->Bind(frame.commandList, kind, bindings);
        for (size_t b = 0; b < frame.gpuBatches.size(); ++b)
        {
            const MeshGpuBuffers* buffers = frame.gpuBatchBuffers[b];
            if (buffers == nullptr)
            {
                continue;
            }
            BindSurfaceTextures(frame.commandList, bindings, frame.gpuBatches[b].normalMap,
                                frame.gpuBatches[b].albedoMap);
            frame.commandList->IASetVertexBuffers(0, 1, &buffers->vertexView);
            frame.commandList->IASetIndexBuffer(&buffers->indexView);
            m_gpuCullingPass->DrawBatch(frame.commandList, static_cast<uint32_t>(b));

            // ExecuteIndirect 하나 = 드로우콜 하나 (보인 인스턴스가 0개여도 명령은 기록된다)
            stats.drawCalls = stats.drawCalls + 1;
            stats.instanceBatches = stats.instanceBatches + 1;
        }
    }

    // 노멀 + 깊이 프리패스와 SSAO (필요할 때만)
    //   읽기: visibleObjects, frameAddress
    //   쓰기: 프리패스 노멀 / 깊이, SSAO 결과
    void DX12Renderer::RenderPrepass(FrameContext& frame)
    {
        if (!NeedsPrepass() || !m_normalDepthPass->IsReady())
        {
            return;
        }

        // 1. 프리패스: 항상 1x
        ScenePassBindings bindings;
        bindings.frameAddress = frame.frameAddress;
        bindings.shadowMap = m_shadowMapPass->GetSrv();
        bindings.msaa = false;

        m_normalDepthPass->Begin(frame.commandList);
        RenderStats prepassStats;
        if (frame.gpuCulling)
        {
            DrawGpuCulledBatches(frame, ScenePipelineKind::NormalDepthInstanced, bindings, prepassStats);
        }
        else
        {
            DrawObjectList(frame.commandList, *m_pipeline, ScenePipelineKind::NormalDepth,
                           ScenePipelineKind::NormalDepthInstanced, bindings, *m_meshCache, *m_frameConstants,
                           *frame.meshes, frame.visibleObjects, m_settings.instancing, prepassStats);
        }
        m_stats.prepassDrawCalls = prepassStats.drawCalls;
        m_normalDepthPass->End(frame.commandList);

        // 2. SSAO + 블러: 프리패스 노멀 / 깊이 → AO
        if (NeedsSsao() && m_ssaoPass->IsReady())
        {
            const Camera& camera = *frame.camera;
            m_ssaoPass->Draw(frame.commandList, *m_frameConstants, m_normalDepthPass->GetDepthSrv(),
                             m_normalDepthPass->GetNormalSrv(), frame.projection, camera.nearPlane, camera.farPlane,
                             m_settings.ssaoRadius, m_settings.ssaoIntensity);
        }
    }

    // 환경 준비 (처음 한 번만 실제로 일한다)
    //   읽기: 하늘 큐브맵 파일
    //   쓰기: 하늘 큐브맵, IBL 텍스처 3장 (irradiance, prefiltered, BRDF LUT)
    void DX12Renderer::PrepareEnvironment(FrameContext& frame)
    {
        // 1. 하늘 큐브맵. 하늘을 꺼 둬도 IBL이 읽어서 항상 올린다
        if (!m_skyboxPass->UploadIfNeeded(frame.commandList))
        {
            return;
        }
        // 2. IBL 미리 계산 (컴퓨트 셰이더). 복사 → 계산 순서는 하늘 큐브맵의 상태 전환 배리어가 보장한다
        m_iblPass->PrecomputeIfNeeded(frame.commandList, m_skyboxPass->GetCubemapSrv(),
                                      m_skyboxPass->GetCubemapFaceSize());
    }

    // 메인 패스
    //   읽기: visibleObjects, frameAddress, 섀도우맵(t1), AO(t2), 노멀맵(t3)
    //   쓰기: 씬 뷰 텍스처 (MSAA면 4x에 그리고 마지막에 1x로 resolve)
    void DX12Renderer::RenderMainPass(FrameContext& frame)
    {
        ID3D12GraphicsCommandList* commandList = frame.commandList;

        ScenePassBindings bindings;
        bindings.frameAddress = frame.frameAddress;
        bindings.shadowMap = m_shadowMapPass->GetSrv();
        bool msaa = UseMsaa();
        bindings.msaa = msaa;
        bindings.aoMap = m_ssaoPass->GetResultSrv(); // 셰이더가 읽는 테이블은 항상 채운다 (SSAO를 끄면 상수로 건너뛴다)
        bindings.surfaceTextures = m_textureCache.get(); // 노멀맵 / 알베도는 메인 패스만 읽는다
        // IBL 텍스처는 Init에서 만들어 두어서 테이블은 항상 채운다 (계산 전에는 iblEnabled = 0이라 읽지 않는다)
        bindings.irradianceMap = m_iblPass->GetIrradianceSrv();
        bindings.prefilteredMap = m_iblPass->GetPrefilteredSrv();
        bindings.brdfLut = m_iblPass->GetBrdfLutSrv();
        bindings.lights = frame.lightsAddress;
        bindings.tileLights = m_lightCullingPass->GetTileLightsAddress(); // 포워드+가 아니면 셰이더가 읽지 않는다
        m_textureCache->UploadIfNeeded(commandList);  // 첫 프레임에만 실제로 올린다 (씬 뷰 렌더 타깃을 묶기 전에)

        // 1. 오브젝트 (인스턴싱이 켜져 있으면 메시 + 노멀맵별로 묶어서)
        //    디퍼드면 이미 G-Buffer에 그렸으니 화면 전체 조명 패스 한 번으로 대신한다
        m_sceneView->BeginRender(commandList, msaa);
        if (UseDeferred())
        {
            DrawDeferredLighting(frame, bindings);
        }
        else if (frame.gpuCulling)
        {
            DrawGpuCulledBatches(frame, ScenePipelineKind::LitInstanced, bindings, m_stats);
        }
        else
        {
            DrawObjectList(commandList, *m_pipeline, ScenePipelineKind::Lit, ScenePipelineKind::LitInstanced, bindings,
                           *m_meshCache, *m_frameConstants, *frame.meshes, frame.visibleObjects, m_settings.instancing,
                           m_stats);
        }

        // 1-1. 빛 아이콘: 빛 위치에 빛 색의 작은 구 (조명 없음). 깊이를 써서 물체 뒤에 있으면 가려진다
        DrawLightIcons(frame, bindings);

        // 2. 스카이박스: 오브젝트 뒤(깊이가 1로 남은 곳)에만 하늘을 그린다
        if (m_settings.skybox)
        {
            m_skyboxPass->Draw(commandList, frame.camera->view, frame.projection, msaa,
                               m_settings.gammaCorrection);
        }

        // 3. 반투명: 불투명과 하늘을 다 그린 뒤에, 먼 것부터 하나씩 (인스턴싱으로 묶으면 순서가 깨진다)
        //    오브젝트마다 뒷면(안쪽 면)을 먼저, 앞면을 나중에 그린다. 안쪽 면도 "앞면보다 뒤"라서 먼저 그려야 비친다.
        //    [주의] 모든 오브젝트의 뒷면을 먼저 다 그리면, 가까운 물체의 뒷면이 먼 물체의 앞면보다 먼저 그려져서 순서가 깨진다
        //    블렌딩 방식: 알파(색을 섞음) 또는 색 유리(뒤 색을 거름). 그리는 순서는 둘이 같다
        ScenePassBindings transparentBindings = bindings;
        transparentBindings.frameAddress = frame.transparentFrameAddress;
        ScenePipelineKind frontFaceKind = ScenePipelineKind::Transparent;
        ScenePipelineKind backFaceKind = ScenePipelineKind::TransparentBackFace;
        if (m_settings.tintedGlass)
        {
            frontFaceKind = ScenePipelineKind::TintedGlass;
            backFaceKind = ScenePipelineKind::TintedGlassBackFace;
        }
        for (size_t i = 0; i < frame.transparentObjects.size(); ++i)
        {
            std::vector<const scene::SceneObject*> oneObject;
            oneObject.push_back(frame.transparentObjects[i]);

            RenderStats backFaceStats;
            DrawObjectList(commandList, *m_pipeline, backFaceKind, backFaceKind, transparentBindings, *m_meshCache,
                           *m_frameConstants, *frame.meshes, oneObject, false, backFaceStats);
            RenderStats frontFaceStats;
            DrawObjectList(commandList, *m_pipeline, frontFaceKind, frontFaceKind, transparentBindings, *m_meshCache,
                           *m_frameConstants, *frame.meshes, oneObject, false, frontFaceStats);

            // 오브젝트 수는 한 번만 센다. 드로우콜은 두 번
            m_stats.drawnObjects = m_stats.drawnObjects + frontFaceStats.drawnObjects;
            m_stats.drawCalls = m_stats.drawCalls + backFaceStats.drawCalls + frontFaceStats.drawCalls;
            m_stats.transparentObjects = m_stats.transparentObjects + frontFaceStats.drawnObjects;
        }

        // 4. 디버그 화면: 하이라이트는 그다음에 그려서 디버그 화면에서도 무엇을 골랐는지 보이게 한다
        DrawDebugView(commandList, *frame.camera, frame.shadowCascades.count);

        // 5. 선택 하이라이트
        DrawHighlights(frame, bindings);

        m_sceneView->EndRender(commandList);
    }

    // 후처리
    //   읽기: HDR 씬 텍스처 (메인 패스 결과)
    //   쓰기: 표시용 텍스처 (ImGui가 Scene 패널에 그린다)
    void DX12Renderer::RenderPostProcess(FrameContext& frame)
    {
        // 디버그 화면은 깊이 같은 값을 그대로 보여 줘야 해서 노출 / 톤 매핑 / FXAA를 건너뛴다
        bool passthrough = m_settings.debugView != DebugView::Final;
        bool useFxaa = m_settings.fxaa && !passthrough && m_fxaaPass->IsReady();

        if (useFxaa)
        {
            // 1. 톤 매핑 → FXAA 입력 텍스처 (FXAA는 0 ~ 1 밝기 기준으로 가장자리를 찾아서 톤 매핑 뒤에 한다)
            m_fxaaPass->BeginInput(frame.commandList);
            m_toneMapPass->Draw(frame.commandList, m_sceneView->GetColorSrv(), m_settings.exposure,
                                m_settings.toneMapping, m_settings.gammaCorrection, passthrough);
            m_fxaaPass->EndInput(frame.commandList);

            // 2. FXAA → 표시용 텍스처
            m_sceneView->BeginDisplay(frame.commandList);
            m_fxaaPass->Draw(frame.commandList);
            m_sceneView->EndDisplay(frame.commandList);
        }
        else
        {
            // 톤 매핑 → 표시용 텍스처
            m_sceneView->BeginDisplay(frame.commandList);
            m_toneMapPass->Draw(frame.commandList, m_sceneView->GetColorSrv(), m_settings.exposure,
                                m_settings.toneMapping, m_settings.gammaCorrection, passthrough);
            m_sceneView->EndDisplay(frame.commandList);
        }
    }

    void DX12Renderer::DrawHighlights(FrameContext& frame, const ScenePassBindings& bindings)
    {
        const std::vector<core::ObjectId>& selected = *frame.selected;
        if (selected.empty())
        {
            return;
        }

        // 선택된 오브젝트를 와이어프레임으로 한 번 더 그린다
        m_pipeline->Bind(frame.commandList, ScenePipelineKind::Highlight, bindings);

        // 하이라이트는 조명 없이 색만 쓴다 (PSUnlit). 머티리얼에서 색만 채운다
        scene::Material highlightMaterial;
        highlightMaterial.baseColor = kHighlightColor;
        for (size_t i = 0; i < selected.size(); ++i)
        {
            // 빛 오브젝트는 아이콘 구를 와이어프레임으로 (M17)
            const scene::SceneObject* lightObject = frame.scene->FindObject(selected[i]);
            if (lightObject != nullptr && lightObject->active && lightObject->hasLight)
            {
                if (DrawMesh(frame.commandList, *m_meshCache, *m_frameConstants, *frame.meshes,
                             frame.meshes->GetPrimitiveMesh(core::PrimitiveType::Sphere),
                             MakeLightIconWorld(*lightObject), highlightMaterial))
                {
                    m_stats.drawCalls = m_stats.drawCalls + 1;
                }
            }

            const scene::SceneObject* object = FindDrawableObject(*frame.scene, selected[i]);
            if (object == nullptr)
            {
                continue;
            }
            if (m_settings.frustumCulling && !IsInFrustum(*object, *frame.meshes, frame.frustum))
            {
                continue;
            }

            if (DrawMesh(frame.commandList, *m_meshCache, *m_frameConstants, *frame.meshes, object->meshRenderer.mesh,
                         object->transform.GetWorldMatrix(), highlightMaterial))
            {
                m_stats.drawCalls = m_stats.drawCalls + 1;
            }
        }
    }

    // 빛 아이콘 (M17)
    //   읽기: 씬의 빛 오브젝트
    //   쓰기: 씬 뷰 컬러 / 깊이
    void DX12Renderer::DrawLightIcons(FrameContext& frame, const ScenePassBindings& bindings)
    {
        if (!m_settings.lightIcons)
        {
            return;
        }
        scene::MeshId sphere = frame.meshes->GetPrimitiveMesh(core::PrimitiveType::Sphere);
        bool pipelineBound = false;
        const std::vector<core::ObjectId>& objectIds = frame.scene->GetObjectIds();
        for (size_t i = 0; i < objectIds.size(); ++i)
        {
            const scene::SceneObject* object = frame.scene->FindObject(objectIds[i]);
            if (object == nullptr || !object->active || !object->hasLight)
            {
                continue;
            }
            // 아이콘이 하나도 없으면 PSO를 바꾸지 않는다
            if (!pipelineBound)
            {
                m_pipeline->Bind(frame.commandList, ScenePipelineKind::LightIcon, bindings);
                pipelineBound = true;
            }

            // 색은 빛 색 그대로 (PSUnlit)
            scene::Material iconMaterial;
            iconMaterial.baseColor = object->light.color;
            iconMaterial.baseColor.a = 1.0f;
            if (DrawMesh(frame.commandList, *m_meshCache, *m_frameConstants, *frame.meshes, sphere,
                         MakeLightIconWorld(*object), iconMaterial))
            {
                m_stats.drawCalls = m_stats.drawCalls + 1;
            }
        }
    }

    bool DX12Renderer::UseDeferred() const
    {
        if (m_settings.renderPath == RenderPath::Deferred && m_gBufferPass->IsReady())
        {
            return true;
        }
        return false;
    }

    bool DX12Renderer::UseMsaa() const
    {
        // G-Buffer는 픽셀마다 표면 하나만 저장해서, 디퍼드에서는 MSAA를 쓰지 않는다
        if (m_settings.msaa && !UseDeferred())
        {
            return true;
        }
        return false;
    }

    bool DX12Renderer::UseForwardPlus() const
    {
        if (m_settings.renderPath == RenderPath::ForwardPlus && m_lightCullingPass->IsReady() &&
            m_normalDepthPass->IsReady())
        {
            return true;
        }
        return false;
    }

    // 빛 컬링 (포워드+일 때만, M19)
    //   읽기: 프리패스 깊이, 빛 목록(t8과 같은 버퍼)
    //   쓰기: 타일마다 빛 목록 (메인 패스가 t13으로 읽는다)
    void DX12Renderer::RunLightCulling(FrameContext& frame)
    {
        if (!frame.forwardPlus)
        {
            return;
        }
        const Camera& camera = *frame.camera;
        m_lightCullingPass->Cull(frame.commandList, m_normalDepthPass->GetDepthSrv(), frame.lightsAddress,
                                 static_cast<uint32_t>(frame.lights.size()), camera.view, frame.projection,
                                 camera.nearPlane, camera.farPlane, m_sceneView->GetWidth(), m_sceneView->GetHeight());
    }

    // G-Buffer 패스 (디퍼드일 때만, M18)
    //   읽기: visibleObjects (또는 GPU 컬링 결과), frameAddress, 노멀맵 / 알베도(t3, t7)
    //   쓰기: G-Buffer 3장 + G-Buffer 깊이 (끝나면 셰이더가 읽을 수 있는 상태)
    void DX12Renderer::RenderGBufferPass(FrameContext& frame)
    {
        if (!UseDeferred())
        {
            return;
        }

        ScenePassBindings bindings;
        bindings.frameAddress = frame.frameAddress;
        bindings.msaa = false;
        bindings.surfaceTextures = m_textureCache.get();
        m_textureCache->UploadIfNeeded(frame.commandList); // 첫 프레임에만 실제로 올린다 (렌더 타깃을 묶기 전에)

        // 메인 패스(포워드)와 같은 목록을 같은 방식(인스턴싱 / GPU 컬링)으로 그린다. PSO만 G-Buffer용
        m_gBufferPass->Begin(frame.commandList);
        if (frame.gpuCulling)
        {
            DrawGpuCulledBatches(frame, ScenePipelineKind::GBufferInstanced, bindings, m_stats);
        }
        else
        {
            DrawObjectList(frame.commandList, *m_pipeline, ScenePipelineKind::GBuffer,
                           ScenePipelineKind::GBufferInstanced, bindings, *m_meshCache, *m_frameConstants,
                           *frame.meshes, frame.visibleObjects, m_settings.instancing, m_stats);
        }
        m_gBufferPass->End(frame.commandList);
    }

    // 디퍼드 조명 패스 (M18)
    //   읽기: G-Buffer 4장(t9 ~ t12), 섀도우맵, AO, IBL, 빛 목록
    //   쓰기: 씬 뷰 컬러 + 깊이 (G-Buffer 깊이를 그대로 옮겨 써서 뒤의 하늘 / 반투명 / 하이라이트가 깊이 검사를 한다)
    void DX12Renderer::DrawDeferredLighting(FrameContext& frame, const ScenePassBindings& bindings)
    {
        ScenePassBindings lightingBindings = bindings;
        lightingBindings.gBufferAlbedo = m_gBufferPass->GetAlbedoSrv();
        lightingBindings.gBufferNormal = m_gBufferPass->GetNormalSrv();
        lightingBindings.gBufferGeometryNormal = m_gBufferPass->GetGeometryNormalSrv();
        lightingBindings.gBufferDepth = m_gBufferPass->GetDepthSrv();
        m_pipeline->Bind(frame.commandList, ScenePipelineKind::DeferredLighting, lightingBindings);

        // 정점 버퍼 없이 정점 3개 (셰이더가 SV_VertexID로 화면을 덮는 삼각형을 만든다)
        frame.commandList->DrawInstanced(3, 1, 0, 0);
        m_stats.drawCalls = m_stats.drawCalls + 1;
    }

    bool DX12Renderer::NeedsSsao() const
    {
        if (m_settings.ssao || m_settings.debugView == DebugView::Ssao)
        {
            return true;
        }
        return false;
    }

    bool DX12Renderer::NeedsPrepass() const
    {
        if (NeedsSsao())
        {
            return true;
        }
        if (m_settings.debugView == DebugView::Depth || m_settings.debugView == DebugView::Normal)
        {
            return true;
        }
        // 포워드+는 빛 컬링에 프리패스 깊이가 필요하다
        if (m_settings.renderPath == RenderPath::ForwardPlus)
        {
            return true;
        }
        return false;
    }

    void DX12Renderer::DrawDebugView(ID3D12GraphicsCommandList* commandList, const Camera& camera, uint32_t cascadeCount)
    {
        m_debugViewPass->SetMsaa(UseMsaa());

        // 프리패스 텍스처를 읽는 화면인데 아직 텍스처가 없으면(첫 프레임) 건너뛴다
        if (NeedsPrepass() && !m_normalDepthPass->IsReady())
        {
            return;
        }

        if (m_settings.debugView == DebugView::Depth)
        {
            // 1. 깊이: 프리패스 깊이를 읽는다 (MSAA를 켜도 프리패스는 1x라서 바로 읽을 수 있다)
            //    far가 흰색 거리보다 짧으면 far까지를 0 ~ 1로 쓴다 (안 그러면 화면 전체가 어둡게만 보인다)
            float maxDistance = kDepthViewMaxDistance;
            if (camera.farPlane < maxDistance)
            {
                maxDistance = camera.farPlane;
            }
            m_debugViewPass->DrawSceneDepth(commandList, m_normalDepthPass->GetDepthSrv(), camera.nearPlane,
                                            camera.farPlane, maxDistance);
        }
        else if (m_settings.debugView == DebugView::ShadowMap)
        {
            // 2. 섀도우맵
            m_debugViewPass->DrawShadowMap(commandList, m_shadowMapPass->GetSrv(), cascadeCount,
                                           m_sceneView->GetWidth(), m_sceneView->GetHeight());
        }
        else if (m_settings.debugView == DebugView::Normal)
        {
            // 3. 뷰 공간 노멀
            m_debugViewPass->DrawNormal(commandList, m_normalDepthPass->GetNormalSrv());
        }
        else if (m_settings.debugView == DebugView::Ssao && m_ssaoPass->IsReady())
        {
            // 4. SSAO (블러까지 끝난 결과)
            m_debugViewPass->DrawAo(commandList, m_ssaoPass->GetResultSrv());
        }
    }

    void DX12Renderer::SetSettings(const RenderSettings& settings)
    {
        m_settings = settings;
    }

    RenderStats DX12Renderer::GetLastStats() const
    {
        return m_stats;
    }

    void DX12Renderer::ResizeSceneView(uint32_t width, uint32_t height)
    {
        // 프리패스 텍스처도 씬 뷰와 같은 크기여야 픽셀 좌표로 바로 읽을 수 있다
        if (m_sceneView->Resize(width, height))
        {
            m_normalDepthPass->Resize(m_sceneView->GetWidth(), m_sceneView->GetHeight());
            m_gBufferPass->Resize(m_sceneView->GetWidth(), m_sceneView->GetHeight());
            m_ssaoPass->Resize(m_sceneView->GetWidth(), m_sceneView->GetHeight());
            m_fxaaPass->Resize(m_sceneView->GetWidth(), m_sceneView->GetHeight());
        }
    }

    uint64_t DX12Renderer::GetSceneViewTextureId() const
    {
        return m_sceneView->GetTextureId();
    }

    void DX12Renderer::EndFrame()
    {
        ID3D12GraphicsCommandList* commandList = m_commands->GetList();

        // 1. 백버퍼: RENDER_TARGET → PRESENT
        m_swapChain->GetBackBuffer(m_frameIndex).Transition(commandList, D3D12_RESOURCE_STATE_PRESENT);

        // 2. 제출하고 화면에 내보낸다
        m_commands->Submit();
        HRESULT hr = m_swapChain->Present();
        if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET)
        {
            m_device->LogDeviceRemoved(hr);
            LE_ASSERT(false, "Device Removed");
        }

        // 3. 이 프레임이 끝났을 때의 펜스 값을 기록해 둔다
        uint64_t fenceValue = m_device->Signal();
        m_commands->SetFrameFenceValue(fenceValue);

        m_device->FlushDebugMessages();
    }

    void DX12Renderer::ResizeSwapChain(uint32_t width, uint32_t height)
    {
        if (width == 0 || height == 0)
        {
            return;
        }
        if (width == m_swapChain->GetWidth() && height == m_swapChain->GetHeight())
        {
            return;
        }

        // 백버퍼를 GPU가 쓰고 있으면 ResizeBuffers가 실패한다. 다 끝날 때까지 기다린다
        WaitIdle();
        m_swapChain->Resize(width, height);
        m_frameIndex = m_swapChain->GetCurrentBackBufferIndex();

        core::Log::Info("스왑체인 크기 변경: %u x %u", width, height);
    }

    void DX12Renderer::WaitIdle()
    {
        if (m_device == nullptr)
        {
            return;
        }
        m_device->WaitIdle();
    }

    ID3D12Device* DX12Renderer::GetDevice() const
    {
        return m_device->GetDevice();
    }

    ID3D12CommandQueue* DX12Renderer::GetCommandQueue() const
    {
        return m_device->GetQueue();
    }

    ID3D12GraphicsCommandList* DX12Renderer::GetCommandList() const
    {
        return m_commands->GetList();
    }

    ID3D12DescriptorHeap* DX12Renderer::GetSrvHeap() const
    {
        return m_srvAllocator->GetHeap();
    }

    uint32_t DX12Renderer::GetFrameCount() const
    {
        return kFrameCount;
    }

    uint32_t DX12Renderer::GetBackBufferFormat() const
    {
        return static_cast<uint32_t>(kBackBufferFormat);
    }

    bool DX12Renderer::AllocateSrv(uint64_t& outCpuHandle, uint64_t& outGpuHandle)
    {
        uint32_t index = 0;
        if (!m_srvAllocator->Allocate(index))
        {
            return false;
        }

        outCpuHandle = m_srvAllocator->GetCpuHandle(index).ptr;
        outGpuHandle = m_srvAllocator->GetGpuHandle(index).ptr;
        return true;
    }

    void DX12Renderer::FreeSrv(uint64_t cpuHandle)
    {
        D3D12_CPU_DESCRIPTOR_HANDLE handle = {};
        handle.ptr = static_cast<SIZE_T>(cpuHandle);
        uint32_t index = m_srvAllocator->GetIndexFromCpuHandle(handle);

        // 지금 기록 중인 프레임이 끝나는 펜스 값 = 마지막으로 Signal 한 값 + 1
        m_deferredRelease->ReleaseSrv(index, m_device->GetLastSignaledValue() + 1);
    }
}
