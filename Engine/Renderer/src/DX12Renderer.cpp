#include "Renderer/DX12/DX12Renderer.h"

#include "CommandContext.h"
#include "DX12Device.h"
#include "DeferredReleaseQueue.h"
#include "DebugViewPass.h"
#include "DescriptorAllocator.h"
#include "FrameConstants.h"
#include "MeshBufferCache.h"
#include "NormalDepthPass.h"
#include "SsaoPass.h"
#include "TextureCache.h"
#include "SceneDrawing.h"
#include "ScenePipeline.h"
#include "SceneViewTarget.h"
#include "ShadowMapPass.h"
#include "SkyboxPass.h"
#include "ShaderConstants.h"
#include "SwapChain.h"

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
        m_skyboxPass = std::make_unique<SkyboxPass>(*m_device, *m_srvAllocator, *m_deferredRelease);
        if (!m_skyboxPass->Init(shaderDirectory))
        {
            return false;
        }
        m_meshCache = std::make_unique<MeshBufferCache>(*m_device, *m_deferredRelease);
        // 텍스처는 셰이더 폴더 옆의 textures 폴더에 복사된다 (App/CMakeLists.txt)
        m_textureCache = std::make_unique<TextureCache>(*m_device, *m_srvAllocator, *m_deferredRelease);
        m_textureCache->Init(shaderDirectory + L"..\\textures\\");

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

        ID3D12GraphicsCommandList* commandList = m_commands->GetList();

        // 1. 카메라 행렬: 투영 행렬은 씬 뷰 텍스처의 종횡비로 만든다 (패널 크기가 바뀌어도 찌그러지지 않게)
        float aspectRatio = static_cast<float>(m_sceneView->GetWidth()) / static_cast<float>(m_sceneView->GetHeight());
        core::Mat4 projection = core::Mat4::PerspectiveFovLH(core::ToRadians(camera.verticalFovDegrees), aspectRatio,
                                                             camera.nearPlane, camera.farPlane);
        core::Mat4 viewProjection = camera.view * projection;

        // 2. 그릴 오브젝트를 고른다
        //    drawableObjects: 그릴 수 있는 전부 (섀도우 패스용. 화면 밖 오브젝트도 화면 안에 그림자를 드리울 수 있다)
        //    visibleObjects: 그중 카메라 절두체 안 (메인 패스용. 컬링이 꺼져 있으면 전부)
        m_stats = RenderStats();
        core::Frustum frustum = core::Frustum::FromViewProjection(viewProjection);
        std::vector<const scene::SceneObject*> drawableObjects = CollectDrawableObjects(scene);
        std::vector<const scene::SceneObject*> visibleObjects;
        for (size_t i = 0; i < drawableObjects.size(); ++i)
        {
            const scene::SceneObject* object = drawableObjects[i];
            m_stats.totalObjects = m_stats.totalObjects + 1;
            if (m_settings.frustumCulling && !IsInFrustum(*object, meshes, frustum))
            {
                m_stats.culledObjects = m_stats.culledObjects + 1;
                continue;
            }
            visibleObjects.push_back(object);
        }

        // 3. 빛 행렬: 씬 전체 상자에 맞춘다. 그릴 것이 없으면 그림자도 없다
        core::Vec3 lightDirection = MakeLightDirection(m_settings.lightYaw, m_settings.lightPitch);
        core::AABB sceneBounds;
        bool drawShadows = m_settings.shadows && ComputeObjectsBounds(drawableObjects, meshes, sceneBounds);
        core::Mat4 lightViewProjection = core::Mat4::Identity();
        float shadowTexelWorldSize = 0.0f;
        if (drawShadows)
        {
            lightViewProjection = MakeDirectionalLightViewProjection(lightDirection, sceneBounds);
            shadowTexelWorldSize = ComputeShadowTexelWorldSize(sceneBounds, m_shadowMapPass->GetSize());
        }

        // 4. 프레임 상수 두 벌: 섀도우 패스(빛 시점)와 메인 패스(카메라 시점)
        uint64_t shadowFrameAddress = 0;
        uint64_t frameAddress = 0;
        if (!PushFrameConstants(camera.view, viewProjection, lightViewProjection, lightDirection, drawShadows,
                                shadowTexelWorldSize, shadowFrameAddress, frameAddress))
        {
            return;
        }

        // 5. 섀도우 패스: 빛 시점에서 깊이만 그린다. 그림자를 꺼도 지우기와 상태 전환은 해서
        //    메인 패스가 항상 "읽을 수 있는 상태"의 섀도우맵을 받게 한다
        m_shadowMapPass->Begin(commandList);
        if (drawShadows)
        {
            ScenePassBindings shadowBindings;
            shadowBindings.frameAddress = shadowFrameAddress;
            RenderStats shadowStats;
            DrawObjectList(commandList, *m_pipeline, ScenePipelineKind::ShadowDepth,
                           ScenePipelineKind::ShadowDepthInstanced, shadowBindings, *m_meshCache, *m_frameConstants,
                           meshes, drawableObjects, m_settings.instancing, shadowStats);
            m_stats.shadowDrawCalls = shadowStats.drawCalls;
        }
        m_shadowMapPass->End(commandList);

        // 6. 메인 패스와 프리패스가 같이 쓰는 바인딩
        ScenePassBindings bindings;
        bindings.frameAddress = frameAddress;
        bindings.shadowMap = m_shadowMapPass->GetSrv();
        bindings.msaa = false; // 프리패스는 항상 1x. 메인 패스 전에 m_settings.msaa로 바꾼다

        // 7. 노멀 + 깊이 프리패스: 화면에 보이는 오브젝트의 뷰 공간 노멀과 깊이 (필요할 때만)
        if (NeedsPrepass() && m_normalDepthPass->IsReady())
        {
            m_normalDepthPass->Begin(commandList);
            RenderStats prepassStats;
            DrawObjectList(commandList, *m_pipeline, ScenePipelineKind::NormalDepth,
                           ScenePipelineKind::NormalDepthInstanced, bindings, *m_meshCache, *m_frameConstants, meshes,
                           visibleObjects, m_settings.instancing, prepassStats);
            m_stats.prepassDrawCalls = prepassStats.drawCalls;
            m_normalDepthPass->End(commandList);

            // 7-1. SSAO + 블러: 프리패스 노멀 / 깊이 → AO
            if (NeedsSsao() && m_ssaoPass->IsReady())
            {
                m_ssaoPass->Draw(commandList, *m_frameConstants, m_normalDepthPass->GetDepthSrv(),
                                 m_normalDepthPass->GetNormalSrv(), projection, camera.nearPlane, camera.farPlane,
                                 m_settings.ssaoRadius, m_settings.ssaoIntensity);
            }
        }

        // 8. 메인 패스: 씬 뷰 텍스처에 그린다 (인스턴싱이 켜져 있으면 MeshId별로 묶어서)

        bindings.msaa = m_settings.msaa;
        bindings.aoMap = m_ssaoPass->GetResultSrv(); // 셰이더가 읽는 테이블은 항상 채운다 (SSAO를 끄면 상수로 건너뛴다)
        bindings.normalMaps = m_textureCache.get();   // 노멀맵은 메인 패스만 읽는다
        m_textureCache->UploadIfNeeded(commandList);  // 첫 프레임에만 실제로 올린다 (씬 뷰 렌더 타깃을 묶기 전에)
        m_sceneView->BeginRender(commandList, m_settings.msaa);
        DrawObjectList(commandList, *m_pipeline, ScenePipelineKind::Lit, ScenePipelineKind::LitInstanced, bindings,
                       *m_meshCache, *m_frameConstants, meshes, visibleObjects, m_settings.instancing, m_stats);

        // 8-1. 스카이박스: 오브젝트 뒤(깊이가 1로 남은 곳)에만 하늘을 그린다
        if (m_settings.skybox)
        {
            m_skyboxPass->Draw(commandList, camera.view, projection, m_settings.msaa);
        }

        // 8-2. 디버그 화면: 하이라이트는 그다음에 그려서 디버그 화면에서도 무엇을 골랐는지 보이게 한다
        DrawDebugView(commandList, camera);

        // 9. 선택 하이라이트: 선택된 오브젝트를 와이어프레임으로 한 번 더 그린다
        if (!selected.empty())
        {
            m_pipeline->Bind(commandList, ScenePipelineKind::Highlight, bindings);

            // 하이라이트는 조명 없이 색만 쓴다 (PSUnlit). 머티리얼에서 색만 채운다
            scene::Material highlightMaterial;
            highlightMaterial.baseColor = kHighlightColor;
            for (size_t i = 0; i < selected.size(); ++i)
            {
                const scene::SceneObject* object = FindDrawableObject(scene, selected[i]);
                if (object == nullptr)
                {
                    continue;
                }
                if (m_settings.frustumCulling && !IsInFrustum(*object, meshes, frustum))
                {
                    continue;
                }

                if (DrawMesh(commandList, *m_meshCache, *m_frameConstants, meshes, object->meshRenderer.mesh,
                             object->transform.GetWorldMatrix(), highlightMaterial))
                {
                    m_stats.drawCalls = m_stats.drawCalls + 1;
                }
            }
        }

        m_sceneView->EndRender(commandList);

        // 10. 이 다음에 ImGui가 백버퍼에 그리기 때문에 렌더 타깃을 백버퍼로 되돌려 둔다
        D3D12_CPU_DESCRIPTOR_HANDLE rtv = m_swapChain->GetRtv(m_frameIndex);
        commandList->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
    }

    bool DX12Renderer::PushFrameConstants(const core::Mat4& view, const core::Mat4& viewProjection,
                                          const core::Mat4& lightViewProjection,
                                          const core::Vec3& lightDirection, bool drawShadows,
                                          float shadowTexelWorldSize, uint64_t& outShadowFrameAddress,
                                          uint64_t& outFrameAddress)
    {
        // 1. 섀도우 패스용: viewProjection 자리에 빛 행렬을 넣는다. 그림자 비교는 하지 않는다
        FrameConstantData shadowFrameData;
        shadowFrameData.viewProjection = core::Mat4::Transpose(lightViewProjection);
        shadowFrameData.view = core::Mat4::Transpose(view);
        shadowFrameData.lightViewProjection = core::Mat4::Transpose(lightViewProjection);
        shadowFrameData.lightDirection = lightDirection;
        shadowFrameData.ambient = kAmbient;
        shadowFrameData.shadowEnabled = 0.0f;
        shadowFrameData.softShadows = 0.0f;
        shadowFrameData.shadowBias = 0.0f;
        shadowFrameData.shadowTexelSize = 0.0f;
        shadowFrameData.ssaoEnabled = 0.0f;
        shadowFrameData.pbrEnabled = 0.0f;
        shadowFrameData.normalMapping = 0.0f;
        shadowFrameData.shadowNormalOffset = 0.0f;
        // 카메라 위치 = 뷰 행렬의 역행렬(카메라 → 월드)의 이동 부분 (4번째 행)
        core::Mat4 cameraToWorld = core::Mat4::Inverse(view);
        shadowFrameData.cameraPosition = core::Vec3(cameraToWorld.m[3][0], cameraToWorld.m[3][1], cameraToWorld.m[3][2]);
        shadowFrameData.padding1 = 0.0f;

        // 2. 메인 패스용: 카메라 행렬과 그림자 설정
        FrameConstantData frameData = shadowFrameData;
        frameData.viewProjection = core::Mat4::Transpose(viewProjection);
        frameData.shadowEnabled = drawShadows ? 1.0f : 0.0f;
        frameData.softShadows = m_settings.softShadows ? 1.0f : 0.0f;
        frameData.shadowBias = m_settings.shadowBias;
        frameData.shadowTexelSize = 1.0f / static_cast<float>(m_shadowMapPass->GetSize());
        // normal offset: 텍셀 kShadowNormalOffsetTexels개만큼. PCF 3x3은 옆 텍셀까지 읽어서 1개보다 조금 더 민다
        frameData.shadowNormalOffset = shadowTexelWorldSize * kShadowNormalOffsetTexels;
        // 프리패스 / SSAO 텍스처가 아직 없으면(첫 프레임) 읽지 않는다
        bool useSsao = m_settings.ssao && m_normalDepthPass->IsReady() && m_ssaoPass->IsReady();
        frameData.ssaoEnabled = useSsao ? 1.0f : 0.0f;
        frameData.pbrEnabled = m_settings.pbr ? 1.0f : 0.0f;
        frameData.normalMapping = m_settings.normalMapping ? 1.0f : 0.0f;

        outShadowFrameAddress = m_frameConstants->Push(&shadowFrameData, sizeof(shadowFrameData));
        outFrameAddress = m_frameConstants->Push(&frameData, sizeof(frameData));
        if (outShadowFrameAddress == 0 || outFrameAddress == 0)
        {
            return false;
        }
        return true;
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
        return false;
    }

    void DX12Renderer::DrawDebugView(ID3D12GraphicsCommandList* commandList, const Camera& camera)
    {
        m_debugViewPass->SetMsaa(m_settings.msaa);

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
            m_debugViewPass->DrawShadowMap(commandList, m_shadowMapPass->GetSrv(), m_sceneView->GetWidth(),
                                           m_sceneView->GetHeight());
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
            m_ssaoPass->Resize(m_sceneView->GetWidth(), m_sceneView->GetHeight());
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
