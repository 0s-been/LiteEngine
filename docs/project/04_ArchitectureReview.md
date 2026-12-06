# LiteEngine 구조 시각화와 프로젝트 리뷰

작성자: 오승빈
최종 수정일: <!-- date 명령으로 확인한 날짜 -->

## 목차
1. 전체 구조 한눈에 보기
2. 모듈별 클래스 구조 (UML)
3. 주요 흐름 (시퀀스 다이어그램)
4. 적용한 원칙과 패턴 자체 평가
5. 설계 변경 기록
6. 프로젝트 리뷰
   - 6.1 현재 문제점
   - 6.2 이슈
   - 6.3 개선점
   - 6.4 렌더링 경로 비교 (M20)
   - 6.5 향후 개선 방향
7. 마치며

---

## 1. 전체 구조 한눈에 보기

아래 그림은 각 모듈의 `CMakeLists.txt`에 적은 `target_link_libraries`를 그대로 옮긴 것입니다. 화살표는 "이 모듈이 저 모듈을 안다"는 뜻입니다.

```mermaid
flowchart TB
    App["App (LiteEditor.exe)"]
    Editor["Editor"]
    Renderer["Renderer"]
    Platform["Platform"]
    Scene["Scene"]
    Core["Core"]
    imgui[("imgui")]
    backends[("imgui_backends")]
    dx12[("d3d12 / dxgi / d3dcompiler / d3dx12")]

    App --> Editor & Renderer & Platform & Scene & Core
    App -.-> imgui & backends
    Editor --> Renderer & Platform & Scene & Core
    Editor -.->|PRIVATE| imgui
    Renderer --> Scene & Core
    Renderer -.->|PRIVATE| dx12
    Platform --> Core
    Scene --> Core
```

이 그림에서 볼 점은 화살표가 전부 바깥에서 안쪽(Core 방향)으로만 간다는 것입니다. Core와 Scene에서 나가는 화살표에는 외부 라이브러리가 없습니다. 그리고 DX12 라이브러리는 PRIVATE으로 연결해서, Renderer를 쓰는 Editor에는 d3dx12 include 경로가 넘어가지 않습니다.

| 모듈 | 하는 일 | 현재 상태 (M10) |
|---|---|---|
| Core | 수학, 로그, 이벤트, ID, 기하 같은 순수 계산 | `Log`, `ILogSink`, `LE_ASSERT`, `Math`(Vec2, Vec3, Quat, Mat4), `Geometry`(Vertex, Ray, AABB 포함), `Intersect`, `Frustum`, `Primitives`(큐브, 구, 평면, 실린더), `ObjectId`, `EventBus` |
| Scene | 오브젝트, 트랜스폼, 메시 저장소, 레이캐스트 | `MeshLibrary`, `Scene`, `SceneObject`, `Transform`, `Material` |
| Platform | Win32 창과 입력을 감쌈 | `Window`, `Input`(프레임 단위 상태), `KeyCode`, `Timer` |
| Renderer | DX12를 `IRenderer` 뒤에 감춤 | `IRenderer`, `Camera`, `RenderSettings` / `RenderStats`, `DX12Renderer`와 내부 클래스 17개(패스 클래스 `DebugViewPass`, `SkyboxPass`, `ShadowMapPass`, `NormalDepthPass`, `SsaoPass`와 `RenderTexture`, `TextureCache` 포함), `TextureLoader`, `ShaderCompiler`, `SceneDrawing` |
| Editor | 선택, Undo, 카메라 같은 에디터 기능과 화면(MVP) | `Selection`, `ObjectActions`, `CommandHistory`와 Command 6개, `EditorCamera`, `Shortcuts`, `RenderSettingsStore`, UI 셸과 메뉴, Console / Objects / Inspector / Scene / Stats / Render Settings 패널(MVP) |
| App | 모든 객체를 만들고 연결하고, 메인 루프를 돌림 | `EditorApp`, `ImGuiLayer` |

### "안쪽은 바깥을 모른다"를 지키는 방법

규칙을 사람이 기억해서 지키는 건 금방 깨질 것 같아서, 빌드가 대신 막게 했습니다. 방법은 두 가지입니다.

첫째는 CMake 타깃입니다. 모듈마다 static library 타깃을 만들고, `include/` 폴더만 PUBLIC으로 열었습니다. 그러면 `target_link_libraries`에 적지 않은 모듈의 헤더는 include 경로에 아예 없어서 컴파일 에러가 납니다. M0에서 실제로 금지된 include 6가지(Scene→Platform, Platform→Scene, Platform→Renderer, Renderer→Platform, Renderer→Editor, Editor→imgui 백엔드)를 하나씩 넣어 봤고, 모두 `error C1083: 포함 파일을 열 수 없습니다`로 막혔습니다. 반대로 허용된 Renderer→Scene은 그대로 빌드됐습니다.

처음에는 위반 5개를 한꺼번에 넣고 빌드했는데 에러가 Core 하나만 나왔습니다. Core가 실패하니까 Core에 의존하는 나머지 모듈은 아예 빌드를 시도하지 않았기 때문입니다. 그래서 위반을 하나씩 따로 넣어서 다시 확인했습니다.

둘째는 include 검사 스크립트(`tools/check_includes.py`)입니다. CMake는 모듈 단위로만 막을 수 있다는 걸 하다 보니 알게 됐습니다. 예를 들어 Editor는 Renderer의 `Camera` 타입만 써야 하는데, Renderer를 링크하는 순간 `IRenderer.h`까지 다 보입니다. "imgui는 Views 폴더에서만" 같은 폴더 단위 규칙도 CMake로는 나눌 수 없습니다. 이런 규칙은 스크립트가 `#include` 줄을 읽어서 검사합니다. 컴파일은 되지만 규칙에 어긋나는 include 5가지(Scene에 `windows.h`, Core에 `d3d12.h`, Editor 일반 폴더에 `imgui.h`, Editor에 `Renderer/RendererModule.h`, Renderer에 `DirectXMath.h`)를 넣어 보니 스크립트가 5개를 모두 찾았습니다.

### 일부러 하지 않은 것

RHI 같은 별도 그래픽스 추상 계층은 만들지 않았습니다. 쓰는 API가 DX12 하나뿐이라서, `IRenderer` 인터페이스 하나로 DX12를 감추는 것으로 충분하다고 판단했습니다. 다른 API가 필요해지면 그때 Renderer 내부를 나눌 생각입니다.

컴포넌트 시스템도 만들지 않기로 했습니다. 오브젝트에 필요한 데이터가 Transform과 MeshRenderer 두 개뿐이라서, 범용 구조를 만들면 복잡도만 늘어난다고 봤습니다.

## 2. 모듈별 클래스 구조 (UML)

### 2.1 Core / Scene

```mermaid
classDiagram
    class Vec3 {
        +x, y, z
    }
    class Mat4 {
        +LookAtLH() Mat4
        +PerspectiveFovLH() Mat4
        +Transpose() Mat4
        +Inverse() Mat4
    }
    class Vertex {
        +position: Vec3
        +normal: Vec3
    }
    class MeshData {
        +vertices: vector~Vertex~
        +indices: vector~uint32~
    }
    class PrimitiveInfo {
        +type: PrimitiveType
        +name: const char*
        +create() MeshData
    }
    class MeshLibrary {
        +CreatePrimitiveMeshes()
        +GetMesh(MeshId) MeshData*
        +GetPrimitiveMesh(PrimitiveType) MeshId
    }
    class MeshId {
        +value: uint32
    }
    MeshData *-- Vertex
    Vertex --> Vec3
    PrimitiveInfo ..> MeshData : 만든다
    MeshLibrary ..> PrimitiveInfo : 표를 읽는다
    MeshLibrary *-- MeshData
    MeshLibrary ..> MeshId : 돌려준다
```

이 그림에서 볼 점은 `PrimitiveInfo` 표입니다. 도형마다 이름과 생성 함수를 한 줄씩 적어 두고, `MeshLibrary`는 이 표를 돌면서 도형을 만듭니다. 그래서 새 도형을 추가할 때 기존 코드는 표에 한 줄만 늘어납니다. Create 메뉴도 이 표를 읽습니다. M6에서 실린더를 추가할 때 실제로 Core 말고는 아무 데도 고치지 않았는데 메뉴에 나타났습니다(4.3절).

`Vec3`, `Mat4`는 DirectXMath를 감싼 단순한 구조체입니다. 처음에는 `XMFLOAT3`, `XMMATRIX`를 그대로 쓰려고 했는데, 그러면 Scene과 Renderer의 공개 헤더까지 DirectXMath를 include 해야 했습니다. DirectXMath는 `Math.cpp` 안에서만 씁니다.
M3에서 씬 쪽 클래스가 생겼습니다.

```mermaid
classDiagram
    class ObjectId {
        +index: uint32
        +generation: uint32
    }
    class EventBus {
        +Subscribe(type, handler) uint32
        +Unsubscribe(id)
        +Publish(event)
    }
    class Scene {
        +CreateObject(initial) ObjectId
        +DestroyObject(id) bool
        +FlushDestroyed()
        +FindObject(id) SceneObject*
        +RestoreObject(id, object, orderIndex) bool
        +SetObjectName(id, name) bool
        +SetObjectActive(id, active) bool
        +GetObjectIds() vector~ObjectId~
        +GetOrderIndex(id) int
    }
    class SceneObject {
        +name: string
        +active: bool
        +transform: Transform
        +hasMeshRenderer: bool
        +meshRenderer: MeshRenderer
    }
    class Transform {
        +SetPosition() / SetRotation() / SetScale()
        +GetWorldMatrix() Mat4
    }
    class MeshRenderer {
        +mesh: MeshId
        +material: Material
        +visible: bool
    }
    class Material {
        +baseColor: Color
        +metallic / roughness: float
        +normalMap: NormalMap
    }
    MeshRenderer *-- Material
    Scene *-- SceneObject : 칸(Slot) 배열
    Scene --> EventBus : 생성 / 삭제 / 이름 변경 알림
    Scene ..> ObjectId : 돌려준다
    SceneObject *-- Transform
    SceneObject *-- MeshRenderer
    MeshRenderer --> MeshId
```

이 그림에서 볼 점은 밖으로 나가는 게 `SceneObject*`가 아니라 `ObjectId`라는 것입니다. 오브젝트가 지워지면 그 칸의 `generation`이 1 올라가서, 예전 ID로 `FindObject`를 하면 `nullptr`이 나옵니다. 지워진 칸을 새 오브젝트가 다시 써도 예전 ID와 헷갈리지 않습니다.

M6에서 `RestoreObject`가 생겼습니다. Undo로 지운 오브젝트를 되살릴 때 새 ID가 아니라 원래 ID(세대 값까지 같은 것)로 되살립니다. 세대 값이 뒤로 가는 셈이라 처음에는 규칙을 깨는 것 같아 망설였습니다. 그런데 Undo / Redo는 항상 쌓인 순서의 반대로만 실행되니까, 되살리는 순간 그 칸을 다른 오브젝트가 쓰고 있을 수 없다고 판단했습니다. 혹시 쓰고 있으면 `false`를 돌려주게 했습니다.

`ObjectId`는 처음에 Scene에 두려고 했는데 Core에 있습니다. `EventBus`(Core)가 이벤트에 ID를 실어야 하는데 Core는 Scene을 모르기 때문입니다. ID는 숫자 두 개짜리 단순한 값이라 Core에 있어도 이상하지 않다고 생각했습니다.

### 2.2 Platform / Renderer

Platform은 M1과 같아서 Renderer만 그렸습니다. (Platform: `Window`가 Win32 메시지를 받아 `Input`에 전달합니다.)

