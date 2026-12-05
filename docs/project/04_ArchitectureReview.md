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

| 모듈 | 하는 일 | 현재 상태 (M1) |
|---|---|---|
| Core | 수학, 로그, 이벤트, ID, 기하 같은 순수 계산 | `Log`, `ILogSink`, `LE_ASSERT` |
| Scene | 오브젝트, 트랜스폼, 메시 저장소, 레이캐스트 | 자리표시 파일만 있음 |
| Platform | Win32 창과 입력을 감쌈 | `Window`, `Input`, `KeyCode` |
| Renderer | DX12를 `IRenderer` 뒤에 감춤 | `IRenderer`, `DX12Renderer`와 내부 클래스 3개 |
| Editor | 선택, Undo, 카메라 같은 에디터 기능과 화면(MVP) | UI 셸, Console(MVP), 빈 패널 3개 |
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
### 2.2 Platform / Renderer

```mermaid
classDiagram
    class Window {
        +Create(title, width, height) bool
        +PollEvents() bool
        +SetMessageHook(hook)
        +GetNativeHandle() void*
        +ConsumeResized() bool
    }
    class Input {
        +IsDown(KeyCode) bool
        +OnKeyDown(KeyCode)
        +OnFocusLost()
    }
    class IRenderer {
        <<interface>>
        +BeginFrame()
        +EndFrame()
    }
    class DX12Renderer {
        +Init(windowHandle, width, height) bool
        +ResizeSwapChain(width, height)
        +WaitIdle()
        +AllocateSrv(cpu, gpu) bool
        +FreeSrv(cpu)
    }
    class DX12Objects {
        device, swapChain, commandList, fence
    }
    class DescriptorAllocator {
        +Allocate(index) bool
        +Free(index)
    }
    class DeferredReleaseQueue {
        +ReleaseResource(resource, fenceValue)
        +ReleaseSrv(index, fenceValue)
        +Process(completedFenceValue)
    }
    Window --> Input : 입력 메시지 전달
    IRenderer <|.. DX12Renderer
    DX12Renderer *-- DX12Objects
    DX12Objects *-- DescriptorAllocator
    DX12Objects *-- DeferredReleaseQueue
    DeferredReleaseQueue --> DescriptorAllocator : 다 쓴 SRV 반환
```

이 그림에서 볼 점은 `DX12Objects`입니다. DX12 타입 멤버를 전부 이 구조체(src/ 안에 있음)로 옮기고, `DX12Renderer`는 이걸 `unique_ptr` 하나로만 들고 있습니다. 그래서 `DX12Renderer.h`에는 `d3d12.h`가 없고 전방 선언만 있습니다. 처음에는 DX12Renderer.h에 `ComPtr<ID3D12Device>` 같은 멤버를 그냥 두려고 했는데, 그러면 이 헤더를 include 하는 App까지 wrl과 d3d12.h를 끌고 와야 해서 이렇게 바꿨습니다.

`IRenderer`에는 아직 `BeginFrame`, `EndFrame`만 있습니다. 스왑체인 크기 변경(`ResizeSwapChain`)은 App만 하는 일이라서 Editor가 보는 인터페이스에 넣지 않았습니다.
### 2.3 Editor Services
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
        +OnExitClicked()
        +IsExitRequested() bool
    }
    class ConsoleView
    class ConsolePresenter {
        +GetVisibleLines() vector~ConsoleLine~
        +OnFilterChanged(text)
        +OnLevelToggled(level, shown)
        +OnClearClicked()
    }
    class ObjectsView
    class InspectorView
    class SceneView
    EditorShellView --> EditorShellPresenter
    EditorShellView o-- IPanel : 패널 목록
    IPanel <|.. ConsoleView
    IPanel <|.. ObjectsView
    IPanel <|.. InspectorView
    IPanel <|.. SceneView
    ConsoleView --> ConsolePresenter
    ILogSink <|.. ConsolePresenter
