#include "Renderer/DX12/DX12Renderer.h"

#include "CommandContext.h"
#include "DX12Device.h"
#include "DeferredReleaseQueue.h"
#include "DepthViewPass.h"
#include "DescriptorAllocator.h"
#include "FrameConstants.h"
#include "MeshBufferCache.h"
#include "ScenePipeline.h"
#include "SceneViewTarget.h"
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
    const uint32_t kDsvHeapCapacity = 4;
    const uint32_t kSrvHeapCapacity = 256;
    const float kBackBufferClearColor[4] = { 0.10f, 0.10f, 0.12f, 1.0f };
    // 한 프레임에 쓸 상수 버퍼 크기. 오브젝트 하나에 256바이트라서 약 1000개까지 그릴 수 있다
    // 오브젝트 상수(256바이트 단위)와 인스턴스 배열이 같이 쓴다. 인스턴싱을 끄고 오브젝트 약 4000개까지 들어간다
    const uint32_t kConstantBytesPerFrame = 1024 * 1024;
    // 깊이맵 보기에서 이 거리(월드 단위)부터 흰색. 기본 씬과 Test Grid가 잘 보이는 값으로 정했다
    const float kDepthViewMaxDistance = 30.0f;

    // 조명: 빛이 나아가는 방향(위 앞쪽에서 비스듬히 내려옴)과 ambient 밝기
    const le::core::Vec3 kLightDirection(0.4f, -1.0f, 0.6f);
    const float kAmbient = 0.2f;
    // 선택 하이라이트 색 (주황)
    const scene::Color kHighlightColor = { 1.0f, 0.6f, 0.1f, 1.0f };

    // 이 오브젝트를 그려야 하는지. 일반 그리기와 하이라이트가 같은 조건을 쓴다
    // 그리지 않는 것: 없는 ID, 지울 표시, 비활성, 메시 없음(Empty), 안 보이기
    static const scene::SceneObject* FindDrawableObject(const scene::Scene& scene, core::ObjectId id)
    {
        const scene::SceneObject* object = scene.FindObject(id);
        if (object == nullptr || scene.IsPendingDestroy(id))
        {
            return nullptr;
        }
        if (!object->active || !object->hasMeshRenderer || !object->meshRenderer.visible)
        {
            return nullptr;
        }
        return object;
    }

    // 오브젝트의 월드 AABB가 절두체 안에 있는지 (밖이면 그리지 않는다)
    static bool IsInFrustum(const scene::SceneObject& object, const scene::MeshLibrary& meshes,
                            const core::Frustum& frustum)
    {
        core::AABB localBounds;
        if (!meshes.GetMeshBounds(object.meshRenderer.mesh, localBounds))
        {
            return true; // 상자를 모르면 일단 그린다
        }
        core::AABB worldBounds = core::TransformBounds(localBounds, object.transform.GetWorldMatrix());
        return core::IsAABBInFrustum(frustum, worldBounds);
    }

    // 오브젝트 하나의 셰이더 데이터 (월드, 법선 행렬, 색). 일반 그리기와 인스턴싱이 같이 쓴다
    //   법선 행렬 = world의 역행렬의 전치. 셰이더로 넘기는 행렬은 전부 한 번 더 전치한다
    static ObjectConstantData MakeObjectData(const core::Mat4& world, const scene::Color& color)
    {
        ObjectConstantData objectData;
        core::Mat4 normalMatrix = core::Mat4::Transpose(core::Mat4::Inverse(world));
        objectData.world = core::Mat4::Transpose(world);
        objectData.normalMatrix = core::Mat4::Transpose(normalMatrix);
        objectData.color[0] = color.r;
        objectData.color[1] = color.g;
        objectData.color[2] = color.b;
        objectData.color[3] = color.a;
        return objectData;
    }

    // GPU 인스턴싱 묶음 하나: 같은 메시를 쓰는 오브젝트들의 데이터
    struct InstanceBatch
    {
        scene::MeshId mesh;
        std::vector<ObjectConstantData> instances;
    };

    // 묶음 하나를 DrawIndexedInstanced 한 번으로 그린다. 그렸으면 true
    static bool DrawInstanceBatch(ID3D12GraphicsCommandList* commandList, MeshBufferCache& meshCache,
                                  FrameConstants& frameConstants, const scene::MeshLibrary& meshes,
                                  const InstanceBatch& batch)
    {
        // 1. GPU 버퍼 (처음이면 여기서 업로드)
        const core::MeshData* meshData = meshes.GetMesh(batch.mesh);
        if (meshData == nullptr)
        {
            return false;
        }
        const MeshGpuBuffers* buffers = meshCache.GetOrCreate(commandList, batch.mesh, *meshData);
        if (buffers == nullptr)
        {
            return false;
        }

        // 2. 인스턴스 배열을 한 번에 올리고 루트 SRV(t0)로 넘긴다
        uint32_t bytes = static_cast<uint32_t>(sizeof(ObjectConstantData) * batch.instances.size());
        uint64_t instanceAddress = frameConstants.Push(batch.instances.data(), bytes);
        if (instanceAddress == 0)
        {
            return false;
        }
        commandList->SetGraphicsRootShaderResourceView(kRootParamInstances, instanceAddress);

        // 3. 그리기: 인스턴스 수만큼 한 번에
        commandList->IASetVertexBuffers(0, 1, &buffers->vertexView);
        commandList->IASetIndexBuffer(&buffers->indexView);
        commandList->DrawIndexedInstanced(buffers->indexCount, static_cast<UINT>(batch.instances.size()), 0, 0, 0);
        return true;
    }

    // 메시 하나를 그린다: 오브젝트 상수 올리기 → 루트 CBV 지정 → 버퍼 지정 → DrawIndexed
    // 실제로 그렸으면 true (드로우콜 수를 세려고)
    static bool DrawMesh(ID3D12GraphicsCommandList* commandList, MeshBufferCache& meshCache,
                         FrameConstants& frameConstants, const scene::MeshLibrary& meshes,
                         scene::MeshId meshId, const core::Mat4& world, const scene::Color& color)
    {
        // 1. CPU 메시 데이터와 GPU 버퍼 (처음이면 여기서 업로드)
        const core::MeshData* meshData = meshes.GetMesh(meshId);
        if (meshData == nullptr)
        {
            return false;
        }
        const MeshGpuBuffers* buffers = meshCache.GetOrCreate(commandList, meshId, *meshData);
        if (buffers == nullptr)
        {
            return false;
        }

        // 2. 오브젝트 상수
        ObjectConstantData objectData = MakeObjectData(world, color);

        uint64_t objectAddress = frameConstants.Push(&objectData, sizeof(objectData));
        if (objectAddress == 0)
        {
            return false;
        }

        // 3. 그리기
        commandList->SetGraphicsRootConstantBufferView(kRootParamObjectConstants, objectAddress);
        commandList->IASetVertexBuffers(0, 1, &buffers->vertexView);
        commandList->IASetIndexBuffer(&buffers->indexView);
        commandList->DrawIndexedInstanced(buffers->indexCount, 1, 0, 0, 0);
        return true;
    }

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
        m_depthViewPass = std::make_unique<DepthViewPass>(*m_device);
        if (!m_depthViewPass->Init(shaderDirectory))
        {
            return false;
        }
        m_meshCache = std::make_unique<MeshBufferCache>(*m_device, *m_deferredRelease);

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
        if (m_depthViewPass != nullptr)
        {
            m_depthViewPass->Shutdown();
        }
        m_depthViewPass.reset();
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

        // 1. 프레임 상수: 투영 행렬은 씬 뷰 텍스처의 종횡비로 만든다 (패널 크기가 바뀌어도 찌그러지지 않게)
        float aspectRatio = static_cast<float>(m_sceneView->GetWidth()) / static_cast<float>(m_sceneView->GetHeight());
        core::Mat4 projection = core::Mat4::PerspectiveFovLH(core::ToRadians(camera.verticalFovDegrees), aspectRatio,
                                                             camera.nearPlane, camera.farPlane);
        core::Mat4 viewProjection = camera.view * projection;

        FrameConstantData frameData;
        frameData.viewProjection = core::Mat4::Transpose(viewProjection);
        frameData.lightDirection = core::Normalize(kLightDirection);
        frameData.ambient = kAmbient;
        uint64_t frameAddress = m_frameConstants->Push(&frameData, sizeof(frameData));
        if (frameAddress == 0)
        {
            return;
        }

        // 2. 씬 뷰 텍스처에 그리기 시작
        m_stats = RenderStats();
        m_sceneView->BeginRender(commandList);
        m_pipeline->Bind(commandList, ScenePipelineKind::Lit);
        commandList->SetGraphicsRootConstantBufferView(kRootParamFrameConstants, frameAddress);

        // 3. 씬의 오브젝트를 만든 순서대로 그린다
        //    3-1. 그릴 오브젝트를 고른다. 절두체 컬링이 켜져 있으면 화면 밖 오브젝트는 뺀다
        //         [주의] 포인터는 이 함수 안에서만 쓴다 (프레임을 넘겨 들고 있지 않는다)
        core::Frustum frustum = core::Frustum::FromViewProjection(viewProjection);
        std::vector<const scene::SceneObject*> visibleObjects;
        const std::vector<core::ObjectId>& objectIds = scene.GetObjectIds();
        for (size_t i = 0; i < objectIds.size(); ++i)
        {
            const scene::SceneObject* object = FindDrawableObject(scene, objectIds[i]);
            if (object == nullptr)
            {
                continue;
            }

            m_stats.totalObjects = m_stats.totalObjects + 1;
            if (m_settings.frustumCulling && !IsInFrustum(*object, meshes, frustum))
            {
                m_stats.culledObjects = m_stats.culledObjects + 1;
                continue;
            }
            visibleObjects.push_back(object);
        }

        if (m_settings.instancing)
        {
            //    3-2a. GPU 인스턴싱: 같은 MeshId끼리 묶어서 묶음마다 한 번만 그린다
            //          묶음 수는 도형 종류 수 정도라서 목록을 직접 찾아도 충분하다
            std::vector<InstanceBatch> batches;
            for (size_t i = 0; i < visibleObjects.size(); ++i)
            {
                const scene::SceneObject* object = visibleObjects[i];

                int batchIndex = -1;
                for (size_t b = 0; b < batches.size(); ++b)
                {
                    if (batches[b].mesh.value == object->meshRenderer.mesh.value)
                    {
                        batchIndex = static_cast<int>(b);
                        break;
                    }
                }
                if (batchIndex < 0)
                {
                    InstanceBatch newBatch;
                    newBatch.mesh = object->meshRenderer.mesh;
                    batches.push_back(newBatch);
                    batchIndex = static_cast<int>(batches.size()) - 1;
                }

                batches[batchIndex].instances.push_back(
                    MakeObjectData(object->transform.GetWorldMatrix(), object->meshRenderer.color));
            }

            m_pipeline->Bind(commandList, ScenePipelineKind::LitInstanced);
            commandList->SetGraphicsRootConstantBufferView(kRootParamFrameConstants, frameAddress);
            for (size_t b = 0; b < batches.size(); ++b)
            {
                if (DrawInstanceBatch(commandList, *m_meshCache, *m_frameConstants, meshes, batches[b]))
                {
                    m_stats.drawnObjects = m_stats.drawnObjects + static_cast<uint32_t>(batches[b].instances.size());
                    m_stats.drawCalls = m_stats.drawCalls + 1;
                    m_stats.instanceBatches = m_stats.instanceBatches + 1;
                }
            }
        }
        else
        {
            //    3-2b. 인스턴싱 끔: 오브젝트마다 한 번씩 그린다 (M6까지의 방식)
            for (size_t i = 0; i < visibleObjects.size(); ++i)
            {
                const scene::SceneObject* object = visibleObjects[i];
                if (DrawMesh(commandList, *m_meshCache, *m_frameConstants, meshes, object->meshRenderer.mesh,
                             object->transform.GetWorldMatrix(), object->meshRenderer.color))
                {
                    m_stats.drawnObjects = m_stats.drawnObjects + 1;
                    m_stats.drawCalls = m_stats.drawCalls + 1;
                }
            }
        }

        // 3-3. 깊이맵 보기: 방금 그린 깊이를 읽어서 컬러를 흑백 깊이 화면으로 덮어쓴다
        //      하이라이트는 그다음에 그려서 깊이 화면에서도 무엇을 골랐는지 보이게 한다
        if (m_settings.debugView == DebugView::Depth)
        {
            // far가 흰색 거리보다 짧으면 far까지를 0 ~ 1로 쓴다 (안 그러면 화면 전체가 어둡게만 보인다)
            float maxDistance = kDepthViewMaxDistance;
            if (camera.farPlane < maxDistance)
            {
                maxDistance = camera.farPlane;
            }
            m_sceneView->BeginDepthRead(commandList);
            m_depthViewPass->Draw(commandList, m_sceneView->GetDepthSrv(), camera.nearPlane, camera.farPlane,
                                  maxDistance);
            m_sceneView->EndDepthRead(commandList);
        }

        // 4. 선택 하이라이트: 선택된 오브젝트를 와이어프레임으로 한 번 더 그린다
        if (!selected.empty())
        {
            m_pipeline->Bind(commandList, ScenePipelineKind::Highlight);
            // 루트 시그니처를 다시 지정해서 프레임 상수도 다시 넣어야 한다
            commandList->SetGraphicsRootConstantBufferView(kRootParamFrameConstants, frameAddress);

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
                             object->transform.GetWorldMatrix(), kHighlightColor))
                {
                    m_stats.drawCalls = m_stats.drawCalls + 1;
                }
            }
        }

        m_sceneView->EndRender(commandList);

        // 5. 이 다음에 ImGui가 백버퍼에 그리기 때문에 렌더 타깃을 백버퍼로 되돌려 둔다
        D3D12_CPU_DESCRIPTOR_HANDLE rtv = m_swapChain->GetRtv(m_frameIndex);
        commandList->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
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
        m_sceneView->Resize(width, height);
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