```mermaid
classDiagram
    class IRenderer {
        <<interface>>
        +BeginFrame()
        +RenderScene(scene, meshes, camera, selected)
        +ResizeSceneView(w, h)
        +GetSceneViewTextureId() uint64
        +SetSettings(RenderSettings)
        +GetLastStats() RenderStats
        +EndFrame()
    }
    class DX12Renderer
    class DX12Device {
        +Signal() uint64
        +WaitIdle()
    }
    class SwapChain
    class CommandContext {
        +Begin(frameIndex)
        +Submit()
    }
    class SceneViewTarget {
        +Resize(w, h) bool
        +BeginRender() / EndRender()
        +BeginDisplay() / EndDisplay()
        +GetColorSrv()
    }
    class ScenePipeline {
        +Bind(kind, ScenePassBindings)
    }
    class DebugViewPass {
        +DrawSceneDepth / DrawShadowMap
        +DrawNormal / DrawAo
    }
    class NormalDepthPass {
        +Begin()
        +End()
    }
    class SsaoPass {
        +Draw(depth, normal, projection, radius, intensity)
        +GetResultSrv()
    }
    class RenderTexture {
        +Resize(w, h)
        +BeginWrite() / EndWrite()
    }
    class ShadowMapPass {
        +Begin()
        +BeginCascade(i)
        +End()
        +GetSrv()
    }
    class ShadowCascades {
        <<struct + 함수>>
        count, lightViewProjections[3], splitDepths
        +MakeShadowCascades(camera, distance, light, bounds)
        +MakeSingleShadowCascade(light, bounds)
    }
    class FxaaPass {
        +BeginInput() / EndInput()
        +Draw()
    }
    class GpuCullingPass {
        +Cull(batches, indexCounts, bounds, frustum)
        +DrawBatch(batchIndex)
        +ReadVisibleCount(frameIndex)
    }
    class SkyboxPass {
        +Draw(view, projection, msaa, gamma)
    }
    class IblPass {
        +PrecomputeIfNeeded(skySrv, skyFaceSize)
        +GetIrradianceSrv() / GetPrefilteredSrv() / GetBrdfLutSrv()
    }
    class ToneMapPass {
        +Draw(hdrSrv, exposure, toneMapping, gamma, passthrough)
    }
    class FrameContext {
        <<struct>>
        projection, viewProjection, frustum
        drawableObjects, visibleObjects, transparentObjects
        gpuCulling, gpuBatches
        shadowCascades, frameAddress
    }
    class MeshBufferCache {
        +GetOrCreate(MeshId) MeshGpuBuffers*
    }
    class GpuResource {
        +Transition(newState)
    }
    class DeferredReleaseQueue
    IRenderer <|.. DX12Renderer
    DX12Renderer *-- DX12Device
    DX12Renderer *-- SwapChain
    DX12Renderer *-- CommandContext
    DX12Renderer *-- SceneViewTarget
    DX12Renderer *-- ScenePipeline
    DX12Renderer *-- DebugViewPass
    DX12Renderer *-- NormalDepthPass
    DX12Renderer *-- SsaoPass
    NormalDepthPass *-- RenderTexture : 노멀, 깊이
    SsaoPass *-- RenderTexture : AO, 블러 AO
    DX12Renderer *-- ShadowMapPass
    DX12Renderer *-- SkyboxPass
    DX12Renderer *-- ToneMapPass
    DX12Renderer ..> FrameContext : 프레임마다 만들어 단계에 넘김
    SkyboxPass --> DeferredReleaseQueue : 업로드 버퍼
    DX12Renderer *-- IblPass
    DX12Renderer *-- FxaaPass
    DX12Renderer *-- GpuCullingPass
    GpuCullingPass --> DeferredReleaseQueue : 키울 때 이전 버퍼
    FxaaPass *-- RenderTexture
    DX12Renderer ..> ShadowCascades : PrepareFrame에서 계산
    FrameContext *-- ShadowCascades
    IblPass ..> SkyboxPass : 하늘 큐브맵 SRV를 받아 읽음 (DX12Renderer가 넘김)
    DX12Renderer *-- MeshBufferCache
    SceneViewTarget --> DeferredReleaseQueue : 리사이즈 시 이전 텍스처
    MeshBufferCache --> DeferredReleaseQueue : 업로드 버퍼
    SceneViewTarget *-- GpuResource
```

클래스가 10개를 넘어서 `DescriptorAllocator`, `FrameConstants`, `SwapChain`과의 관계 일부는 그림에서 뺐습니다.

M7에서 `DepthViewPass`가 생겼습니다. F6 명세의 "패스마다 클래스 하나" 규칙대로, 자기 루트 시그니처와 PSO를 스스로 들고 있고 `DX12Renderer`는 순서대로 부르기만 합니다. 셰이더 컴파일 함수가 `ScenePipeline` 안에 private으로 있어서, 두 클래스가 같이 쓰도록 `ShaderCompiler`로 꺼냈습니다. M8부터 섀도우, 스카이박스 패스가 늘어나도 같은 모양으로 붙일 생각입니다.

M8에서는 `SkyboxPass`와 `ShadowMapPass`가 생겼습니다. 스카이박스는 깊이 보기 패스처럼 자기 루트 시그니처와 PSO를 들고 있습니다. 섀도우맵은 조금 다르게 나눴습니다. 깊이만 그리는 PSO는 메인 패스와 정점 입력, 상수 버퍼, 셰이더가 같아서 `ScenePipeline`에 넣었고, `ShadowMapPass`는 텍스처와 상태 전환만 맡습니다. 처음 계획은 "패스마다 클래스 하나"였는데, 섀도우 패스에 루트 시그니처를 따로 만들면 `Mesh.hlsl`의 레지스터 배치를 두 곳에서 맞춰야 해서 이렇게 바꿨습니다. 메인 패스와 섀도우 패스가 같이 쓰는 그리기 함수는 `SceneDrawing`으로 꺼냈습니다.

M9에서는 프리패스와 SSAO가 들어왔습니다. 프리패스(`NormalDepthPass`)는 섀도우맵과 같은 이유로 PSO를 `ScenePipeline`에 두고 텍스처만 들고 있습니다. SSAO(`SsaoPass`)는 풀스크린 패스라서 디버그 화면 패스처럼 자기 루트 시그니처와 PSO를 가집니다. 정리하면 "메시를 그리는 패스는 `ScenePipeline`의 PSO를 빌려 쓰고, 화면 전체에 그리는 패스는 자기 PSO를 가진다"는 규칙이 생겼습니다. 씬 뷰 크기를 따라가는 텍스처는 `RenderTexture`로 묶었는데, 기존 `SceneViewTarget`은 MSAA resolve와 ImGui 연결이 섞여 있어서 바꾸지 않았습니다.

M10에서는 패스를 늘리지 않고 메인 셰이더와 데이터를 바꿨습니다. 노멀맵에서 고민한 건 "Scene이 텍스처를 알아도 되나"였습니다. Scene은 `NormalMap` enum(번호와 UI 이름)만 들고, 번호를 파일 이름으로 바꾸고 GPU 텍스처를 만드는 건 Renderer의 `TextureCache`가 합니다. 그래서 Scene과 Editor는 여전히 파일이나 그래픽스를 모르고, `SceneTests` / `CommandTests`도 그대로 Core와 Scene만으로 돌아갑니다. 노멀맵 종류를 늘리려면 enum, 이름 표, 파일 표 세 곳을 고쳐야 하는데, 표 크기를 `static_assert`로 검사해서 하나를 빼먹으면 빌드가 실패하게 했습니다.

M11에서는 두 가지가 바뀌었습니다. 하나는 `RenderScene`을 단계 함수(`PrepareFrame`, `RenderShadowPass`, `RenderPrepass`, `RenderMainPass`, `RenderPostProcess`)로 나눈 것입니다. 처음에는 패스마다 공통 인터페이스(`IRenderPass` 같은)를 만들어 목록으로 돌리는 방법도 생각했습니다. 그런데 패스마다 받는 입력이 전부 달라서, 공통 함수로 만들려면 결국 "모든 값을 담은 컨텍스트"를 넘겨야 합니다. 그러면 인터페이스로 얻는 것이 없어서, 순서는 `RenderScene`에 그대로 두고 단계만 함수로 나눴습니다. 단계끼리 넘기는 값은 `FrameContext` 구조체에 담았습니다. 다른 하나는 `ToneMapPass`입니다. 화면 전체에 그리는 패스라서 M9에서 정한 규칙대로 자기 루트 시그니처와 PSO를 가집니다. `SceneViewTarget`은 HDR 텍스처(씬을 그리는 곳)와 표시용 텍스처(ImGui가 읽는 곳)를 둘 다 들고 있습니다. 둘 다 씬 뷰 크기를 따라가고 리사이즈 시점이 같아서 한 클래스에 두었습니다.

M12에서는 `IblPass`가 생겼습니다. 처음으로 컴퓨트 셰이더를 쓰는 패스라서 그래픽스와 다른 루트 시그니처(컴퓨트용)와 PSO 3개를 가집니다. 결과 텍스처는 한 번 만들고 계속 읽어서 수명이 렌더러와 같습니다. 하늘을 그리는 `SkyboxPass` 안에 계산을 넣을 수도 있었지만, "하늘을 그리는 것"과 "하늘로 빛을 계산하는 것"은 바뀌는 이유가 달라서 나눴습니다. 두 클래스는 서로를 모르고, `DX12Renderer`의 `PrepareEnvironment` 단계가 하늘 큐브맵 SRV를 `IblPass`에 넘겨 줍니다. 메인 패스는 결과 SRV 세 개만 `ScenePassBindings`로 받습니다.

M13에서는 `FxaaPass`와 `ShadowCascades`가 생겼습니다. `FxaaPass`는 톤 매핑 결과를 받을 입력 텍스처가 필요해서 SSAO처럼 `RenderTexture`를 들고 있습니다. 톤 매핑 패스는 바꾸지 않고, FXAA를 켜면 톤 매핑을 FXAA 입력 텍스처에 그리게 렌더 타깃만 바꿉니다. CSM에서는 "어디를 덮을지 계산하는 것"(카메라 절두체 나누기, 구, 빛 행렬, 텍셀 스냅)과 "깊이 텍스처를 들고 상태를 바꾸는 것"을 나눴습니다. 계산은 GPU를 몰라도 돼서 `ShadowCascades`라는 구조체와 함수로 두었고, `SceneDrawing`에 있던 빛 행렬 함수도 여기로 옮겼습니다. `ShadowMapPass`는 텍스처 한 장에서 3장짜리 배열로 바뀌었습니다. 장마다 텍스처를 따로 만들면 메인 셰이더가 SRV 3개를 받아야 하는데, 배열이면 SRV 하나로 받고 장 번호만 고르면 됩니다. 디버그 화면은 배열을 `Texture2D`로 읽을 수 없어서 섀도우맵 보기만 엔트리 함수와 PSO를 따로 두었습니다.

M14에서는 새 클래스를 만들지 않고 기존 구조를 넓혔습니다. 알베도는 노멀맵과 같은 방식입니다. Scene은 `AlbedoMap` 번호와 이름만 알고, 번호 → 파일은 `TextureCache`가 정합니다. 시차 매핑에 쓰는 높이맵은 따로 고르게 하지 않고 노멀맵 알파 채널에 넣었습니다. 높이와 노멀은 항상 같은 무늬여야 하는데, 따로 고르게 하면 어긋난 조합이 생길 수 있어서 한 파일로 묶었습니다. 반대로 알베도는 노멀맵과 따로 고르게 했습니다. 색과 요철은 서로 다른 성질이라 "벽돌 요철 + 단색"도 의미가 있기 때문입니다.

M15도 새 클래스 없이 `RenderMainPass` 안의 단계를 하나 늘렸습니다. 반투명은 셰이더가 메인 패스와 같고 블렌딩과 깊이 쓰기만 달라서 `ScenePipeline`에 PSO 종류(`Transparent`)를 하나 더했습니다. 어떤 오브젝트가 반투명인지는 `PrepareFrame`이 목록을 나눌 때 한 번만 정하고(`IsTransparentObject`), 뒤 단계들은 `FrameContext`의 목록(`drawableObjects`, `visibleObjects`, `transparentObjects`)만 봅니다. 그래서 섀도우 패스와 프리패스는 고치지 않아도 반투명이 빠집니다.

