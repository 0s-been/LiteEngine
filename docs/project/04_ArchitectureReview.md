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
   - 6.4 향후 개선 방향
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

| 모듈 | 하는 일 | 현재 상태 (M5) |
|---|---|---|
| Core | 수학, 로그, 이벤트, ID, 기하 같은 순수 계산 | `Log`, `ILogSink`, `LE_ASSERT`, `Math`(Vec3, Quat, Mat4), `Geometry`(Ray, AABB 포함), `Intersect`, `Primitives`, `ObjectId`, `EventBus` |
| Scene | 오브젝트, 트랜스폼, 메시 저장소, 레이캐스트 | `MeshLibrary`, `Scene`, `SceneObject`, `Transform` |
| Platform | Win32 창과 입력을 감쌈 | `Window`, `Input`(프레임 단위 상태), `KeyCode`, `Timer` |
| Renderer | DX12를 `IRenderer` 뒤에 감춤 | `IRenderer`, `Camera`, `DX12Renderer`와 내부 클래스 10개 |
| Editor | 선택, Undo, 카메라 같은 에디터 기능과 화면(MVP) | `Selection`, `ObjectActions`, `EditorCamera`, `Shortcuts`, UI 셸과 메뉴, Console / Objects / Inspector(MVP), Scene 패널 |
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

이 그림에서 볼 점은 `PrimitiveInfo` 표입니다. 도형마다 이름과 생성 함수를 한 줄씩 적어 두고, `MeshLibrary`는 이 표를 돌면서 도형을 만듭니다. 그래서 새 도형을 추가할 때 기존 코드는 표에 한 줄만 늘어납니다. M3의 Create 메뉴도 이 표를 읽을 예정입니다.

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
        +SetObjectName(id, name) bool
        +GetObjectIds() vector~ObjectId~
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
        +color: Color
        +visible: bool
    }
    Scene *-- SceneObject : 칸(Slot) 배열
    Scene --> EventBus : 생성 / 삭제 / 이름 변경 알림
    Scene ..> ObjectId : 돌려준다
    SceneObject *-- Transform
    SceneObject *-- MeshRenderer
    MeshRenderer --> MeshId