```

이 그림에서 볼 점은 화살표가 View에서 Presenter로만 간다는 것입니다. Presenter는 View를 모르고 ImGui도 include 하지 않습니다. `ConsolePresenter`는 `ILogSink`로 Log에 등록되어 로그를 모으고, 레벨과 글자 필터를 적용한 목록을 만듭니다. `ConsoleView`는 그 목록을 색 입혀서 그리기만 합니다.

패널을 보이거나 숨기는 것과 레이아웃 초기화는 Presenter를 거치지 않고 `EditorShellView`가 직접 처리합니다. 씬 데이터와 상관없는 순수한 화면 상태라서, 이것까지 Presenter로 보내면 오히려 코드만 늘어난다고 판단했습니다. 반대로 종료는 앱의 동작이라서 Presenter를 거치게 했습니다. 이 경계가 맞는지는 아직 확신이 없습니다.

## 3. 주요 흐름 (시퀀스 다이어그램)

### 3.1 한 프레임

`EditorApp::Run`과 `EditorApp::Tick`의 실제 호출 순서입니다. 입력, 단축키, 카메라, 지연 삭제 단계는 아직 없습니다(M3, M4).

```mermaid
sequenceDiagram
    participant App as EditorApp
    participant Win as Window
    participant UI as ImGuiLayer
    participant Shell as EditorShellView
    participant CV as ConsoleView
    participant CP as ConsolePresenter
    participant R as DX12Renderer

    App->>Win: PollEvents()
    Note over Win: 메시지 → ImGui 훅 → Input
    App->>Win: ConsumeResized()
    App->>R: ResizeSwapChain() (크기가 바뀐 경우만)
    App->>UI: BeginFrame()
    App->>Shell: Draw()
    Shell->>CV: Draw(&open)
    CV->>CP: GetVisibleLines()
    App->>R: BeginFrame() 백버퍼 지우기, 힙 설정
    App->>UI: Render() UI를 커맨드 리스트에 기록
    App->>R: EndFrame() 제출, Present, 펜스
```

이 그림에서 볼 점은 UI를 "그리는 것"(`Shell.Draw`)과 GPU에 "기록하는 것"(`UI.Render`)이 떨어져 있다는 것입니다. ImGui는 Draw 단계에서 그릴 목록만 만들고, 실제 기록은 렌더러가 커맨드 리스트를 연 뒤에 합니다. 그래서 `ImGuiLayer::Render`는 반드시 `BeginFrame`과 `EndFrame` 사이에 있어야 합니다.
### 3.2 메뉴로 큐브 만들기
### 3.3 씬 뷰 클릭으로 선택하기 (픽킹)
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

<!-- 작성 지침: 구조를 바꾼 경우만 쓴다. 형식: 날짜 | 이전 방식 | 바꾼 방식 | 바꾼 이유 | 관련 DebugLog -->

## 6. 프로젝트 리뷰

<!-- 작성 지침: 실제 파일 이름과 함께 쓴다. 못한 것을 숨기지 않는다. -->

### 6.1 현재 문제점

`Engine/Renderer/src/DX12Renderer.cpp`가 M1에서 이미 462줄입니다. 지침의 기준(400줄)을 넘었습니다. 초기화, 프레임 동기화, 리사이즈, InfoQueue 메시지 옮기기, ImGui용 SRV 할당까지 한 파일에 있습니다. M2에서 메시와 오프스크린 타깃이 들어오면 더 커질 것이라 나눌 필요가 있습니다.

백버퍼 포맷(`R8G8B8A8_UNORM`)이 `Engine/Renderer/src/DX12Common.h`와 `App/ImGuiLayer.cpp` 두 곳에 따로 적혀 있습니다. 한쪽만 바꾸면 ImGui가 잘못된 포맷으로 PSO를 만듭니다. App에서 Renderer의 비공개 상수를 볼 수 없어서 이렇게 했는데, 좋은 방법은 아닙니다.

`Editor/src/UI/Views/EditorShellView.cpp`의 기본 레이아웃이 패널 이름("Objects", "Console" 등)을 문자열로 직접 씁니다. 각 View의 `GetName()`과 같은 문자열이 두 곳에 있는 셈이라, 이름을 바꾸면 레이아웃이 조용히 깨집니다.

### 6.2 이슈

- 고해상도(DPI 배율) 모니터 대응을 하지 않았습니다. 배율이 100%가 아닌 화면에서는 글자가 흐리게 보일 수 있는데, 아직 확인하지 못했습니다.
- `Log`는 여러 스레드에서 동시에 부르면 안전하지 않습니다. 지금은 스레드가 하나뿐이라 문제는 없습니다.
- Console 필터는 대소문자를 구분합니다.

### 6.3 개선점

- `DX12Renderer.cpp`에서 디바이스 / 스왑체인 생성과 프레임 동기화를 별도 클래스로 나눕니다. M2 작업을 시작할 때 같이 하는 게 좋겠습니다. (반나절 정도 예상)
- `DX12Renderer`가 백버퍼 포맷을 알려 주는 함수를 두고, `ImGuiLayer`는 그 값을 쓰게 바꿉니다. (몇 줄 정도)

### 6.4 향후 개선 방향
<!-- 규모가 커지면 필요한 것. 예: 컴포넌트 시스템, 렌더러 내부 계층 분리, 부모 / 자식 계층, 직렬화, GPU 픽킹. 각각 왜 필요한지 -->

## 7. 마치며

<!-- 작성 지침: 프로젝트를 하면서 구조에 대한 생각이 어떻게 바뀌었는지 5~8문장. 구체적인 경험을 근거로 쓴다. -->