M16에서는 `GpuCullingPass`가 생겼습니다. 컴퓨트 루트 시그니처와 PSO 두 개, 결과 버퍼, 커맨드 시그니처(`ExecuteIndirect`가 버퍼를 어떻게 읽을지)를 한곳에 모았습니다. 프레임 순서에는 섀도우 패스와 프리패스 사이에 `RunGpuCulling` 단계를 넣었습니다. 프리패스와 메인 패스가 같은 카메라 절두체를 쓰니까 컬링은 한 번만 하고, 두 패스는 `FrameContext.gpuCulling`을 보고 `DrawObjectList` 대신 `DrawGpuCulledBatches`로 그립니다. 그래서 CPU 경로와 GPU 경로가 "그릴 목록을 누가 정하느냐"만 다르고, PSO(인스턴싱 버전)와 셰이더는 똑같습니다. 컴퓨트 셰이더가 결과를 인스턴싱 정점 셰이더가 읽던 배열 모양(`ObjectConstantData`) 그대로 쓰기 때문에 `Mesh.hlsl`은 고치지 않았습니다. 묶음마다 결과 배열의 시작 위치를 t0 주소로 넘겨서, 셰이더는 지금처럼 `instances[SV_InstanceID]`로 읽습니다.

```mermaid
sequenceDiagram
    participant CPU as DX12Renderer (CPU)
    participant CS as GpuCulling.hlsl (컴퓨트)
    participant GPU as 프리패스 / 메인 패스
    CPU->>CPU: 불투명 전부를 묶음으로 (컬링 안 함)
    CPU->>CS: 인스턴스, 로컬 상자, 인자 초기값 업로드
    CS->>CS: CSResetArgs (인스턴스 수 = 0)
    CS->>CS: CSCull (보이면 InterlockedAdd, 결과 배열에 복사)
    CS-->>GPU: 결과 배열 (t0), 그리기 인자 버퍼
    CPU->>GPU: 묶음마다 ExecuteIndirect (개수는 GPU 버퍼에서)
    CS-->>CPU: 그리기 인자 복사본 (2프레임 뒤에 통계로 읽음)
```

M17에서는 빛을 MeshRenderer와 같은 방식으로 `SceneObject`의 멤버(`hasLight`, `light`)로 넣었습니다. 범용 컴포넌트 시스템을 만들지 않는다는 처음 결정을 그대로 따랐고, 덕분에 복제(값 복사), 삭제 / Undo(오브젝트 통째로 저장), 이름 바꾸기 같은 기존 기능이 빛에도 그대로 동작했습니다. 대신 `SceneObject`에 "있을 수도 없을 수도 있는" 부분이 두 개가 되어서, 세 번째가 생기면 그때는 컴포넌트 목록을 생각해 봐야 할 것 같습니다. 렌더러 쪽은 빛을 Scene에서 직접 읽지 않고 `PrepareFrame`에서 `LightData` 배열로 한 번 바꿉니다. 셰이더가 쓰는 모양(위치, 방향, cos 각도)과 Scene이 저장하는 모양(Transform, 각도)이 달라서, 바꾸는 곳을 한 군데(`CollectLights`)로 모았습니다. 이 배열은 M18, M19에서도 그대로 씁니다.

M18 디퍼드 렌더링은 아래처럼 메인 패스 앞에 G-Buffer 패스를 하나 더 두고, 메인 패스의 "불투명 그리기"만 조명 패스로 바꿨습니다. 그 뒤(하늘, 반투명, 하이라이트)는 두 방식이 같습니다.

```mermaid
flowchart LR
    subgraph Forward
        F1[불투명 오브젝트<br/>GetSurface + LightSurface] --> F2[하늘 / 반투명 / 아이콘 / 하이라이트]
    end
    subgraph Deferred
        D1[G-Buffer 패스<br/>GetSurface만] --> D2[G-Buffer 4장]
        D2 --> D3[조명 패스: 화면 삼각형 1개<br/>LightSurface]
        D3 --> D4[하늘 / 반투명 / 아이콘 / 하이라이트]
    end
```

나누면서 가장 신경 쓴 것은 조명 코드를 한 군데에만 두는 것이었습니다. 셰이더에서 `ShadeSurface`를 `GetSurface`와 `LightSurface`로 나누고 그 사이에 `SurfaceData` 구조체를 뒀더니, G-Buffer가 저장할 것도 "`SurfaceData`에서 다시 만들 수 없는 값"으로 바로 정해졌습니다. 월드 위치는 깊이와 역행렬로 되돌릴 수 있어서 따로 저장하지 않았습니다. C++ 쪽은 `GBufferPass`가 텍스처와 Begin / End만 맡고, PSO는 메시 입력과 루트 시그니처가 같아서 예전처럼 `ScenePipeline`에 넣었습니다(프리패스, 섀도우와 같은 방식). 조명 패스도 같은 루트 시그니처를 써서 섀도우맵, IBL, 빛 목록을 새로 연결하지 않아도 됐습니다. 대신 루트 파라미터가 15개로 늘어서, 패스마다 안 쓰는 칸이 많아진 것은 아쉬운 점입니다.

M19 포워드+는 새 PSO를 만들지 않았습니다. 같은 `PSMain`이 프레임 상수(`forwardPlus.x`)를 보고 "빛 전체"와 "타일 목록" 중 어느 쪽을 돌지 고릅니다. 빛 컬링은 GPU 컬링(M16)처럼 자기 루트 시그니처를 가진 컴퓨트 패스(`LightCullingPass`)로 따로 두었고, 메인 패스와는 결과 버퍼 주소(t13) 하나로만 이어집니다. 타일의 모양은 원래 잘린 피라미드인데 계산하기 쉬운 상자로 감쌌습니다. 상자가 조금 더 커서 실제로는 닿지 않는 빛이 들어갈 수 있지만, 닿는 빛이 빠지지는 않아서 결과 화면은 포워드와 같습니다(MSAA를 끄면 픽셀 차이 0).

```mermaid
flowchart LR
    P[프리패스 깊이] --> C[빛 컬링 CS<br/>타일마다 깊이 범위 → 상자 vs 빛 구]
    L[빛 목록 t8] --> C
    C --> T[타일 빛 목록 t13]
    T --> M[메인 패스 PSMain<br/>자기 타일의 빛만]
    L --> M
```

이 그림에서 볼 점은 `DX12Renderer`가 직접 하는 일이 거의 없다는 것입니다. M1에서는 한 파일(462줄)에 다 있었는데, 바뀌는 이유별로 나눴습니다. 스왑체인은 창 크기 때문에, `SceneViewTarget`은 패널 크기 때문에, `ScenePipeline`은 셰이더 때문에 바뀝니다. `DX12Renderer`는 이것들을 프레임 순서대로 부르기만 합니다.

`GpuResource`는 리소스와 현재 상태를 같이 들고 있어서, 상태 전환을 `Transition()` 하나로만 합니다. 씬 뷰 텍스처는 매 프레임 SRV → RT → SRV로 바뀌는데, 상태를 직접 기억하는 대신 이 클래스에 맡겼습니다.

### 2.3 Editor Services

```mermaid
classDiagram
    class Selection {
        +Select(id)
        +Toggle(id)
        +Clear()
        +Contains(id) bool
        +GetSelected() vector~ObjectId~
    }
    class ObjectActions {
        +CreatePrimitive(type)
        +CreateEmpty()
        +DuplicateSelected()
        +DeleteSelected()
        +Rename(id, name)
        +SetActive(id, active)
        +CommitTransform(id, before, after)
        +CommitMaterial(id, before, after)
        +NewScene()
    }
    class CommandHistory
    class EventBus
    class Scene
    Selection --> EventBus : SelectionChanged 발행, ObjectDestroyed 구독
    ObjectActions --> CommandHistory : Command 실행
    ObjectActions --> Scene : 읽기 (Command 만들 값)
    ObjectActions --> Selection : 새로 만든 것을 선택
```

`ObjectActions`는 계획에 없던 클래스입니다. Create 메뉴(`EditorShellPresenter`)와 Objects 우클릭 메뉴(`ObjectListPresenter`)가 같은 일을 하는데, 각자 Scene을 고치면 같은 코드가 두 벌이 됩니다. 그래서 한 곳에 모았습니다.

M3에서 "M6에서는 이 클래스 안만 Command 실행으로 바꾸면 될 것 같다"고 적었는데, 실제로 메뉴와 우클릭 쪽은 거의 그대로였습니다. 바뀐 곳은 Inspector였습니다. Inspector는 M3에서 Scene 값을 직접 고치고 있어서, 드래그 한 번을 Command 하나로 묶으려면 `OnEditBegin` / `OnEditEnd`를 새로 받아야 했습니다. 그리고 `CreatePrimitive`가 원래 새 `ObjectId`를 돌려줬는데, 예제 씬 말고는 쓰는 곳이 없어서 돌려주지 않게 바꿨습니다.

M6에서 Command 쪽 클래스가 생겼습니다.

```mermaid
classDiagram
    class ICommand {
        <<interface>>
        +Execute()
        +Undo()
        +GetName() const char*
    }
    class CommandHistory {
        +Execute(command)
        +Undo()
        +Redo()
        +GetUndoName() / GetRedoName()
        +Clear()
    }
    class CreateObjectCommand {
        +GetCreatedIds()
    }
    class DeleteObjectCommand
    class RenameCommand
    class SetTransformCommand
    class SetMaterialCommand
    class SetActiveCommand
    class Scene
    CommandHistory o-- ICommand : undo / redo 스택 (최대 100)
    ICommand <|.. CreateObjectCommand
    ICommand <|.. DeleteObjectCommand
    ICommand <|.. RenameCommand
    ICommand <|.. SetTransformCommand
    ICommand <|.. SetMaterialCommand
    ICommand <|.. SetActiveCommand
    CreateObjectCommand --> Scene
    DeleteObjectCommand --> Scene : 스냅샷, RestoreObject
```

이 그림에서 볼 점은 `CommandHistory`가 Command의 종류를 전혀 모른다는 것입니다. `Execute`, `Undo`, `GetName`만 부릅니다. 그리고 모든 Command는 오브젝트를 포인터가 아니라 `ObjectId`로 들고 있습니다. 오브젝트가 중간에 지워졌다가 같은 ID로 되살아나도 찾을 수 있게 하려는 것입니다.

Redo는 `Execute`를 한 번 더 부르는 것으로 정했습니다. 그래서 `CreateObjectCommand::Execute`는 처음과 두 번째가 다르게 동작합니다. 처음에는 새로 만들고 ID를 기억하고, 두 번째부터는 기억한 ID로 되살립니다. `Redo()`를 따로 두는 방법도 생각했는데, 대부분의 Command는 Execute와 Redo가 똑같아서 하나로 했습니다.

M4에서 입력을 쓰는 서비스 두 개가 생겼습니다.

```mermaid
classDiagram
    class Input {
        +NewFrame()
        +IsDown() / IsPressed() / IsReleased()
        +GetMouseDeltaX() / GetWheelDelta()
    }
    class Shortcuts {
        +Update(input, keyboardBlocked)
        +WasTriggered(action) bool
        +GetLabel(action) string
    }
    class EditorCamera {
        +Update(input, dt, hovered, keyboardBlocked)
        +Focus(target, radius)
        +GetCamera() Camera
    }
    class Camera {
        +view: Mat4
        +verticalFovDegrees
    }
    Shortcuts --> Input : 읽기만
    EditorCamera --> Input : 읽기만
    Shortcuts --> ObjectActions : Delete, Ctrl+N
    Shortcuts --> EditorCamera : F 포커스
    EditorCamera ..> Camera : 만들어 준다
```

`Input`은 상태 저장, `Shortcuts`는 해석, `EditorCamera`는 사용으로 나눴습니다. 키 배치를 바꾸려면 `Shortcuts`의 표만 고치면 되고, 메뉴에 보이는 "Ctrl+N" 글자도 같은 표에서 나와서 실제 키와 어긋나지 않습니다.

`EditorCamera`는 카메라를 "피벗 + yaw / pitch + 거리"로 들고 있습니다. 궤도 회전은 피벗을 고정하고 방향만 바꾸고, 둘러보기는 위치를 고정하고 방향을 바꾼 뒤 피벗을 다시 계산합니다. 표현 하나로 조작 다섯 개를 다 처리할 수 있어서 이렇게 했습니다.

`Selection`은 `ObjectDestroyed`를 구독해서, 지워진 오브젝트를 선택 목록에서 스스로 뺍니다. 삭제하는 쪽이 "선택에서도 빼 줘"를 따로 부르지 않아도 됩니다.
### 2.4 Editor UI (MVP)