```

이 그림에서 볼 점은 밖으로 나가는 게 `SceneObject*`가 아니라 `ObjectId`라는 것입니다. 오브젝트가 지워지면 그 칸의 `generation`이 1 올라가서, 예전 ID로 `FindObject`를 하면 `nullptr`이 나옵니다. 지워진 칸을 새 오브젝트가 다시 써도 예전 ID와 헷갈리지 않습니다.

`ObjectId`는 처음에 Scene에 두려고 했는데 Core에 있습니다. `EventBus`(Core)가 이벤트에 ID를 실어야 하는데 Core는 Scene을 모르기 때문입니다. ID는 숫자 두 개짜리 단순한 값이라 Core에 있어도 이상하지 않다고 생각했습니다.

### 2.2 Platform / Renderer

Platform은 M1과 같아서 Renderer만 그렸습니다. (Platform: `Window`가 Win32 메시지를 받아 `Input`에 전달합니다.)

```mermaid
classDiagram
    class IRenderer {
        <<interface>>
        +BeginFrame()
        +RenderScene(meshes, camera)
        +ResizeSceneView(w, h)
        +GetSceneViewTextureId() uint64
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
        +BeginRender()
        +EndRender()
    }
    class ScenePipeline {
        +Bind()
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
    DX12Renderer *-- MeshBufferCache
    SceneViewTarget --> DeferredReleaseQueue : 리사이즈 시 이전 텍스처
    MeshBufferCache --> DeferredReleaseQueue : 업로드 버퍼
    SceneViewTarget *-- GpuResource
```

클래스가 10개를 넘어서 `DescriptorAllocator`, `FrameConstants`는 그림에서 뺐습니다.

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
        +CreatePrimitive(type) ObjectId
        +CreateEmpty() ObjectId
        +DeleteSelected()
        +Rename(id, name) bool
        +NewScene()
    }
    class EventBus
    class Scene
    Selection --> EventBus : SelectionChanged 발행, ObjectDestroyed 구독
    ObjectActions --> Scene
    ObjectActions --> Selection : 새로 만든 것을 선택
```

`ObjectActions`는 계획에 없던 클래스입니다. Create 메뉴(`EditorShellPresenter`)와 Objects 우클릭 메뉴(`ObjectListPresenter`)가 같은 일을 하는데, 각자 Scene을 고치면 같은 코드가 두 벌이 됩니다. 그래서 한 곳에 모았습니다. M6에서는 이 클래스 안만 Command 실행으로 바꾸면 되고, 부르는 쪽 Presenter는 그대로 둘 수 있을 것 같습니다.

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

M3 기준입니다. M6에서 `ObjectActions` 안이 Command 실행으로 바뀝니다.

```mermaid
sequenceDiagram
    participant V as EditorShellView
    participant P as EditorShellPresenter
    participant A as ObjectActions
    participant S as Scene
    participant E as EventBus
    participant Sel as Selection
    participant OL as ObjectListPresenter

    V->>P: OnCreatePrimitiveClicked(Cube)
    P->>A: CreatePrimitive(Cube)
    A->>S: CreateObject(이름 Cube, MeshId)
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

## 4. 적용한 원칙과 패턴 자체 평가

<!-- 작성 지침:
- SOLID 원칙마다 잘 지킨 곳(파일 이름)과 못 지킨 곳(파일 이름, 이유)을 쓴다.
- 사용한 패턴마다 어디에 썼는지, 왜 썼는지, 써 보니 어땠는지 쓴다.
- 구조 검증(docs/guide/01_Architecture.md 8절) 결과를 아래 표에 정리한다.
-->

### 4.1 SOLID
### 4.2 디자인 패턴
### 4.3 구조 검증 결과

| 시나리오 | 추가한 파일 | 수정한 기존 파일 | 목표 달성 | 메모 |
|---|---|---|---|---|

## 5. 설계 변경 기록

| 날짜 | 이전 방식 | 바꾼 방식 | 바꾼 이유 | 관련 DebugLog |
|---|---|---|---|---|
| (M3) | `ObjectId`를 Scene 모듈에 둠 (지침 2절) | Core에 둠 | Core의 `EventBus`가 이벤트에 ID를 실어야 하는데 Core는 Scene을 모름 | - |
| (M2 시작) | `DX12Renderer.cpp` 한 파일(462줄)에 DX12 객체를 `DX12Objects` 구조체 하나로 모아 둠 | `DX12Device`, `SwapChain`, `CommandContext`, `GpuResource` 등으로 나누고 `DX12Renderer`는 조율만 함 | 메시와 오프스크린 타깃이 들어오면 1000줄 가까이 될 것 같았습니다. 바뀌는 이유가 다른 코드를 나눴습니다 | - |
| (M2 시작) | 백버퍼 포맷을 `ImGuiLayer.cpp`에도 따로 적음 | `DX12Renderer::GetBackBufferFormat()`으로 받음 | 한쪽만 바꾸면 어긋나는 문제 (M1 리뷰 6.1) | - |

## 6. 프로젝트 리뷰

<!-- 작성 지침: 실제 파일 이름과 함께 쓴다. 못한 것을 숨기지 않는다. -->

### 6.1 현재 문제점

M1에서 적은 `DX12Renderer.cpp` 크기 문제와 백버퍼 포맷 중복은 M2에서 고쳤습니다(5절). 지금 `DX12Renderer.cpp`는 387줄입니다.

그런데 같은 종류의 문제가 다른 곳에 또 생겼습니다. 씬 뷰 포맷(`R8G8B8A8_UNORM`, `D32_FLOAT`)이 `Engine/Renderer/src/SceneViewTarget.cpp`와 `Engine/Renderer/src/ScenePipeline.cpp` 두 곳에 따로 적혀 있습니다. 둘 다 Renderer 안이라서 공통 헤더로 옮기면 바로 고칠 수 있습니다.

M2에서 적은 `RenderScene`의 임시 도형 배치는 M3에서 씬 순회로 바꿨습니다.

`Editor/src/UI/Presenters/InspectorPresenter.cpp`가 오브젝트 값을 매 프레임 바로 고칩니다. 드래그하는 동안 프레임마다 값이 바뀌어서, 지금 구조 그대로 M6에서 Command를 만들면 드래그 한 번에 Command가 수십 개 생깁니다. M6에서 "편집 시작 / 끝"을 View에서 받아야 합니다.

`Editor/src/UI/Views/EditorShellView.cpp`의 기본 레이아웃이 패널 이름("Objects", "Console" 등)을 문자열로 직접 씁니다. 각 View의 `GetName()`과 같은 문자열이 두 곳에 있는 셈이라, 이름을 바꾸면 레이아웃이 조용히 깨집니다.

### 6.2 이슈

- 픽킹은 오브젝트의 삼각형을 전부 검사합니다. 지금 도형은 삼각형이 많아야 1000개 정도라 문제가 없지만, 큰 메시를 불러오면 느려질 것입니다. (모델 임포트는 범위 밖)
- 레이-삼각형 검사가 앞면 / 뒷면을 구분하지 않아서, 렌더링에서는 안 보이는 Plane의 뒷면(아래쪽)을 클릭해도 Plane이 선택됩니다.
- F2 이름 바꾸기는 Shortcuts가 UI를 그린 뒤에 돌기 때문에 한 프레임 늦게 처리됩니다. 눈으로는 차이가 없어서 그대로 두었습니다.

- 고해상도(DPI 배율) 모니터 대응을 하지 않았습니다. 배율이 100%가 아닌 화면에서는 글자가 흐리게 보일 수 있는데, 아직 확인하지 못했습니다.
- `Log`는 여러 스레드에서 동시에 부르면 안전하지 않습니다. 지금은 스레드가 하나뿐이라 문제는 없습니다.
- Console 필터는 대소문자를 구분합니다.

### 6.3 개선점

- 씬 뷰 컬러 / 깊이 포맷 상수를 `DX12Common.h`로 옮겨서 한 곳에서만 정합니다. (몇 줄 정도)
- 기본 레이아웃이 패널 이름 문자열 대신 등록된 패널의 `GetName()`을 쓰게 합니다. (반 시간 정도)

### 6.4 향후 개선 방향
<!-- 규모가 커지면 필요한 것. 예: 컴포넌트 시스템, 렌더러 내부 계층 분리, 부모 / 자식 계층, 직렬화, GPU 픽킹. 각각 왜 필요한지 -->

## 7. 마치며

<!-- 작성 지침: 프로젝트를 하면서 구조에 대한 생각이 어떻게 바뀌었는지 5~8문장. 구체적인 경험을 근거로 쓴다. -->