```mermaid
classDiagram
    class IPanel {
        <<interface>>
        +GetName() const char*
        +Draw(open)
    }
    class ILogSink {
        <<interface>>
        +OnLog(level, message)
    }
    class EditorShellView {
        +AddPanel(panel)
        +Draw()
    }
    class EditorShellPresenter {
        +OnNewSceneClicked()
        +OnCreatePrimitiveClicked(type)
        +OnDeleteClicked()
        +OnExitClicked()
    }
    class ObjectListPresenter {
        +GetItems() vector~ObjectListItem~
        +OnClicked(id, ctrl)
        +OnRename(id, name)
    }
    class InspectorPresenter {
        +GetState() InspectorState
        +OnPositionChanged(v)
        +OnRotationChanged(degrees)
    }
    class ConsoleView
    class ConsolePresenter {
        +GetVisibleLines() vector~ConsoleLine~
        +OnFilterChanged(text)
        +OnLevelToggled(level, shown)
        +OnClearClicked()
    }
    class ObjectListView
    class InspectorView
    class SceneView
    EditorShellView --> EditorShellPresenter
    EditorShellView o-- IPanel : 패널 목록
    IPanel <|.. ConsoleView
    IPanel <|.. ObjectListView
    IPanel <|.. InspectorView
    IPanel <|.. SceneView
    ConsoleView --> ConsolePresenter
    ObjectListView --> ObjectListPresenter
    InspectorView --> InspectorPresenter
    ILogSink <|.. ConsolePresenter
```

이 그림에서 볼 점은 화살표가 View에서 Presenter로만 간다는 것입니다. Presenter는 View를 모르고 ImGui도 include 하지 않습니다. `ConsolePresenter`는 `ILogSink`로 Log에 등록되어 로그를 모으고, 레벨과 글자 필터를 적용한 목록을 만듭니다. `ConsoleView`는 그 목록을 색 입혀서 그리기만 합니다.

패널을 보이거나 숨기는 것과 레이아웃 초기화는 Presenter를 거치지 않고 `EditorShellView`가 직접 처리합니다. 씬 데이터와 상관없는 순수한 화면 상태라서, 이것까지 Presenter로 보내면 오히려 코드만 늘어난다고 판단했습니다. 반대로 종료는 앱의 동작이라서 Presenter를 거치게 했습니다. 이 경계가 맞는지는 아직 확신이 없습니다.

M3에서 같은 고민이 또 있었습니다. Objects 패널에서 "지금 어느 줄의 이름을 고치는 중인지"와 입력 칸의 글자는 View가 들고 있습니다. 이름이 확정(Enter, 다른 곳 클릭)될 때만 Presenter에 넘깁니다.

M6에서 `StatsView` / `StatsPresenter`가 추가됐습니다(그림에서는 클래스가 너무 많아져서 뺐습니다). `InspectorPresenter`에는 `OnEditBegin` / `OnEditEnd`가 생겼습니다. 편집 중이 아닐 때는 프레임마다 "편집 전 값"을 저장해 두고, 편집이 끝나면 그 값과 지금 값으로 Command를 하나 만듭니다. 처음에는 위젯을 잡는 순간(`IsItemActivated`)에 저장하려고 했는데, 그 프레임에는 이미 값이 바뀌어 있을 수 있어서 이렇게 했습니다.

`InspectorPresenter`는 회전을 보여 줄 때 사용자가 입력한 오일러 각을 기억해 둡니다. 저장은 쿼터니언이라서 매 프레임 오일러 각으로 다시 바꾸면, 180을 입력했는데 다른 조합의 숫자로 바뀌어 보이는 일이 생깁니다. 쿼터니언이 다른 곳에서 바뀌었을 때만 다시 계산합니다.

## 3. 주요 흐름 (시퀀스 다이어그램)

### 3.1 한 프레임

`EditorApp::Run`과 `EditorApp::Tick`의 실제 호출 순서입니다. 지침(01_Architecture 6절)의 순서와 같아졌습니다.

```mermaid
sequenceDiagram
    participant App as EditorApp
    participant Win as Window
    participant UI as ImGuiLayer
    participant Shell as EditorShellView
    participant SP as ScenePresenter
    participant R as DX12Renderer

    App->>Win: PollEvents()
    App->>App: input.NewFrame(), timer.Tick()
    App->>R: ResizeSwapChain() (창 크기가 바뀐 경우만)
    App->>SP: SetTextureId(R.GetSceneViewTextureId())
    App->>UI: BeginFrame()
    App->>Shell: Draw()
    Note over Shell: SceneView가 패널 크기를 SP.OnViewportResized()로 알림
    App->>R: ResizeSceneView(SP의 패널 크기)
    App->>App: shortcuts.Update(), editorCamera.Update() (글자 입력 중이면 키보드 막음)
    App->>App: scene.FlushDestroyed() 지울 표시된 오브젝트를 실제로 지움
    App->>R: BeginFrame() 백버퍼 지우기, 상수 버퍼 영역 초기화
    App->>R: RenderScene() 씬 뷰 텍스처에 도형 그리기
    App->>UI: Render() UI(씬 뷰 텍스처 포함)를 백버퍼에
    App->>R: EndFrame() 제출, Present, 펜스
```

이 그림에서 볼 점은 App이 `ScenePresenter`와 렌더러 사이에서 값(텍스처 ID, 패널 크기)을 옮겨 준다는 것입니다. 의존성 표에서 Editor는 Renderer의 `Camera`만 알 수 있어서, `ScenePresenter`가 `IRenderer`를 직접 부를 수 없습니다. 처음에는 이게 번거롭다고 생각했는데, 덕분에 `ScenePresenter`는 렌더러 없이도 테스트할 수 있습니다.

패널 크기가 바뀐 프레임에는 ImGui가 이미 이전 텍스처로 그리도록 기록한 뒤에 새 텍스처를 만듭니다. 그래서 이전 텍스처와 SRV 슬롯은 바로 지우지 않고 DeferredRelease로 넘깁니다.

### 3.2 메뉴로 큐브 만들기

M6 기준입니다. M3 때는 `ObjectActions`가 `Scene::CreateObject`를 직접 불렀고, 지금은 그 사이에 Command가 들어갔습니다.

```mermaid
sequenceDiagram
    participant V as EditorShellView
    participant P as EditorShellPresenter
    participant A as ObjectActions
    participant H as CommandHistory
    participant S as Scene
    participant E as EventBus
    participant Sel as Selection
    participant OL as ObjectListPresenter

    V->>P: OnCreatePrimitiveClicked(Cube)
    P->>A: CreatePrimitive(Cube)
    A->>H: Execute(CreateObjectCommand "Create Cube")
    H->>S: (Command 안에서) CreateObject(이름 Cube, MeshId)
    S->>E: Publish(ObjectCreated)
    E->>OL: 목록 다시 만들기 표시
    A->>Sel: Select(새 ID)
    Sel->>E: Publish(SelectionChanged)
    E->>OL: 목록 다시 만들기 표시
    Note over OL: 다음에 Objects 패널을 그릴 때 한 번만 목록을 다시 만든다
```

이 그림에서 볼 점은 `ObjectListPresenter`가 큐브를 누가 만들었는지 모른다는 것입니다. 메뉴에서 만들든 우클릭으로 만들든 이벤트만 받습니다. 이벤트를 받을 때 바로 목록을 만들지 않고 표시만 해 두기 때문에, 위처럼 이벤트가 두 번 와도 목록은 한 번만 만듭니다.
### 3.3 씬 뷰 클릭으로 선택하기 (픽킹)

```mermaid
sequenceDiagram
    participant V as SceneView
    participant P as ScenePresenter
    participant C as EditorCamera
    participant S as Scene
    participant Sel as Selection

    V->>P: OnPointerPressed(이미지 기준 x, y, alt)
    V->>P: OnPointerReleased(x, y, ctrl)
    Note over P: 4px 넘게 움직였으면 드래그라서 끝
    P->>C: ScreenPointToRay(x, y, 이미지 크기)
    C-->>P: 월드 레이 (방향 정규화)
    P->>S: Raycast(레이, MeshLibrary)
    Note over S: 1. 월드 AABB로 거르기<br/>2. 레이를 로컬로 (방향 정규화 안 함)<br/>3. 삼각형 검사, 가장 작은 t
    S-->>P: RaycastHit(ObjectId, t)
    P->>Sel: Select / Toggle / Clear
```

이 그림에서 볼 점은 View가 "이미지 왼쪽 위 기준 좌표"만 넘긴다는 것입니다. 창이나 패널 위치를 모르기 때문에 Scene 패널을 어디에 도킹해도 결과가 같습니다.

`Scene::Raycast`에서 레이를 로컬 공간으로 바꿀 때 방향을 정규화하지 않습니다. 그래야 로컬 레이의 t가 월드 레이의 t와 같은 점을 가리켜서, 회전이나 스케일이 서로 다른 오브젝트의 t를 그대로 비교해 가장 가까운 것을 고를 수 있습니다. 처음에는 습관대로 정규화하려고 했는데, 그러면 오브젝트마다 t의 단위가 달라집니다.
### 3.4 삭제 후 Undo

```mermaid
sequenceDiagram
    participant Sh as Shortcuts
    participant A as ObjectActions
    participant H as CommandHistory
    participant D as DeleteObjectCommand
    participant S as Scene
    participant Sel as Selection

    Sh->>A: DeleteSelected() (Delete 키)
    A->>H: Execute(DeleteObjectCommand(선택된 ID들))
    H->>D: Execute()
    D->>S: FindObject, GetOrderIndex 스냅샷 저장
    D->>S: DestroyObject(id) 표시만
    Note over S: 프레임 끝 FlushDestroyed()<br/>칸 비우기, generation + 1
    S-->>Sel: ObjectDestroyed → 선택에서 뺌
    Sh->>H: Undo() (Ctrl+Z)
    H->>D: Undo()
    D->>S: RestoreObject(같은 id, 스냅샷, 목록 위치)
    Note over S: free list에서 칸을 빼고<br/>generation을 예전 값으로
    S-->>Sel: ObjectCreated (목록 갱신)
```

이 그림에서 볼 점은 `DeleteObjectCommand`가 지우기 전에 값과 목록 위치를 모두 먼저 저장한다는 것입니다. 여러 개를 지울 때 하나씩 저장하고 지우면 뒤에 있는 것들의 목록 위치가 당겨져서 틀린 위치가 저장됩니다. 되살릴 때도 목록 위치가 작은 것부터 넣어야 각자 원래 자리로 들어갑니다.

같은 프레임 안에서 삭제하고 바로 Undo하면(`FlushDestroyed` 전) 칸이 아직 살아 있습니다. 이때 `RestoreObject`는 지울 표시만 취소합니다. 이 경우는 손으로 재현하기 어려워서 `CommandTests`에 테스트로 넣었습니다.

### 3.5 Render Settings 값이 오가는 길 (M7)

```mermaid
sequenceDiagram
    participant P as RenderSettingsPresenter
    participant App as EditorApp
    participant R as DX12Renderer

    App->>R: SetSettings(P.GetSettings())
    App->>R: RenderScene(scene, meshes, camera, selected)
    App->>P: SetStats(R.GetLastStats())
```

이 그림에서 볼 점은 씬 뷰 텍스처 ID를 옮길 때와 같은 방법을 다시 썼다는 것입니다. Editor가 `IRenderer`를 알면 안 되니까, App이 값 구조체를 들고 가운데서 옮깁니다. 처음에는 Presenter에 `IRenderer`를 넘기는 게 더 간단해 보였습니다. 그런데 그러면 Editor에서 렌더러의 모든 함수를 부를 수 있게 됩니다. 그래서 값 구조체 헤더(`RenderSettings.h`) 하나만 Editor에 열었습니다.

## 4. 적용한 원칙과 패턴 자체 평가

핵심 기능(F1~F5)을 끝낸 M6 시점의 평가입니다. 잘 지킨 곳만 쓰면 의미가 없을 것 같아서, 못 지킨 곳도 파일 이름과 같이 적었습니다.

### 4.1 SOLID

단일 책임(S)은 Renderer와 입력 쪽에서 가장 잘 지켜졌다고 생각합니다. M1의 `DX12Renderer.cpp` 한 파일을 M2에서 `DX12Device`, `SwapChain`, `SceneViewTarget`, `ScenePipeline`, `MeshBufferCache` 등으로 나눴고(5절), 입력은 `Input`(저장), `Shortcuts`(해석), `EditorCamera`(사용)로 나눴습니다. 반대로 `App/EditorApp.cpp`(282줄)는 객체 생성, 연결, 프레임 순서, 입력 분배, 예제 씬까지 다 들고 있습니다. Composition Root라서 어느 정도는 당연하다고 생각하지만, 패널이 늘수록 계속 길어질 것입니다. `Editor/src/UI/Presenters/InspectorPresenter.cpp`도 값 보여 주기, 오일러 각 캐시, 편집 전 값 저장까지 세 가지 일을 합니다.

개방-폐쇄(O)는 도형 표(`Core/Primitives.cpp`), 패널 목록(`IPanel`), 단축키 표(`Shortcuts.cpp`)에서 실제로 확인했습니다. 실린더를 추가할 때 Core 말고는 고치지 않았고, Redo 키를 바꿀 때는 표 한 줄만 고쳤습니다. 못 지킨 곳은 `Editor/src/UI/Views/EditorShellView.cpp`의 기본 레이아웃입니다. 패널 이름을 문자열로 직접 알고 있어서, Stats 패널을 추가할 때 이 파일도 한 줄 고쳐야 했습니다. 새 Command를 추가할 때도 `ObjectActions`에 함수를 하나 더 만들어야 합니다. 이건 "Command를 실행하는 곳을 한 곳으로 모은다"는 것과 맞바꾼 것이라 괜찮다고 봤습니다.

리스코프 치환(L)은 `ICommand`에서 확인할 수 있었습니다. `CommandHistory`는 Command 종류를 몰라도 되고, `CommandTests`에서 6종류를 모두 같은 스택에 넣고 되돌렸습니다. `IRenderer`는 구현이 `DX12Renderer` 하나뿐이라 이 원칙을 평가할 거리가 없습니다.

인터페이스 분리(I)는 `IPanel`(함수 2개), `ILogSink`(함수 1개)처럼 작은 인터페이스가 많아서 지켜졌다고 생각합니다. `IRenderer`는 M6에서 `GetLastDrawCallCount`가 더해져 함수가 6개가 됐습니다. 아직은 다 App 한 곳에서만 부르니까 나누지 않았습니다.

의존성 역전(D)은 생성자 주입으로 지켰습니다. 모든 서비스와 Presenter는 `EditorApp`에서 만들어 참조로 넘겨받고, 전역 싱글턴은 `Log` 하나뿐입니다. 다만 Editor 서비스들은 `Scene`이라는 구체 클래스를 직접 씁니다. `IScene` 같은 인터페이스를 만들면 테스트에서 가짜 씬을 넣을 수 있겠지만, 실제 `Scene`이 DX12 없이도 돌아가서 테스트에 진짜를 그대로 쓸 수 있었습니다. 그래서 필요 없는 추상화라고 판단했습니다.

### 4.2 디자인 패턴

| 패턴 | 쓴 곳 | 왜 썼는지 | 써 보니 |
|---|---|---|---|
| MVP (Passive View) | Editor/UI의 패널 5개 | Presenter에서 ImGui를 빼려고 | View가 "편집을 시작했다 / 끝냈다"까지 알려 줘야 하는 경우(Inspector)가 생기면서 View 쪽 코드도 조금 늘었습니다 |
| Observer | `EventBus` (Core) | Objects 목록이 누가 오브젝트를 만들었는지 몰라도 되게 | 이벤트를 받으면 표시만 하고 다음에 그릴 때 한 번 만드는 방식이라, 이벤트가 여러 번 와도 목록은 한 번만 만듭니다 |
| Command | `ICommand`, `CommandHistory` | Undo / Redo | 같은 ID로 되살리기(`RestoreObject`)가 없으면 이어서 되돌릴 때 깨진다는 걸 만들면서 알았습니다 |
| Composition Root + 생성자 주입 | `EditorApp` | 전역 싱글턴을 없애려고 | 테스트에서 `TestWorld`로 똑같이 조립해서 쓸 수 있었습니다 |
| 세대 값이 있는 ID (핸들) | `ObjectId` | 지워진 오브젝트를 가리키는 실수를 막으려고 | `SceneTests`에서 "칸을 다시 써도 예전 ID는 없음"을 확인했습니다 |
| 표 기반 등록 | 도형 표, 단축키 표 | 추가할 때 한 줄만 늘게 | 4.3절 실린더 시나리오에서 확인했습니다 |
| Facade | `IRenderer` | DX12를 에디터에게서 감추려고 | Stats 때문에 함수가 하나 늘었지만 DX12 타입은 여전히 나오지 않습니다 |

### 4.3 구조 검증 결과

`docs/guide/01_Architecture.md` 8절의 시나리오 3개를 M6에서 실제로 해 봤습니다. 줄 수는 `git show --numstat`으로 센 값입니다.

| 시나리오 | 추가한 파일 | 수정한 기존 파일 | 목표 달성 | 메모 |
|---|---|---|---|---|
| 새 도형(실린더) 추가 | 없음 | `Primitives.h`(+3 -1), `Primitives.cpp`(+98) | 달성 | Core 밖은 0줄입니다. 생성 함수와 기본값 상수, 표 한 줄을 넣었더니 Create 메뉴에 나타났습니다 |
| 새 패널(Stats) 추가 | `StatsPresenter.h/.cpp`, `StatsView.h/.cpp` | `EditorApp.h`(+2), `EditorApp.cpp`(+6), `Editor/CMakeLists.txt`(+4), `EditorShellView.cpp`(+1), Renderer 3개 파일(+29 -9) | 일부 달성 | 아래에 따로 적었습니다 |
| Core + Scene만으로 콘솔 프로그램 | `tests/SceneTests.cpp`, `TestHelper.h`, `tests/CMakeLists.txt` | 루트 `CMakeLists.txt`(+4) | 달성 | `target_link_libraries(SceneTests PRIVATE Core Scene)`만으로 링크됐습니다. DX12, Win32, ImGui 없이 확인 34개가 통과했습니다 |

Stats 패널은 목표("View + Presenter 1쌍 + 등록 1줄")보다 많이 바뀌었습니다. 이유는 세 가지였습니다.

1. App에서 6줄이 바뀌었습니다. include 2줄, 생성 1줄, 등록 1줄, 해제 1줄, 매 프레임 값 넘기기 1줄입니다. 생성과 등록은 예상대로였고, 나머지는 패널마다 따라오는 줄이라 크게 문제는 아니라고 생각합니다.
2. 기본 레이아웃(`EditorShellView.cpp`)이 패널 이름을 알아야 해서 한 줄을 넣었습니다. 이 문제는 M1 리뷰(6.1)에 이미 적어 두었는데, 이번에 실제로 걸렸습니다.
3. 드로우콜 수를 보여 주려고 Renderer에 `GetLastDrawCallCount`를 추가했습니다. 지침의 Stats 예시에는 FPS와 오브젝트 수만 있었는데, 드로우콜은 제가 더한 것입니다. 그래서 이 부분은 "패널 추가"보다 "렌더러에 새 정보 추가"에 가깝다고 봅니다. FPS와 오브젝트 수만이었다면 Renderer는 고치지 않아도 됐습니다.

Editor는 의존성 표에서 Renderer의 `Camera`만 알 수 있어서, `StatsPresenter`가 렌더러에 직접 물어볼 수 없었습니다. 그래서 App이 숫자를 받아 넘겨 줍니다(`OnFrame(deltaTime, drawCallCount)`). 씬 뷰 텍스처 ID를 넘길 때와 같은 방식입니다.

## 5. 설계 변경 기록

| 날짜 | 이전 방식 | 바꾼 방식 | 바꾼 이유 | 관련 DebugLog |
|---|---|---|---|---|
| (M3) | `ObjectId`를 Scene 모듈에 둠 (지침 2절) | Core에 둠 | Core의 `EventBus`가 이벤트에 ID를 실어야 하는데 Core는 Scene을 모름 | - |
| (M2 시작) | `DX12Renderer.cpp` 한 파일(462줄)에 DX12 객체를 `DX12Objects` 구조체 하나로 모아 둠 | `DX12Device`, `SwapChain`, `CommandContext`, `GpuResource` 등으로 나누고 `DX12Renderer`는 조율만 함 | 메시와 오프스크린 타깃이 들어오면 1000줄 가까이 될 것 같았습니다. 바뀌는 이유가 다른 코드를 나눴습니다 | - |
| (M2 시작) | 백버퍼 포맷을 `ImGuiLayer.cpp`에도 따로 적음 | `DX12Renderer::GetBackBufferFormat()`으로 받음 | 한쪽만 바꾸면 어긋나는 문제 (M1 리뷰 6.1) | - |
| (M7) | Editor는 Renderer의 `Camera`만 include (의존성 표) | `RenderSettings.h`(값 구조체)도 허용 | Render Settings 패널이 렌더러와 설정 / 통계를 주고받아야 함. `IRenderer.h`는 여전히 금지. `check_includes.py`도 같이 고침 | - |
| (M7) | 계획: 인스턴스 데이터용 `InstanceBuffer` 클래스 추가 | 기존 `FrameConstants` 업로드 버퍼에 배열로 올림 (프레임 영역 256KB → 1MB) | 인스턴스 데이터가 `ObjectConstantData`와 같은 모양이라 클래스를 늘릴 이유가 없었음 | - |
| (M7) | 씬 깊이 텍스처를 `D32_FLOAT` + `DENY_SHADER_RESOURCE`로 만듦 | `R32_TYPELESS`로 만들고 DSV(`D32_FLOAT`), SRV(`R32_FLOAT`)를 따로 둠 | 깊이맵 보기에서 셰이더가 깊이를 읽어야 함 | - |
| (M7) | 셰이더 컴파일이 `ScenePipeline`의 private 함수 | `ShaderCompiler.h`의 자유 함수 | `DepthViewPass`도 같이 써야 함 | - |
| (M8) | 그리기 도우미가 `DX12Renderer.cpp`의 static 함수 | `SceneDrawing.h/.cpp` | 섀도우 패스도 같은 그리기 함수를 써야 하고, 파일이 605줄로 커짐 (M7 리뷰 6.3) | - |
| (M8) | 계획: `ShadowMapPass`가 자기 PSO까지 가짐 | 깊이 전용 PSO는 `ScenePipeline`에, `ShadowMapPass`는 텍스처와 상태 전환만 | 정점 입력과 상수 버퍼 배치가 메인 패스와 같아서 루트 시그니처를 하나로 유지 | - |
| (M8) | `Bind(kind)` 다음에 프레임 상수를 따로 넣음 | `Bind(kind, ScenePassBindings)`가 프레임 상수와 섀도우맵을 같이 넣음 | 루트 시그니처를 지정할 때마다 바인딩이 지워져서, 넣을 값이 늘자 빼먹기 쉬워짐 | - |
| (M8) | 빛 방향이 렌더러의 상수 | `RenderSettings`의 `lightYaw` / `lightPitch` | 그림자를 확인하려면 빛을 돌려 봐야 함 (명세에는 없던 항목, 승인 받음) | - |
| (M9) | 깊이 화면이 씬 뷰 깊이를 읽음 (`BeginDepthRead`) | 노멀 + 깊이 프리패스의 1x 깊이를 읽음. 씬 뷰 깊이 SRV 삭제 | MSAA를 켜면 씬 깊이가 멀티샘플이라 바로 읽을 수 없음 | - |
| (M9) | `DepthViewPass` | `DebugViewPass` (이름 변경), PSO의 DSV 포맷을 씬 깊이와 맞춤 | 보여 줄 화면이 넷이 됨. DSV를 풀었다 다시 묶는 일이 없어짐 | - |
| (M9) | 씬 뷰에 그리는 PSO 한 벌 | 1x / 4x 두 벌 (메시 3종, 스카이박스, 디버그 화면) | MSAA를 켜고 끌 때 PSO를 다시 만들지 않으려고 | - |
| (M9) | 없음 | `RenderTexture` | 씬 뷰 크기를 따라가는 텍스처가 네 장 생겨 생성 / 리사이즈 코드를 한 곳에 둠 (승인 받음) | - |
| (M10) | `MeshRenderer.color`, `SetColorCommand` | `MeshRenderer.material`, `SetMaterialCommand` | 값마다 Command를 만들면 4개가 되는데 하는 일이 같아서 머티리얼 전체를 before / after로 (승인 받음) | - |
| (M10) | 정점 = 위치 + 노멀 | 위치 + 노멀 + UV + tangent (44바이트) | 노멀맵에 텍스처 좌표와 표면 방향이 필요 | - |
| (M10) | 인스턴싱 묶음 기준 = MeshId | MeshId + 노멀맵 | 드로우콜 하나에 텍스처는 하나 | - |
| (M10) | 그림자 비교 = 고정 depth bias | depth bias + normal offset | 비스듬한 면의 acne를 bias만으로 잡으면 그림자가 떨어짐 (DebugLog #4) | - |
| (M11) | `RenderScene` 한 함수(152줄)에 모든 패스, 지역 변수로 값 전달 | 단계 함수 5개 + `FrameContext` 구조체 | M10 리뷰 6.1. 후처리 패스가 붙기 전에 정리 (승인 받음). 패스 공통 인터페이스는 만들지 않음 | - |
| (M11) | 씬 컬러 = R8G8B8A8_UNORM, ImGui가 바로 읽음 | 씬 컬러 = R16G16B16A16_FLOAT, 톤 매핑 패스가 8비트 표시용 텍스처에 씀 | HDR: 1보다 밝은 값을 resolve까지 남겨야 톤 매핑을 할 수 있음 | - |
| (M11) | 색을 sRGB 값 그대로 계산 | 셰이더 입구에서 선형으로, 톤 매핑 패스에서 sRGB로 | 감마 보정. 씬 데이터(Material)는 그대로 "보이는 색" | - |
| (M11) | 프레임 상수의 마지막 칸이 padding | `gammaCorrection` | 빈 칸이 하나 남아 있어서 그 자리를 썼음 (칸을 새로 더하면 256바이트를 넘음) | - |
| (M12) | 하늘 큐브맵을 코드로 만든 그라데이션, 처음 그릴 때(`Draw` 안) 업로드 | PNG 6장(없으면 그라데이션) + CPU 밉맵, `UploadIfNeeded`로 메인 패스 전에 업로드 | 하늘을 그림으로 바꿔 달라는 요청. IBL 계산이 메인 패스 전에 하늘을 읽어야 함 | - |
| (M12) | 간접광 = ambient x 색 | IBL (irradiance + prefiltered x BRDF LUT) | 하늘 빛을 간접광으로. 끄면 예전 방식 | - |
| (M12) | `FrameConstantData` 256바이트 | 272바이트 (IBL 값 4개) | 빈 칸이 없어서 늘림. 한 번 올릴 때 512바이트를 쓴다 (프레임마다 두 번이라 문제없다고 봄) | - |
| (M12) | 메시 루트 파라미터 6개, 샘플러 2개 | 9개(t4 ~ t6 IBL), 샘플러 3개(s2 선형 CLAMP) | 디스크립터를 슬롯 하나씩 받아서 연속 테이블 대신 테이블 3개 | - |
| (M13) | 섀도우맵 텍스처 한 장, `Begin`에서 지우기 | 3장 배열, 장마다 DSV, `BeginCascade(i)`에서 지우기 | CSM. 셰이더가 SRV 하나로 장을 고르게 | - |
| (M13) | 빛 행렬 함수가 `SceneDrawing`에 있음 | `ShadowCascades`로 옮김 | CSM 계산과 같이 두려고. CSM을 끄면 예전 방식(씬 전체 구) | - |
| (M13) | `FrameConstantData` 272바이트, 빛 행렬 1개 | 432바이트, 빛 행렬 3개 + 구간 경계 + 구간별 normal offset | `shadowNormalOffset`, padding 자리는 `cascadeCount`, `showCascades`로 씀 | - |
| (M13) | 섀도우 패스용 프레임 상수 1벌 | 구간마다 1벌 (최대 3벌) | 셰이더의 viewProjection 자리에 구간 빛 행렬을 넣으려고 | - |
| (M13) | 톤 매핑 → 표시용 텍스처 | FXAA를 켜면 톤 매핑 → FXAA 입력 → FXAA → 표시용 | 같은 텍스처를 읽으면서 쓸 수 없어서 | - |
| (M13) | 디버그 화면 PSO 1x / 4x 두 벌 | 섀도우맵 보기용 두 벌 추가 | 섀도우맵이 배열이 되어 읽는 텍스처 종류가 달라짐 | - |
| (M14) | 노멀맵(t3)만 오브젝트마다 바인딩 (`BindNormalMap`) | 노멀맵 + 알베도(t7) (`BindSurfaceTextures`), `ScenePassBindings.normalMaps` → `surfaceTextures` | 알베도 추가 | - |
| (M14) | 인스턴싱 묶음 = 메시 + 노멀맵 | 메시 + 노멀맵 + 알베도 | 텍스처는 묶음마다 하나만 바인딩할 수 있어서 | - |
| (M14) | 노멀맵 PNG RGB, 밉맵 알파 255 | RGBA(알파 = 높이), 밉맵 알파도 평균 | 시차 매핑 높이 | - |
| (M14) | `FrameConstantData` 432바이트 | 448바이트 (parallaxEnabled, parallaxScale) | 빈 칸이 없어서 한 줄 추가 | - |
| (M14) | `make_normal_maps.py` | `make_textures.py` (알베도도 만든다) | 같은 높이 함수로 무늬를 맞추려고 | - |
| (M15) | `drawableObjects`, `visibleObjects` = 모든 오브젝트 | 불투명만. 반투명은 `transparentObjects`(먼 것부터) | 반투명은 그림자 / SSAO에서 빼고 따로 정렬해 그린다 | - |
| (M15) | 메인 패스: 오브젝트 → 하늘 → 디버그 → 하이라이트 | 불투명 → 하늘 → 반투명 → 디버그 → 하이라이트 | 블렌딩은 뒤의 색이 다 그려진 뒤여야 한다 | - |
| (M15) | 메인 패스용 프레임 상수 1벌 | 반투명용 1벌 더 (SSAO만 끔) | AO 텍스처에는 반투명 물체 뒤의 가림이 들어 있다 | - |
| (M16) | 그릴 목록은 항상 CPU가 컬링해서 정함 | GPU 컬링을 켜면 불투명은 CPU 컬링 없이 전부 넘기고 컴퓨트 셰이더가 고름 | GPU 컬링 | - |
| (M16) | 프레임 순서: 섀도우 → 프리패스 | 섀도우 → GPU 컬링 → 프리패스 | 프리패스도 컬링 결과로 그린다 | - |
| (M16) | `BindSurfaceTextures`는 SceneDrawing 안의 static 함수 | 헤더에 선언 (GPU 컬링 그리기도 씀) | 같은 바인딩을 두 곳에서 써서 | - |
| (이슈 정리) | `IntersectRayTriangle(ray, a, b, c, outT)` | `frontFaceOnly` 인자 추가, `Scene::Raycast`는 앞면만 | 안 보이는 뒷면이 클릭되던 문제 | - |
| (이슈 정리) | 밉맵 RGB를 바이트 그대로 평균 | `SrgbAverage`로 linear에서 평균 (`TextureCache`, `SkyboxPass`가 같이 씀) | sRGB 평균은 어두워진다 | - |
| (이슈 정리) | 반투명은 앞면만 한 번 | 오브젝트마다 뒷면(`TransparentBackFace`) → 앞면, 메시 PSO 14개. 픽셀 셰이더가 `SV_IsFrontFace`를 받음 | 안쪽 면이 안 보이던 문제 | - |
| (이슈 정리) | 작업 폴더 = 실행한 곳 | 시작할 때 exe 폴더로 바꿈 | 설정 파일 위치 통일 | - |
| (이슈 정리) | 셰이더 경고는 로그만 | Debug에서 `D3DCOMPILE_WARNINGS_ARE_ERRORS` | 경고를 놓치지 않게 | - |
| (이슈 정리) | 반투명은 알파 블렌딩 한 가지 | Blend Mode: Alpha / Tinted Glass(듀얼 소스 블렌딩), 메시 PSO 18개 | 겹친 색이 섞여 부자연스럽다는 의견 | - |
| (이슈 정리) | 조명 계산이 `PSMain` 안에 | `ShadeSurface` 함수로 빼서 `PSMain`, `PSTintedGlass`가 같이 씀 | 같은 조명을 두 엔트리에서 쓰려고 | - |
| (M17) | `SceneObject` = Transform + MeshRenderer | + `hasLight`, `Light` | 다중 광원 | - |
| (M17) | 루트 파라미터 10개 | 11개 (t8 빛 목록, 루트 SRV) | 다중 광원 | - |
| (M17) | `ComputeDirectPbr` 하나 | `ComputePbrReflectance`(BRDF x N·L)를 나눠서 방향광 / 점광원이 같이 씀 | 같은 BRDF를 빛 종류마다 따로 쓰지 않으려고 | - |
| (M17) | `Raycast`는 메시만 | 빛은 아이콘 크기의 구로 검사 (`IntersectRaySphere`) | 메시 없는 빛을 클릭으로 고르기 | - |
| (M18) | `ShadeSurface` 하나 | `GetSurface` + `LightSurface` (`SurfaceData`) | 포워드 / 디퍼드가 같은 조명 코드를 쓰려고 | - |
| (M18) | 루트 파라미터 11개 | 15개 (t9 ~ t12 G-Buffer) | 디퍼드 조명 패스가 같은 루트 시그니처를 씀 | - |
| (M18) | 프레임 상수 448바이트 | 512바이트 (`inverseViewProjection`) | 깊이 → 월드 위치 | - |
| (M18) | 메인 패스의 MSAA = 설정값 | `UseMsaa()` (디퍼드면 끔) | G-Buffer는 픽셀마다 표면 하나 | - |
| (M19) | `ComputeLocalLights`가 빛 하나씩 직접 계산 | `ComputeOneLight` + (전체 / 타일 목록) 선택 | 포워드+가 같은 빛 계산을 쓰려고 | - |
| (M19) | 루트 파라미터 15개, 프레임 상수 512바이트 | 16개 (t13), 528바이트 (`forwardPlus`) | 포워드+ | - |
| (M19) | `RenderTexture::EndWrite` → PIXEL_SHADER_RESOURCE | PIXEL + NON_PIXEL_SHADER_RESOURCE | 컴퓨트 셰이더가 프리패스 깊이를 읽으려고 | - |

## 6. 프로젝트 리뷰


### 6.1 현재 문제점

M1에서 적은 `DX12Renderer.cpp` 크기 문제와 백버퍼 포맷 중복은 M2에서 고쳤습니다(5절). M10이 끝났을 때 `RenderScene`이 152줄이었는데, M11에서 단계 함수로 나눠서 36줄이 됐습니다. 대신 파일 전체는 함수 머리와 주석이 늘어서 647줄에서 725줄이 됐습니다. 파일 길이보다는 "한 함수가 한 단계만 한다"는 쪽이 읽기 쉬워서 이쪽을 골랐습니다. 다만 "이 패스를 돌릴지(NeedsSsao, NeedsPrepass)"를 판단하는 조건은 각 단계 함수 안으로 옮겨졌을 뿐 줄어들지는 않았습니다.

M10에서 적은 `PushFrameConstants` 인자 8개 문제는 M11에서 `FrameContext` 하나로 바꿔서 해결했습니다.

`FrameContext`는 이번 `RenderScene` 안에서만 쓰는 포인터(씬, 카메라, 선택 목록)를 들고 있습니다. 구조체를 멤버로 들고 있거나 다음 프레임에 쓰면 안 되는데, 이건 주석으로만 막고 있습니다.

`FrameConstantData`(C++)와 Mesh.hlsl의 cbuffer를 손으로 맞추고 있습니다. M10에서 이 구조체를 세 번 고쳤는데, 크기는 `static_assert`로 검사하지만 순서가 바뀐 것은 잡지 못합니다.

M8에서 적은 `BeginDepthRead` / `EndDepthRead` 이름 문제는 M9에서 함수 자체가 없어졌습니다. 디버그 화면 PSO의 DSV 포맷을 씬 깊이와 맞춰서, DSV를 풀지 않고 그대로 그릴 수 있게 됐습니다.

`ScenePassBindings`에 프레임 상수, 섀도우맵, AO, MSAA 여부가 들어 있습니다. 이름은 "바인딩"인데 MSAA 여부는 PSO 고르기에 쓰는 값이라 조금 성격이 다릅니다. 따로 인자로 빼면 `DrawObjectList`의 인자가 또 늘어나서 같이 두었습니다.

M5에서 적은 Inspector 문제(드래그마다 값을 바로 고쳐서 Command가 수십 개 생길 문제)는 M6에서 편집 시작 / 끝을 받는 방식으로 해결했습니다.

`Editor/src/UI/Views/EditorShellView.cpp`의 기본 레이아웃이 패널 이름을 문자열로 직접 씁니다. M6에서 Stats 패널을 추가할 때 실제로 이 파일을 고쳐야 했습니다(4.3절).

`Editor/src/UI/Views/InspectorView.cpp`에서 편집 시작 / 끝을 판단하는 방법이 두 가지입니다. 드래그 칸은 `IsItemActivated` / `IsItemDeactivated`를 쓰고, 색 위젯은 지난 프레임의 `IsItemActive`와 비교합니다. 색 팝업 때문에 생긴 차이인데, 나중에 보면 왜 다른지 헷갈릴 것 같아서 주석을 달아 두었습니다. 모든 위젯을 두 번째 방식으로 통일하는 것도 생각해 봤지만, 이미 확인이 끝난 드래그 칸 코드를 바꾸는 위험이 더 크다고 봤습니다.

### 6.2 이슈

- 픽킹은 오브젝트의 삼각형을 전부 검사합니다. 지금 도형은 삼각형이 많아야 1000개 정도라 문제가 없지만, 큰 메시를 불러오면 느려질 것입니다. (모델 임포트는 범위 밖)
- (이슈 정리에서 해결) 레이-삼각형 검사가 앞면 / 뒷면을 구분하지 않아서 Plane의 뒷면(아래쪽)을 클릭해도 Plane이 선택되던 문제는, 앞면으로 들어오는 레이만 맞은 것으로 치게 해서 고쳤습니다. 대신 카메라가 물체 안에 들어가 있으면 그 물체는 클릭되지 않습니다(화면에도 안 보이니 같은 기준입니다).
- F2 이름 바꾸기는 Shortcuts가 UI를 그린 뒤에 돌기 때문에 한 프레임 늦게 처리됩니다. 눈으로는 차이가 없어서 그대로 두었습니다.
- Stats와 Render Settings의 통계는 한 프레임 전 값입니다. UI를 그린 뒤에 씬을 그리기 때문입니다.
- 절두체 컬링은 평면마다 상자 모서리 하나만 검사해서, 화면 모서리 근처의 오브젝트는 실제로 안 보여도 그리는 경우가 있습니다. 보여야 할 것을 빼먹지는 않아서 그대로 두었습니다.
- 인스턴싱 묶음을 만들 때 MeshId를 목록에서 직접 찾습니다. 도형 종류가 4개뿐이라 문제없지만 메시 종류가 많아지면 느려집니다.
- (이슈 정리에서 해결) `render_settings.ini`와 imgui.ini가 실행 방법에 따라 다른 폴더에 저장되던 문제는, 시작할 때 작업 폴더를 exe 폴더로 바꿔서 고쳤습니다. 이제 항상 exe 옆에 저장됩니다.
- 깊이맵 보기의 흰색 거리(30)는 기본 씬과 Test Grid를 보고 정한 고정값입니다. 큰 씬에서는 대부분 흰색으로 보일 수 있습니다.
- (M13에서 해결) 섀도우맵 범위를 씬 전체를 감싸는 구에 맞춰서 씬이 넓으면 그림자가 흐려지던 문제는 CSM으로 해결했습니다. CSM을 끄면 예전 방식이라 같은 문제가 있습니다.
- (이슈 정리에서 해결) CSM 구간 경계에서 선명도가 갑자기 바뀌던 문제는, 구간 끝 10%에서 다음 구간 그림자와 섞어서 줄였습니다. 섞는 곳에서는 섀도우맵을 두 번 읽습니다. Show Cascades 색은 구간 번호 그대로라 경계가 계속 또렷하게 보입니다.
- CSM 깊이 범위는 씬 전체를 감싸는 구까지 넓혀서, 씬이 아주 넓으면 깊이 정밀도가 떨어질 수 있습니다. 구간의 빛 범위 컬링도 이 넓은 깊이 범위를 써서, 빛 쪽 멀리 있는 오브젝트까지 그립니다.
- 섀도우맵 3장(2048x2048, 32비트)은 CSM을 꺼도 만들어 둡니다. 약 48MB입니다.
- Depth Bias 기본값(0.002)은 섀도우맵 깊이 단위라서, 씬이 커지면 같은 값이라도 월드 거리로는 커집니다. 큰 씬에서는 peter-panning이 생길 수 있습니다. 비스듬한 면은 M10에서 normal offset으로 보완했는데, 미는 거리(텍셀 1.5개)는 기본 씬을 보고 정한 값입니다.
- (이슈 정리에서 해결) 셰이더 컴파일 경고가 로그에만 나와서 놓치던 문제(M8의 X4000)는, Debug 빌드에서 경고도 컴파일 실패로 처리하게 해서 고쳤습니다. 여전히 빌드 때가 아니라 실행할 때 알 수 있습니다. Release는 경고를 로그에만 남깁니다.
- 스카이박스 큐브맵은 처음 그릴 때 만듭니다. Skybox를 꺼 둔 채로 시작하면 켤 때 만들어집니다. SSAO 노이즈 텍스처도 같습니다.
- SSAO는 화면에 보이는 깊이만 써서, 화면 밖이나 다른 물체 뒤에 가려진 물체의 영향은 들어가지 않습니다. 카메라를 돌리면 화면 가장자리의 AO가 조금 달라질 수 있습니다.
- SSAO 비교 bias(0.02 + 거리 x 0.005)는 기본 씬과 Test Grid를 보고 정한 값입니다. 아주 먼 곳에서는 bias가 커져서 AO가 약해집니다.
- MSAA 4x 텍스처는 MSAA를 꺼도 만들어 둡니다. 씬 뷰가 크면 메모리를 조금 더 씁니다.
- MSAA는 삼각형 가장자리만 부드럽게 합니다. 그림자 경계와 하이라이트 선의 계단은 그대로입니다. M13의 FXAA는 이런 계단도 다듬지만, MSAA와 같이 켜면 체감 차이가 작습니다. FXAA 입력 텍스처는 FXAA를 꺼도 만들어 둡니다.
- 시차 매핑은 UV만 밀어서 물체 가장자리 모양이 그대로이고, 그림자와 SSAO는 홈을 따라가지 않습니다. 아주 비스듬히 보면(Height Scale이 크면) 층 사이 계단이나 늘어난 무늬가 보입니다. 바닥 조각처럼 UV가 여러 번 반복되는 물체는 같은 Height Scale이라도 월드 깊이가 얕습니다(UV 단위라서).
- (이슈 정리에서 해결) 알베도 밉맵을 sRGB 값 그대로 평균 내던 문제는 linear로 바꿔 평균 내게 고쳤습니다(아래 하늘 큐브맵과 같이).
- 반투명 정렬은 오브젝트 위치(중심)까지 거리 기준이라, 큰 물체가 겹치거나 서로 관통하면 순서가 틀려 보일 수 있습니다. (이슈 정리에서 해결) 반투명 큐브의 안쪽 면이 안 보이던 문제는, 오브젝트마다 뒷면 → 앞면 순서로 두 번 그려서 고쳤습니다. 구처럼 오목한 곳이 없는 물체는 이것으로 순서가 맞지만, 오목한 메시는 면끼리 순서가 틀릴 수 있습니다.
- Tinted Glass의 식(막는 양 = 불투명도²)은 물리 공식이 아니라, 얇은 판이 두 번(안쪽 면 + 바깥 면) 걸러져도 너무 진해지지 않게 Transparency Test를 보고 정한 것입니다. 유리 두께에 따른 흡수나 굴절은 없습니다.
- 점광원 / 스포트는 그림자가 없습니다. 벽 뒤에도 빛이 들어갑니다.
- 빛은 최대 256개까지만 계산하고, 넘으면 씬 목록 앞쪽부터 256개입니다. 포워드 방식이라 픽셀마다 모든 빛을 돌아서(범위 밖은 바로 건너뛰지만), 빛과 화면 크기에 비례해 느려집니다.
- 빛 아이콘은 반투명 물체보다 먼저 그려서 유리 뒤에서도 보이지만, 아이콘 자체가 그림자나 SSAO에 들어가지는 않습니다.
- 디퍼드에서는 MSAA를 쓸 수 없습니다. 반투명 물체는 디퍼드에서도 포워드로 그려서 빛 계산 방식이 둘로 나뉩니다.
- 디퍼드인데도 SSAO용 프리패스(노멀 + 깊이)를 따로 그립니다. G-Buffer에 노멀과 깊이가 이미 있어서 합칠 수 있지만, SSAO가 뷰 공간 노멀을 읽게 되어 있어서 이번에는 그대로 뒀습니다.
- GPU 시간은 타임스탬프라서 GPU가 쉬는 시간이 섞이지 않지만, 프레임마다 꽤 흔들립니다. 비교할 때는 여러 번 보고 판단해야 합니다.
- 포워드+는 타일 깊이 범위를 1x 프리패스 깊이로 정해서, MSAA를 켜면 물체 가장자리의 일부 샘플이 빛을 몇 개 못 받습니다(캡처 비교에서 60만 픽셀 중 89개, 최대 16 차이).
- 타일 하나에 빛은 127개까지만 넣습니다. 넘으면 나머지 빛은 그 타일에서 빠집니다. 깊이 범위가 넓은 타일(가까운 물체와 먼 바닥이 같이 보이는 타일)은 빛이 많이 들어갑니다.
- 반투명 물체는 그림자를 드리우지 않습니다. 진짜 유리처럼 옅은 그림자를 만들려면 섀도우맵에 알파를 담는 다른 방법이 필요합니다.
- 반투명 물체는 마우스 픽킹과 선택 하이라이트는 불투명과 똑같이 됩니다.
- GPU 컬링은 카메라 절두체에만 씁니다. CSM 구간마다의 빛 절두체 컬링은 CPU 그대로입니다. 오브젝트가 수백 개라 실제로는 CPU 컬링보다 빠르지 않습니다(업로드 양은 오히려 늘어납니다).
- GPU 컬링을 켜면 Stats의 drawn / culled는 2프레임 전 값이고, 드로우콜 수는 보인 인스턴스가 0개인 묶음도 셉니다(`ExecuteIndirect` 명령은 기록되니까).
- GPU 컬링 결과 버퍼는 한 벌이라서, 다음 프레임 컴퓨트가 같은 버퍼를 덮어씁니다. 같은 큐에서 순서대로 실행돼서 괜찮지만, 나중에 컴퓨트 큐를 따로 쓰게 되면 프레임마다 버퍼를 나눠야 합니다.
- Inspector에서 드래그하는 도중에 Ctrl+Z를 누르면, 되돌린 뒤 놓을 때 "드래그 전 값 → 지금 값" Command가 또 기록됩니다. 드래그하면서 단축키를 누르는 경우는 거의 없을 것 같아서 막지 않았습니다. 이 동작은 직접 확인해 보지는 않았고, 코드를 보고 추정한 것입니다.
- Redo를 Ctrl+X로 정해서, 나중에 잘라내기 / 붙여넣기를 넣게 되면 키가 겹칩니다.
- `RestoreObject`는 세대 값을 예전 값으로 되돌립니다. Undo / Redo가 순서대로만 실행된다는 가정에 기대고 있어서, 나중에 "특정 Command만 골라서 되돌리기" 같은 기능이 생기면 이 가정이 깨집니다.
- 고해상도(DPI 배율) 모니터 대응을 하지 않았습니다. 배율이 100%가 아닌 화면에서는 글자가 흐리게 보일 수 있는데, 아직 확인하지 못했습니다.
- `Log`는 여러 스레드에서 동시에 부르면 안전하지 않습니다. 지금은 스레드가 하나뿐이라 문제는 없습니다.
- Console 필터는 대소문자를 구분합니다.
- IBL(M12)은 하늘만 반사합니다. 금속 구에 옆의 큐브나 바닥은 비치지 않습니다. 화면 공간 반사(SSR) 같은 방법이 필요하지만 범위 밖입니다.
- BRDF LUT의 roughness 0.01 이하 줄(맨 위 몇 줄)이 주변보다 어둡게 나왔습니다. roughness가 0에 가까울 때의 계산 정밀도 문제로 추정하는데, 확인은 하지 않았습니다. Inspector의 roughness 최솟값이 0.05라서 실제로 읽히지 않습니다.
- (이슈 정리에서 해결) 하늘 큐브맵의 밉맵을 sRGB 값 그대로 평균 내던 문제는 linear로 바꿔 평균 내게 고쳤습니다(`SrgbAverage`, 셰이더와 같은 감마 2.2). 면 경계를 넘어 평균 내지 않아서, 아주 작은 밉에서는 큐브 모서리가 조금 다를 수 있습니다.
- IBL은 시작할 때 한 번만 계산합니다. 하늘을 바꾸는 기능이 생기면 다시 계산하는 경로가 필요합니다.
- `make_sky_painting.py`는 Python만으로 붓터치 35만 번을 칠해서 2분 정도 걸립니다. 그림을 바꿀 때만 돌려서 그대로 두었습니다.
- 감마 보정(M11)은 정확한 sRGB 식 대신 2.2 제곱 근사를 씁니다. 아주 어두운 색에서 정확한 식과 조금 다릅니다.
- 하늘을 끄면 보이는 배경색(지우기 색)을 선형 값으로 정해 두어서, 감마 보정을 끄면 배경이 거의 검게 보입니다. 비교용 모드라서 그대로 두었습니다.
- ACES 톤 매핑은 빨강, 초록, 파랑을 따로 누르기 때문에 밝은 색은 채도와 색감이 조금 바뀝니다(주황이 노란 쪽으로). 색 선택기에서 고른 색과 화면 색이 완전히 같지는 않습니다.
- HDR 씬 텍스처(float 16비트 x 4)는 예전 8비트 텍스처의 두 배 메모리를 씁니다. MSAA 4x 텍스처도 같이 커졌습니다.
- 스케일에 음수가 들어가면(뒤집기) tangent 방향이 반대가 되어 노멀맵의 요철이 뒤집혀 보일 것 같습니다. 직접 확인하지는 않았고, 계산으로 추정한 것입니다.
- SSAO 프리패스는 노멀맵을 적용하지 않은 면 노멀을 씁니다. AO는 큰 모양을 보는 효과라서 차이가 작다고 봤습니다.
- 노멀맵은 첫 프레임에 세 장을 한 번에 올립니다. 파일이 없으면 Warn 로그를 남기고 평평한 노멀맵으로 대신합니다.

### 6.3 개선점

- 기본 레이아웃이 패널 이름 문자열 대신 등록된 패널의 `GetName()`을 쓰게 합니다. 예를 들어 `AddPanel`에 "기본 위치(왼쪽, 오른쪽, 아래, 가운데)"를 같이 넘기면 레이아웃 코드가 이름을 몰라도 됩니다. (반 시간 정도)
- SSAO 결과를 반 해상도로 계산하면 픽셀 셰이더 비용이 1/4이 됩니다. 지금 씬에서는 느리지 않아서 하지 않았습니다. (필요해지면)
- 셰이더 컴파일 경고를 `Log::Warn`이 아니라 시작할 때 에러처럼 눈에 띄게 하거나, 빌드 단계에서 fxc로 한 번 검사합니다. (반 시간 정도)
- 깊이맵 보기의 흰색 거리를 Render Settings에서 바꿀 수 있게 합니다. (필요해지면)

### 6.4 렌더링 경로 비교 (M20)

같은 장면을 Render Path만 바꿔서 Release로 실행하고, GPU 타임스탬프(`GpuTimer`)로 120프레임 평균을 쟀습니다. 씬 뷰 크기는 957 x 629, 해 세기 0.3, MSAA와 FXAA는 껐고 SSAO는 켰습니다(그래서 프리패스는 세 방식 모두 그립니다). 장면은 Light Test(64개) 또는 Light Stress Test(256개)에 Test Grid(오브젝트 100개)를 더한 것입니다. 같은 설정으로 다시 실행해도 그림자 패스 시간이 0.14 ~ 0.5ms로 달라져서(GPU 클럭이 바뀌는 것으로 보입니다), 여러 번 잰 범위로 적었습니다.

| 빛 수 | Forward (메인) | Deferred (G-Buffer + 조명) | Forward+ (빛 컬링 + 메인) |
|---|---|---|---|
| 64개 | 0.88 ~ 1.31ms | 0.26 ~ 0.30 + 0.52 ~ 0.57ms | 0.03 ~ 0.05 + 0.28 ~ 0.42ms |
| 256개 | 2.06 ~ 2.08ms | 0.08 + 1.71 ~ 1.75ms | 0.07 ~ 0.27 + 0.54 ~ 0.64ms |

알게 된 것:
- 포워드는 빛이 4배가 되자 메인 패스가 2배 넘게 늘었습니다. 픽셀마다 빛 전체를 돌기 때문입니다. 범위 밖 빛은 거리만 재고 건너뛰지만, 그 검사도 빛 수만큼 합니다.
- 디퍼드는 생각보다 덜 빨라졌습니다. 겹쳐 그린 픽셀의 조명이 없어진 만큼만 줄었고, 조명 패스가 여전히 "화면 픽셀 x 빛 전체"를 돌기 때문입니다. 디퍼드의 진짜 장점은 빛마다 닿는 영역만 그리는 방식(빛 볼륨)이나 타일 방식과 합칠 때 나오는 것 같습니다(6.5절 타일 디퍼드).
- 포워드+는 빛이 4배가 되어도 메인 패스가 2배 정도만 늘었습니다. 타일마다 실제로 닿는 빛만 계산해서입니다(Show Light Tiles로 보면 대부분 타일이 4 ~ 8개). 빛 컬링 자체는 0.1ms 안팎이었습니다.
- 이 장면은 화면이 작고 겹쳐 그리는 곳이 적어서 디퍼드에 불리한 편입니다. 해상도가 높거나 물체가 많이 겹치는 장면이면 순서가 달라질 수 있습니다.

### 6.5 향후 개선 방향

- 렌더러 내부 패스 분리: M7~M10에서 패스마다 클래스를 나눴고, M11에서 `RenderScene`을 단계 함수로 나눴습니다. "렌더 그래프"처럼 자동으로 순서를 정하는 구조까지는 이 규모에서 필요 없다고 생각합니다.
- 빛 그림자: 점광원 / 스포트는 그림자가 없습니다. 스포트는 섀도우맵 한 장, 점광원은 큐브 섀도우맵(6면)이 필요해서 빛이 많으면 비용이 큽니다. 그림자를 만드는 빛을 몇 개로 제한하는 방식이 현실적입니다.
- 타일 디퍼드: 디퍼드 조명 패스도 포워드+처럼 타일 빛 목록을 읽게 하면 "화면 픽셀 x 근처 빛"이 되어 두 방식의 장점을 합칠 수 있습니다. 빛 컬링 패스를 그대로 쓸 수 있습니다.
- 반사: M12에서 IBL로 하늘 반사는 생겼지만 오브젝트끼리는 비치지 않습니다. 화면 공간 반사(SSR)나 반사 프로브가 다음 단계가 될 수 있습니다.
- 부모 / 자식 계층: 지금 Objects는 평면 목록입니다. 계층이 생기면 Transform이 부모 행렬을 알아야 하고, 삭제 Command가 자식까지 저장해야 합니다.
- 저장 / 불러오기(직렬화): 씬을 파일로 남길 수 없어서 매번 예제 씬부터 시작합니다. `SceneObject`가 단순한 값 묶음이라 JSON 정도로 시작하면 될 것 같습니다.
- 컴포넌트 시스템: M17에서 빛이 생겼지만 `hasLight` + `Light` 하나를 더하는 것으로 충분했습니다. 카메라나 소리처럼 세 번째 종류가 생기면 그때는 컴포넌트 목록으로 바꾸는 것이 나을 것 같습니다.
- GPU 픽킹: 삼각형이 많은 메시가 들어오면 CPU 삼각형 검사 대신 ID를 텍스처에 그려서 읽는 방식이 필요할 수 있습니다.

## 7. 마치며

핵심 기능(F1~F5)을 끝낸 M6 시점에서 처음 썼고, 그래픽스 기술(M7~M10)을 끝낸 뒤 마지막 두 문단을 더했습니다.

처음에는 모듈을 나누고 의존 방향을 정하는 게 귀찮은 형식이라고 생각했습니다. 생각이 바뀐 건 M6에서 `SceneTests`를 만들 때였습니다. Core와 Scene만 링크했는데 아무것도 고치지 않고 바로 빌드됐고, 레이캐스트와 Undo를 창도 띄우지 않고 테스트할 수 있었습니다. 처음부터 Scene이 렌더러를 몰랐기 때문에 가능한 일이었습니다.

반대로 "한 줄만 추가하면 된다"는 말은 생각보다 잘 지켜지지 않았습니다. 실린더는 정말 Core만 고쳤지만, Stats 패널은 레이아웃과 렌더러까지 손대야 했습니다. 구조를 설계할 때 확장이 쉬울 거라고 예상한 것과 실제로 해 보는 것은 다르다는 걸 알았습니다. 그래서 구조 검증 시나리오를 직접 해 보는 단계가 의미 있었다고 생각합니다.

또 하나 배운 건 "포인터 대신 ID"의 이유입니다. M3에서는 규칙이라서 따랐는데, M6에서 삭제를 Undo하고 그 오브젝트의 이동까지 Undo해 보면서 이해가 됐습니다. Command가 포인터를 들고 있었다면 되살린 오브젝트는 다른 메모리에 있어서 이어서 되돌릴 수 없었을 것입니다.

그래픽스 기술을 넣으면서 가장 많이 느낀 건 "켜고 끌 수 있게 만드는 것"의 값어치입니다. 기술마다 체크 하나로 끄고 켤 수 있게 하니까, 화면이 이상할 때 어느 기술 탓인지 바로 좁힐 수 있었습니다. 그 대신 `RenderScene`에 조건문이 계속 늘어서, 기능이 늘수록 "언제 이 패스를 돌리는가"를 관리하는 코드가 그리기 코드보다 커진다는 것도 알게 됐습니다.

M10에서 머티리얼을 넣을 때 Core와 Scene이 그래픽스를 모른다는 규칙이 다시 도움이 됐습니다. 노멀맵을 Scene에 넣으면서도 텍스처는 Renderer만 알게 했더니, Undo 테스트는 GPU 없이 그대로 돌았습니다. 반대로 "정점에 값 두 개 추가"는 Core, 입력 레이아웃, 셰이더, 테스트까지 이어져서, 데이터 모양을 바꾸는 일은 생각보다 넓게 퍼진다는 것도 알았습니다. 입력 레이아웃 개수를 고치지 않은 실수(DebugLog #3)도 거기서 나왔습니다.

조명 구조(F8, M17 ~ M20)를 끝내고 한 문단을 더 썼습니다. 디퍼드와 포워드+를 넣으면서 가장 도움이 된 건 셰이더의 조명 코드를 처음 한 번 `SurfaceData` → `LightSurface`로 나눈 것이었습니다. 그 뒤로는 세 방식이 "빛을 어디서, 몇 개 계산하느냐"만 다르고 계산 자체는 같은 함수를 써서, 캡처를 비교하면 결과가 같은지 바로 확인할 수 있었습니다(포워드+는 MSAA를 끄면 픽셀 차이 0). 그리고 숫자를 직접 재 보니 "디퍼드가 빛이 많을 때 빠르다"는 말이 그대로 맞지는 않았습니다. 무엇이 비용인지(겹쳐 그리기인지, 픽셀 x 빛인지)를 나눠서 봐야 어떤 방식이 빠른지 말할 수 있다는 걸 배웠습니다. GPU 시간을 재는 `GpuTimer`를 먼저 만들어 둔 것이 이 비교를 가능하게 했습니다.
