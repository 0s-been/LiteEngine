# LiteEngine 핵심 기능 설명서

작성자: 오승빈
최종 수정일: <!-- date 명령으로 확인한 날짜 -->

## 목차
1. 프로젝트 소개
2. 전체 동작 흐름 (한 프레임에 일어나는 일)
3. 기능별 설명
   - 3.1 툴 UI
   - 3.2 기본 메시 생성과 렌더링
   - 3.3 오브젝트 관리
   - 3.4 픽킹
   - 3.5 입력 처리
   - 3.6 그래픽스 기술 (M7부터 추가 중)
4. 단축키와 조작법 정리

---

## 1. 프로젝트 소개

LiteEngine은 DirectX 12로 만든 작은 에디터입니다. 큐브, 구, 평면, 실린더를 만들어서 배치하고, 클릭해서 고르고, 값을 바꾸고, 되돌릴 수 있습니다. 기능을 많이 넣는 것보다 엔진 구조를 직접 나눠 보는 것이 목표였습니다. 그래서 모듈 6개(Core, Scene, Platform, Renderer, Editor, App)를 나누고 "안쪽 모듈은 바깥 모듈을 모른다"는 규칙을 빌드가 막도록 만드는 데 시간을 많이 썼습니다.

사용 기술: C++20, CMake, DirectX 12(d3dx12, HLSL SM 5.1), Dear ImGui docking 브랜치, Visual Studio 2026

![실행 화면](images/editor.png)

화면은 왼쪽 Objects(오브젝트 목록), 가운데 Scene(씬 뷰), 오른쪽 Inspector(선택한 오브젝트의 값), 아래 Console, Stats, Render Settings로 나뉩니다.

## 2. 전체 동작 흐름

에디터는 `EditorApp::Run` 안에서 프레임마다 `Tick`을 한 번 부릅니다. 순서는 아래와 같습니다.

1. Win32 메시지를 처리합니다. 키와 마우스 메시지는 `Window`가 `Input`에 넘기고, `Input`은 일단 쌓아 두기만 합니다.
2. `Input::NewFrame`으로 쌓아 둔 입력을 이번 프레임 값으로 확정하고, `Timer`로 지난 프레임 시간(deltaTime)을 잽니다.
3. UI를 그립니다. 각 패널의 View가 Presenter에 값을 물어보고, 사용자가 무언가를 누르면 Presenter에 알립니다.
4. 단축키와 에디터 카메라를 처리합니다.
5. 지울 표시가 된 오브젝트를 실제로 지웁니다(지연 삭제).
6. 씬을 씬 뷰 텍스처에 그리고, 그 위에 UI를 백버퍼에 그린 뒤 화면에 내보냅니다.

```mermaid
sequenceDiagram
    participant App as EditorApp
    participant Win as Window
    participant In as Input
    participant UI as Panel (View / Presenter)
    participant S as Scene
    participant R as IRenderer
    participant Im as ImGuiLayer

    App->>Win: PollEvents()
    Win->>In: OnKeyDown / OnMouseMove ... (쌓아 두기)
    App->>In: NewFrame() 이번 프레임 값 확정
    App->>Im: BeginFrame()
    App->>UI: Draw() 패널 그리기, 사용자 조작 전달
    App->>App: Shortcuts, EditorCamera Update
    App->>S: FlushDestroyed()
    App->>R: BeginFrame(), RenderScene()
    App->>Im: Render()
    App->>R: EndFrame() Present
```

순서에서 신경 쓴 곳은 두 군데입니다. 첫째, 삭제를 UI와 단축키 처리가 끝난 뒤(5번)에 몰아서 합니다. UI를 그리는 도중에 오브젝트가 사라지면, 같은 프레임에 그 오브젝트를 들고 있던 코드가 지워진 메모리를 볼 수 있기 때문입니다. 둘째, 입력은 메시지가 올 때 바로 쓰지 않고 2번에서 한 번에 확정합니다. 그래야 한 프레임 안에서 "이번 프레임에 눌렸다"가 어디서 물어보든 같은 값이 나옵니다.

## 3. 기능별 설명

### 3.1 툴 UI

#### 동작 방식

창 전체를 ImGui의 DockSpace(패널을 붙였다 뗐다 할 수 있는 영역)로 덮고, 그 위에 패널을 올립니다. 패널은 모두 `IPanel`(`GetName`, `Draw`)을 구현하고, `EditorShellView`가 목록으로 들고 있다가 열려 있는 것만 그립니다. 처음 실행할 때나 Window > Reset Layout을 눌렀을 때는 DockBuilder로 기본 배치를 만들고, 그 뒤 배치는 `imgui.ini`에 저장됩니다.

패널마다 View와 Presenter를 나눴습니다(MVP). View는 ImGui로 그리기만 하고, 무엇을 보여 줄지와 클릭했을 때 할 일은 Presenter가 정합니다. 이렇게 나눈 이유는 Presenter에서 ImGui를 빼면 UI 없이도 로직을 확인할 수 있어서입니다. 실제로 `imgui.h`는 `Editor/UI/Views/`와 App에서만 include할 수 있고, `tools/check_includes.py`가 이것을 검사합니다.

메뉴는 File(New Scene, Exit), Edit(Undo, Redo, Duplicate, Delete), Create(도형 표의 도형들, Empty), Window(패널 보이기 / 숨기기, Reset Layout)입니다. Create 메뉴는 Core의 도형 표를 읽어서 만들기 때문에, 도형을 추가해도 메뉴 코드는 바뀌지 않습니다. Edit 메뉴의 Undo는 "Undo Create Cube"처럼 무엇을 되돌리는지 보여 줍니다.

#### 사용자 조작 흐름

1. 패널 제목 탭을 끌어서 다른 위치에 붙이거나 창 밖으로 떼어 냅니다.
2. Window 메뉴에서 패널 이름을 눌러 숨기거나 다시 엽니다.
3. 배치가 꼬이면 Window > Reset Layout을 누릅니다.
4. Console에서 Info / Warn / Error 체크로 레벨을 거르거나, Filter 칸에 글자를 넣어 거릅니다. Clear로 비웁니다.
5. Stats 탭에서 FPS, 오브젝트 수, 드로우콜 수를 봅니다.

#### 주요 모듈

| 클래스 | 모듈(계층) | 책임 |
|---|---|---|
| `EditorShellView` | Editor/UI/Views | 메인 메뉴, DockSpace, 기본 레이아웃, 패널 목록 |
| `EditorShellPresenter` | Editor/UI/Presenters | 메뉴 항목의 동작과 표시(단축키 글자, Undo 이름) |
| `IPanel` | Editor/UI/Views | 도킹되는 패널 하나의 모양 |
| `ConsolePresenter` / `ConsoleView` | Editor/UI | 로그를 모으고 걸러서 보여 줌 (`ILogSink`로 Log에 등록) |
| `StatsPresenter` / `StatsView` | Editor/UI | FPS(0.5초 평균), 오브젝트 수, 드로우콜 수 |
| `ImGuiLayer` | App | ImGui 초기화, Win32 / DX12 백엔드 연결 |

#### 연동 구조

```mermaid
sequenceDiagram
    participant Shell as EditorShellView
    participant SP as EditorShellPresenter
    participant H as CommandHistory
    participant A as ObjectActions

    Shell->>SP: GetUndoMenuText(), CanUndo()
    SP->>H: GetUndoName()
    H-->>SP: "Create Cube"
    SP-->>Shell: "Undo Create Cube"
    Note over Shell: 사용자가 메뉴를 누름
    Shell->>SP: OnUndoClicked()
    SP->>H: Undo()
    Shell->>SP: OnCreatePrimitiveClicked(Cube)
    SP->>A: CreatePrimitive(Cube)
```

이 그림에서 볼 점은 View가 `CommandHistory`나 `ObjectActions`를 직접 모른다는 것입니다. View는 Presenter가 준 글자를 그리고, 눌렸다는 사실만 Presenter에 알립니다. 메뉴의 단축키 글자도 Presenter가 `Shortcuts` 표에서 읽어 오기 때문에 실제 키와 메뉴 표시가 어긋나지 않습니다.

### 3.2 기본 메시 생성과 렌더링

#### 동작 방식

도형은 Core의 `Primitives`에서 CPU 정점 / 인덱스 데이터로 만듭니다. 도형 종류, 이름, 생성 함수를 표 한 줄씩으로 관리합니다. 시작할 때 `MeshLibrary`가 이 표를 돌면서 도형마다 메시를 한 번씩 만들고 `MeshId`를 붙입니다. 오브젝트는 메시를 복사하지 않고 `MeshId`만 들고 있습니다.

렌더러는 처음 그리는 `MeshId`를 만나면 GPU 정점 / 인덱스 버퍼를 만들어 올리고(`MeshBufferCache`), 다음부터는 재사용합니다. 그래서 큐브를 10개 만들어도 GPU 버퍼는 큐브 하나 몫입니다.

씬은 화면(백버퍼)에 바로 그리지 않고 씬 뷰용 텍스처에 먼저 그립니다. 그 텍스처를 Scene 패널이 `ImGui::Image`로 보여 줍니다. 패널 크기가 바뀌면 텍스처를 다시 만드는데, 이전 텍스처는 GPU가 아직 쓰고 있을 수 있어서 바로 지우지 않고 다 쓴 뒤에 지웁니다(DeferredRelease).

셰이딩은 방향광 하나에 대한 Lambert(빛과 법선의 각도로 밝기를 정하는 방식)와 약한 ambient입니다. 선택된 오브젝트는 같은 메시를 와이어프레임 PSO로 한 번 더 그려서 주황색 선으로 표시합니다.

도형을 만들 때 삼각형 감기 순서(시계 방향이 앞면)를 손으로 정해야 해서 실수하기 쉬웠습니다. 그래서 `tests/SceneTests.cpp`에 "모든 도형의 모든 삼각형이 바깥을 앞면으로 하는지" 검사를 넣었습니다. 도형 표 전체를 돌기 때문에 새 도형도 자동으로 검사됩니다.

#### 사용자 조작 흐름

1. Create 메뉴에서 Cube / Sphere / Plane / Cylinder 중 하나를 누릅니다.
2. 원점에 도형이 생기고 바로 선택되어 주황색 선이 보입니다.
3. Inspector에서 색을 바꾸면 씬 뷰에 바로 반영됩니다.
4. Scene 패널 크기를 바꿔도 도형이 찌그러지지 않습니다(종횡비를 텍스처 크기로 다시 계산).

#### 주요 모듈

| 클래스 | 모듈(계층) | 책임 |
|---|---|---|
| `Primitives` (`GetPrimitiveTable`) | Core | 기본 도형 CPU 데이터와 도형 표 |
| `MeshLibrary` | Scene | 메시 저장, `MeshId` 발급, 메시별 AABB |
| `IRenderer` | Renderer (공개) | 에디터가 아는 렌더러의 모습. DX12 타입 없음 |
| `DX12Renderer` | Renderer (내부) | 프레임 시작 / 끝, 씬 그리기 조율 |
| `MeshBufferCache` | Renderer (내부) | `MeshId`별 GPU 버퍼 |
| `ScenePipeline` | Renderer (내부) | 루트 시그니처, 셰이더, PSO (M9 기준 10개, 3.6절 참고) |
| `SceneViewTarget` | Renderer (내부) | 씬 뷰 오프스크린 컬러 / 깊이 텍스처 |

#### 연동 구조

```mermaid
sequenceDiagram
    participant App as EditorApp
    participant R as DX12Renderer
    participant S as Scene
    participant L as MeshLibrary
    participant C as MeshBufferCache

    App->>R: RenderScene(scene, meshes, camera, selected)
    R->>R: Bind(Lit), 프레임 상수(viewProj, 빛)
    loop 오브젝트마다 (비활성, Empty, 지울 표시는 건너뜀)
        R->>S: FindObject(id)
        R->>L: GetMesh(MeshId)
        R->>C: GetOrCreate(MeshId) 처음이면 업로드
        R->>R: 오브젝트 상수, DrawIndexed
    end
    R->>R: Bind(Highlight), 프레임 상수 다시 지정
    R->>R: 선택된 오브젝트를 와이어프레임으로
```

이 그림에서 볼 점은 렌더러가 씬을 읽기만 한다는 것입니다(`const Scene&`). 그리고 PSO를 바꾸면서 루트 시그니처를 다시 지정할 때 프레임 상수도 다시 넣어야 합니다. 루트 시그니처를 다시 지정하면 이전에 넣은 루트 CBV 바인딩이 지워지기 때문입니다.

### 3.3 오브젝트 관리

#### 동작 방식

오브젝트는 `Scene` 안의 칸(slot) 배열에 들어 있고, 바깥에서는 `ObjectId`(칸 번호 + 세대 값)로만 가리킵니다. 오브젝트를 지우면 그 칸의 세대 값이 하나 올라갑니다. 그래서 지워진 오브젝트의 예전 ID로 찾으면, 그 칸을 새 오브젝트가 쓰고 있어도 세대 값이 달라서 `nullptr`이 나옵니다. 포인터를 오래 들고 있다가 지워진 메모리를 보는 실수를 막으려고 이렇게 했습니다.

삭제는 바로 하지 않습니다. `DestroyObject`는 표시만 하고, 프레임 끝의 `FlushDestroyed`에서 실제로 지운 뒤 `ObjectDestroyed` 이벤트를 보냅니다. `Selection`과 Objects 목록은 이 이벤트를 받고 스스로 정리합니다.

씬을 바꾸는 사용자 조작은 전부 Command로 만듭니다. Command는 "한 일(Execute)"과 "되돌리는 법(Undo)"을 한 객체에 담고, `CommandHistory`가 Undo 스택과 Redo 스택으로 관리합니다(최대 100개). 새 Command를 실행하면 Redo 스택을 비웁니다.

| Command | Execute | Undo |
|---|---|---|
| `CreateObjectCommand` (생성, 복제 겸용) | 처음에는 새로 만들고, Redo 때는 처음과 같은 ID로 되살림 | 지움 |
| `DeleteObjectCommand` | 값과 목록 위치를 저장하고 지움 | 같은 ID, 같은 목록 위치로 되살림 |
| `RenameCommand` | 새 이름 | 이전 이름 |
| `SetTransformCommand` | 새 트랜스폼 | 이전 트랜스폼 |
| `SetMaterialCommand` (M9까지는 `SetColorCommand`) | 새 머티리얼 (색, Metallic, Roughness, 노멀맵) | 이전 머티리얼 |
| `SetActiveCommand` | 새 활성 여부 | 이전 활성 여부 |

지침 표에는 `DuplicateObjectCommand`가 따로 있었습니다. 그런데 복제는 "원본 값을 복사해서 새로 만들기"라서 생성과 하는 일이 같았습니다. 그래서 `CreateObjectCommand`에 복사한 값을 넣고 이름만 "Duplicate"로 쓰게 했습니다. 반대로 `SetActiveCommand`는 지침에 없었지만 Inspector에 Active 체크가 있어서 추가했습니다.

가장 고민한 것은 "같은 ID로 되살리기"였습니다. 처음에는 Undo로 되살릴 때 새 ID를 받아도 될 거라고 생각했습니다. 그런데 "삭제 → 이동 Undo"처럼 이어서 되돌리면, 이동 Command가 들고 있는 ID는 예전 ID라서 되살아난 오브젝트를 찾지 못합니다. 그래서 `Scene::RestoreObject`를 만들어 세대 값까지 예전 것으로 돌려서 되살립니다.

Inspector 드래그는 프레임마다 값이 바뀝니다. 그대로 Command를 만들면 드래그 한 번에 Command가 수십 개 쌓입니다. 그래서 드래그하는 동안에는 값을 바로 바꿔서 보여 주기만 하고, 위젯을 놓을 때 "드래그 전 값 → 지금 값"으로 Command를 하나만 기록합니다. 색 고르기 팝업은 ImGui가 놓았다는 신호(`IsItemDeactivated`)를 주지 않아서, 색 위젯만 "지난 프레임에 잡고 있었는지"를 View가 직접 기억해서 판단합니다.

예제 씬(Plane, Cube, Sphere)은 사용자 조작이 아니라서 Command를 거치지 않고 만듭니다. File > New Scene은 되돌릴 수 없는 동작으로 정하고, 실행하면 Undo 이력도 비웁니다.

#### 사용자 조작 흐름

1. Create 메뉴나 Objects 빈 곳 우클릭 메뉴로 오브젝트를 만듭니다.
2. Objects에서 클릭으로 선택하고, Ctrl+클릭으로 여러 개를 고릅니다.
3. Inspector에서 Position을 드래그해서 옮깁니다. Ctrl+Z 한 번이면 드래그 전으로 돌아갑니다.
4. Ctrl+D로 복제하면 "Cube (1)"이 생기고 복제본이 선택됩니다.
5. Delete로 지운 뒤 Ctrl+Z를 누르면 원래 목록 위치에 같은 값으로 돌아옵니다. Ctrl+X로 다시 지울 수 있습니다.
6. F2 또는 더블클릭으로 이름을 바꿉니다. Enter나 다른 곳 클릭으로 확정하고, Esc로 취소합니다.

#### 주요 모듈

| 클래스 | 모듈(계층) | 책임 |
|---|---|---|
| `ObjectId` | Core | 칸 번호 + 세대 값 |
| `EventBus` | Core | 이미 일어난 일(생성, 삭제, 변경, 선택 변경)을 알림 |
| `Scene` | Scene | 오브젝트 저장, 지연 삭제, 같은 ID 복원, 레이캐스트 |
| `Selection` | Editor/Services | 선택 목록. 지워진 ID는 스스로 뺌 |
| `ObjectActions` | Editor/Services | 씬을 바꾸는 동작을 Command로 만들어 실행하는 유일한 곳 |
| `CommandHistory` | Editor/Services | Undo / Redo 스택 |
| `ObjectListPresenter` / `InspectorPresenter` | Editor/UI | 목록과 속성 편집 |

#### 연동 구조

```mermaid
sequenceDiagram
    participant A as ObjectActions
    participant H as CommandHistory
    participant D as DeleteObjectCommand
    participant S as Scene
    participant Sel as Selection

    A->>H: Execute(DeleteObjectCommand)
    H->>D: Execute()
    D->>S: FindObject, GetOrderIndex (스냅샷 저장)
    D->>S: DestroyObject(id) 표시만
    Note over S: 프레임 끝 FlushDestroyed → ObjectDestroyed
    S-->>Sel: ObjectDestroyed (선택에서 뺌)
    Note over A: 사용자가 Ctrl+Z
    H->>D: Undo()
    D->>S: RestoreObject(같은 id, 스냅샷, 목록 위치)
    S-->>Sel: ObjectCreated
```

이 그림에서 볼 점은 메뉴, 단축키, 우클릭, Inspector가 모두 `ObjectActions`를 거친다는 것입니다. M3에서는 `ObjectActions`가 Scene을 직접 고쳤는데, M6에서 이 클래스 안만 Command 실행으로 바꿨고 부르는 쪽은 그대로였습니다. 그리고 지운 오브젝트를 Undo할 때 같은 프레임 안이면(아직 `FlushDestroyed` 전) 지울 표시만 취소합니다.

### 3.4 픽킹

#### 동작 방식

씬 뷰를 클릭하면 마우스 위치를 카메라에서 나가는 레이(시작점과 방향을 가진 반직선)로 바꾸고, 레이가 처음 맞는 오브젝트를 고릅니다.

1. `SceneView`가 이미지 왼쪽 위 기준 좌표를 `ScenePresenter`에 넘깁니다. 누른 곳과 뗀 곳이 4px 넘게 떨어져 있으면 드래그로 보고 무시합니다.
2. `EditorCamera::ScreenPointToRay`가 좌표를 월드 레이로 바꿉니다.
3. `Scene::Raycast`가 오브젝트마다 월드 AABB(축에 나란한 상자)로 먼저 거르고, 통과한 것만 삼각형 하나하나를 검사합니다(Möller–Trumbore 방식).
4. 가장 가까운 것(t가 가장 작은 것)을 고릅니다. Ctrl을 누르고 있으면 선택에 더하거나 빼고, 빈 곳이면 선택을 비웁니다.

삼각형 검사는 레이를 오브젝트 로컬 공간으로 바꿔서 합니다. 이때 방향을 정규화하지 않습니다. 그래야 로컬에서 구한 t가 월드 레이에서도 같은 점을 가리켜서, 스케일이 다른 오브젝트끼리 t를 그대로 비교할 수 있습니다. 이 부분은 코드에 넣기 전에 Python으로 무작위 레이 1000개를 넣어 먼저 확인했습니다.

#### 사용자 조작 흐름

1. 씬 뷰에서 오브젝트를 클릭하면 선택되고, Objects와 Inspector도 같이 바뀝니다.
2. Ctrl+클릭으로 여러 개를 고르거나 하나를 뺍니다.
3. 빈 곳(하늘)을 클릭하면 선택이 풀립니다.
4. Alt+클릭이나 우클릭 드래그는 카메라 조작이라서 선택이 바뀌지 않습니다.

#### 주요 모듈

| 클래스 | 모듈(계층) | 책임 |
|---|---|---|
| `Ray`, `AABB`, `IntersectRayAABB`, `IntersectRayTriangle` | Core | 순수 기하 계산 |
| `Scene::Raycast` | Scene | 오브젝트 순회, 로컬 변환, 가장 가까운 것 |
| `EditorCamera::ScreenPointToRay` | Editor/Services | 화면 좌표 → 월드 레이 |
| `ScenePresenter` | Editor/UI | 클릭 / 드래그 판정, 선택 변경 |
| `SceneView` | Editor/UI/Views | 이미지 기준 좌표 전달 |

#### 연동 구조

자세한 시퀀스는 `04_ArchitectureReview.md` 3.3절에 있습니다. 여기서는 데이터가 어디서 어디로 가는지만 정리합니다.

```mermaid
flowchart LR
    View["SceneView<br/>이미지 기준 x, y"] --> P["ScenePresenter<br/>클릭 판정"]
    P --> Cam["EditorCamera<br/>ScreenPointToRay"]
    Cam --> P
    P --> S["Scene::Raycast<br/>AABB → 삼각형"]
    S --> P
    P --> Sel["Selection<br/>Select / Toggle / Clear"]
```

이 그림에서 볼 점은 View가 창이나 패널 위치를 모른다는 것입니다. 그래서 Scene 패널을 어디에 도킹해도 결과가 같습니다. 그리고 교차 계산은 Core에 있어서 `SceneTests`에서 DX12 없이 테스트할 수 있었습니다.

### 3.5 입력 처리

#### 동작 방식

입력은 세 단계로 나눴습니다. `Input`(Platform)은 상태만 저장하고, `Shortcuts`(Editor)는 키 조합을 동작으로 바꾸고, `EditorCamera`(Editor)는 마우스와 키로 카메라를 움직입니다.

`Input`은 메시지가 올 때 값을 쌓아 두었다가 `NewFrame`에서 이번 프레임 값으로 확정합니다. 그래서 "이번 프레임에 눌림(IsPressed)"과 "누르고 있음(IsDown)"을 구분할 수 있습니다. 키를 꾹 눌렀을 때 오는 자동 반복 메시지는 눌림으로 치지 않고, 창이 포커스를 잃으면 모든 키를 뗀 상태로 만듭니다. Alt+Tab으로 나갔다 오면 키가 눌린 채로 남는 문제를 막으려고 넣었습니다.

`Shortcuts`는 "동작 / 키 / Ctrl / Shift / 표시 글자" 표를 들고 있고, Ctrl과 Shift까지 정확히 같아야 실행합니다. 메뉴에 보이는 단축키 글자도 이 표에서 읽습니다. 그래서 Redo 키를 Ctrl+Y에서 Ctrl+X로 바꿀 때 표 한 줄만 고쳤고, 메뉴 표시도 같이 바뀌었습니다.

입력 분배는 App이 정합니다. ImGui가 글자 입력을 받고 있으면(이름 칸 등) 단축키와 카메라 키보드 조작을 막습니다. 카메라 드래그는 마우스가 씬 뷰 이미지 위에 있을 때만 시작하고, 일단 시작하면 버튼을 뗄 때까지 패널 밖으로 나가도 계속됩니다.

`EditorCamera`는 "피벗 + yaw / pitch + 거리"로 카메라를 들고 있습니다. 위치는 `피벗 - 앞방향 × 거리`로 계산합니다. 이동 속도에 deltaTime을 곱해서 프레임레이트와 상관없이 같은 속도로 움직입니다.

#### 사용자 조작 흐름

1. 씬 뷰에서 우클릭 드래그로 둘러보고, 누른 채 WASDQE로 날아다닙니다(Shift는 3배 빠르게).
2. Alt+좌클릭 드래그로 피벗을 중심으로 돌고, 휠 클릭 드래그로 평행 이동, 휠로 줌합니다.
3. 오브젝트를 고르고 F를 누르면 그 오브젝트가 화면에 들어오도록 카메라가 옮겨 갑니다.
4. Inspector 이름 칸에 글자를 입력하는 동안 W나 Delete를 눌러도 카메라와 오브젝트는 그대로입니다.

#### 주요 모듈

| 클래스 | 모듈(계층) | 책임 |
|---|---|---|
| `Window` | Platform | Win32 메시지를 받아 `Input`에 넘김 |
| `Input` | Platform | 키 / 마우스 상태, 프레임 단위 눌림 / 뗌 |
| `Timer` | Platform | deltaTime (최대 0.1초로 자름) |
| `Shortcuts` | Editor/Services | 단축키 표, 표시 글자 |
| `EditorCamera` | Editor/Services | 카메라 조작, 포커스, 화면 → 레이 |
| `EditorApp` | App | 입력 분배(글자 입력 중, 씬 뷰 hover) |

#### 연동 구조

```mermaid
sequenceDiagram
    participant Win as Window
    participant In as Input
    participant App as EditorApp
    participant Sh as Shortcuts
    participant Cam as EditorCamera

    Win->>In: OnKeyDown(Z) 쌓아 두기
    App->>In: NewFrame() 확정
    App->>App: keyboardBlocked = 글자 입력 중?
    App->>Sh: Update(input, keyboardBlocked)
    Sh->>In: IsPressed(Z), IsDown(Ctrl)
    Note over Sh: 표에서 Ctrl+Z → Undo
    App->>Cam: Update(input, dt, 씬 뷰 hover, keyboardBlocked)
```

이 그림에서 볼 점은 `Shortcuts`와 `EditorCamera`가 서로를 모르고, `Input`을 읽기만 한다는 것입니다. 입력을 누구에게 줄지는 App이 정해서 값으로 넘겨 줍니다.

### 3.6 그래픽스 기술

M6까지 만든 핵심 기능 위에 그래픽스 기술을 하나씩 얹고 있습니다. 기술마다 켜고 끄면서 차이를 볼 수 있게 하는 것이 목표입니다. M10까지 Render Settings 패널, 절두체 컬링, GPU 인스턴싱, 깊이맵 보기, 큐브맵 스카이박스, 섀도우맵, SSAO, MSAA, PBR, 노멀맵을 넣었습니다. M11에서는 HDR, 톤 매핑, 감마 보정을, M12에서는 IBL을, M13에서는 FXAA와 CSM을, M14에서는 알베도 텍스처와 시차 매핑을, M15에서는 알파 블렌딩을, M16에서는 GPU 컬링을 넣었습니다. M17부터는 조명 구조(F8)로 다중 광원, 디퍼드 렌더링, 포워드+를 넣었습니다.

#### 동작 방식

Render Settings 패널은 `RenderSettings`(켜기 / 끄기와 디버그 화면 값)를 들고 있습니다. App이 매 프레임 이 값을 렌더러에 넘기고, 렌더러가 그린 뒤 낸 `RenderStats`(전체 / 그린 / 컬링된 오브젝트 수, 드로우콜 수, 인스턴싱 묶음 수)를 다시 패널에 넘깁니다. Editor는 의존성 표상 `IRenderer`를 몰라서 이렇게 App이 값을 옮겨 줍니다. 설정은 값이 바뀔 때마다 실행 파일 옆의 `render_settings.ini`에 저장하고, 시작할 때 읽습니다. 렌더 설정은 씬 데이터가 아니라서 Undo 대상이 아닙니다.

절두체 컬링(카메라에 보이는 영역 밖의 오브젝트를 그리지 않는 것)은 view × projection 행렬에서 평면 6개를 뽑아서 합니다. 오브젝트마다 월드 AABB를 구하고, 어느 한 평면이라도 상자 전체가 바깥에 있으면 그리지 않습니다. 평면마다 상자 모서리 하나만 검사하기 때문에, 화면 모서리 근처에서는 실제로는 안 보이는데 그리는 경우가 생길 수 있습니다. 대신 보여야 할 것을 빼먹지는 않습니다. 절두체 길이는 카메라 Far 거리로 정하고, Render Settings에서 2~1000 사이로 바꿀 수 있습니다.

GPU 인스턴싱은 같은 메시를 쓰는 오브젝트들을 한 번에 그리는 방법입니다. 그릴 오브젝트를 MeshId별로 묶고, 묶음마다 오브젝트 데이터(월드 행렬, 법선 행렬, 색) 배열을 업로드 버퍼에 올립니다. 그 배열을 StructuredBuffer로 넘긴 뒤 `DrawIndexedInstanced` 한 번으로 그립니다. 정점 셰이더는 `SV_InstanceID`로 몇 번째 인스턴스인지 알고 배열에서 자기 데이터를 읽습니다. 끄면 M6까지처럼 오브젝트마다 한 번씩 그립니다.

깊이맵 보기는 씬을 그린 뒤 깊이 텍스처를 셰이더에서 읽어서, 카메라로부터의 거리로 바꾼 흑백 화면을 그립니다. 원근 투영의 깊이 값은 가까운 곳에 몰려 있어서 그대로 보여 주면 거의 흰색만 보입니다. 그래서 투영 식을 거꾸로 풀어 거리로 되돌린 뒤 0~30 거리를 검정~흰색으로 나눴습니다.

스카이박스는 카메라를 둘러싼 큐브를 그리고, 큐브 위 점의 방향으로 큐브맵(면 6개짜리 텍스처)을 읽는 방법입니다. 뷰 행렬에서 이동을 빼서 카메라가 움직여도 하늘이 따라오게 했습니다. 깊이를 항상 1(가장 먼 곳)로 만들어서 오브젝트를 다 그린 뒤 빈 곳에만 하늘이 그려집니다. M8~M11에는 하늘 이미지가 없어서 큐브맵 6면을 코드로 그라데이션을 만들었습니다. M12부터는 `textures/sky_px.png` ~ `sky_nz.png` 6장을 읽습니다. 이 그림은 `tools/make_sky_painting.py`가 만든 인상주의 유화풍 강변 풍경입니다(모네의 「아르장퇴유의 붉은 보트」 분위기를 참고했습니다). 360도 파노라마를 먼저 그리고 붓터치를 덧칠한 다음 큐브맵 6면으로 자르기 때문에 면 경계에 이음매가 없습니다. 파일이 없으면 예전 그라데이션 하늘을 씁니다. 업로드할 때 밉맵도 만듭니다(IBL 계산이 흐린 하늘을 읽는 데 씁니다).

섀도우맵은 두 번 그려서 만듭니다. 먼저 빛 위치에서 씬을 보고 깊이만 텍스처(2048x2048)에 그립니다. 그다음 보통 화면을 그릴 때 픽셀마다 "빛에서 이 점까지의 깊이"와 섀도우맵에 저장된 깊이를 비교합니다. 내 깊이가 더 크면 빛과 나 사이에 다른 물체가 있다는 뜻이라 그림자입니다. 방향광은 빛이 평행하게 오기 때문에 직교 투영을 쓰고, 범위는 씬 전체 상자를 감싸는 구에 맞췄습니다. 화면 밖 오브젝트도 화면 안에 그림자를 드리울 수 있어서 섀도우 패스는 카메라 컬링을 하지 않습니다. 그림자 안에서는 직접 빛(diffuse)만 줄이고 ambient는 남겨서 완전히 검게 되지 않게 했습니다.

M13에서 CSM(Cascaded Shadow Maps)을 넣었습니다. 위 방식은 씬이 넓으면 섀도우맵 한 장이 넓은 곳을 덮어서 텍셀 하나가 커지고 그림자가 계단져 보입니다. CSM은 카메라 앞을 거리별로 3구간으로 나누고(기본 Shadow Distance 50이면 대략 0 ~ 4.8, ~ 13, ~ 50), 구간마다 섀도우맵 한 장(2048x2048, 텍스처 배열)을 그 구간에만 맞춥니다. 가까운 구간은 좁은 곳을 한 장으로 덮어서 선명하고, 먼 구간은 덜 선명하지만 멀어서 작게 보입니다. 구간 경계는 균등 분할과 로그 분할을 섞어서 정합니다. 픽셀은 카메라 깊이로 자기 구간을 골라 그 장과 비교합니다. 구간을 감싸는 구의 중심을 섀도우맵 텍셀 단위로 맞춰서 카메라가 움직여도 그림자 가장자리가 반짝이지 않습니다. Shadow Distance보다 먼 곳은 그림자가 없고, 마지막 구간의 끝 10%에서 서서히 사라집니다. 섀도우 패스는 구간마다 한 번씩 그리는데, 구간의 빛 범위 밖 오브젝트는 건너뜁니다. Cascaded Shadows를 끄면 예전처럼 씬 전체에 한 장을 씁니다.

그림자에는 조절할 값이 두 개 있습니다. Depth Bias는 비교하기 전에 내 깊이에서 빼는 작은 값입니다. 0이면 면이 자기 자신에게 가려져서 줄무늬(shadow acne)가 생기고, 너무 크면 그림자가 물체에서 떨어져 보입니다(peter-panning). Soft Shadows(PCF 3x3)는 주변 텍셀 9개를 비교해서 평균을 내는 방법으로, 그림자 경계의 계단을 부드럽게 만듭니다. 빛이 비스듬히 닿는 면은 Depth Bias만으로는 acne가 남아서, 비교하기 전에 위치를 면 노멀 쪽으로 조금 밀어서 비교합니다(normal offset). 비스듬할수록 많이 밀고 빛을 정면으로 받는 면은 거의 밀지 않아서, 그림자가 물체에서 떨어지지 않습니다. 빛 방향은 Yaw(수평 방향)와 Pitch(높이)로 바꿀 수 있습니다. Debug View > Shadow Map을 고르면 빛에서 본 깊이를 씬 뷰 가운데 정사각형에 보여 줍니다.

노멀 + 깊이 프리패스는 메인 패스 전에 화면에 보이는 오브젝트의 뷰 공간 노멀과 깊이를 텍스처 두 장에 따로 그리는 단계입니다. SSAO와 디버그 화면(Depth, Normal)이 이 텍스처를 읽습니다. MSAA를 켜도 이 텍스처는 항상 1x라서 셰이더가 바로 읽을 수 있습니다. SSAO가 꺼져 있고 이 텍스처를 보여 주는 디버그 화면도 아니면 그리지 않습니다.

SSAO(Screen Space Ambient Occlusion)는 구석이나 물체가 바닥에 닿는 곳처럼 주변이 막힌 곳을 어둡게 만드는 기술입니다. 픽셀마다 노멀 쪽 반구 안에 점 16개를 찍고, 각 점을 화면에 투영해서 그 자리에 보이는 표면이 점보다 카메라에 가까우면 "가려졌다"고 셉니다. 가려진 비율이 높을수록 AO가 어두워집니다. 점 16개만 쓰면 줄무늬가 생겨서 4x4 노이즈로 픽셀마다 반구를 돌리고, 그 얼룩은 4x4 평균 블러로 지웁니다. 결과는 ambient(간접광 대신 쓰는 고정 밝기)에만 곱하고 직접광에는 곱하지 않습니다. Radius는 반구 크기, Intensity는 진하기입니다. 화면에 보이는 깊이만 쓰기 때문에 화면 밖이나 다른 물체 뒤에 있는 물체의 영향은 들어가지 않습니다.

MSAA(Multi-Sample Anti-Aliasing)는 픽셀 하나에 샘플을 4개씩 두고 그린 뒤, 마지막에 평균을 내서(resolve) 가장자리의 계단을 부드럽게 만드는 방법입니다. 켜면 4x 컬러 / 깊이 텍스처에 그리고, 스카이박스, 디버그 화면, 하이라이트까지 그린 다음 Scene 패널이 보여 주는 1x 텍스처로 resolve 합니다. 삼각형 가장자리에만 효과가 있고, 그림자 경계처럼 셰이더에서 정해지는 계단에는 효과가 없습니다.

FXAA(Fast Approximate Anti-Aliasing)는 M13에서 넣었습니다. 다 그린 화면(톤 매핑 뒤, 0 ~ 1)만 보고 픽셀과 주변의 밝기 차이가 큰 곳을 가장자리로 찾습니다. 가장자리가 가로인지 세로인지 정하고, 가장자리를 따라 양쪽으로 걸어가서 끝을 찾은 뒤, 끝에 가까운 픽셀일수록 옆 픽셀과 많이 섞습니다. 화면 결과만 보기 때문에 그림자 경계나 하이라이트의 계단에도 효과가 있지만, 가는 무늬가 조금 흐려질 수 있습니다. 톤 매핑 결과를 중간 텍스처에 받고 FXAA가 표시용 텍스처에 씁니다. MSAA가 켜져 있으면 삼각형 가장자리는 이미 부드러워서 차이가 작고, MSAA를 끄고 비교하면 잘 보입니다. 디버그 화면에는 적용하지 않습니다.

머티리얼은 오브젝트마다 Base Color, Metallic, Roughness, Normal Map 네 값을 가집니다. M9까지는 색 하나였는데 M10에서 머티리얼로 바꿨습니다. Inspector의 Material 구역에서 고치고, 다른 편집처럼 Undo / Redo가 됩니다(드래그 한 번 = Undo 한 번). 머티리얼은 씬 데이터라서 Command로 바꾸고, 렌더 설정은 화면을 보는 방법이라서 ini에 저장한다는 점이 다릅니다.

PBR(Physically Based Rendering)은 빛 반사를 물리 공식에 가깝게 계산하는 방법입니다. 여기서는 Cook-Torrance 방식을 썼습니다. 반사광은 세 가지를 곱해서 구합니다. 표면의 작은 면들이 하이라이트 방향을 얼마나 보는지(D, GGX), 작은 면끼리 가려서 빛이 줄어드는 정도(G, Smith), 비스듬히 볼수록 반사가 세지는 정도(F, Schlick)입니다. Metallic이 1이면 확산광이 없어지고 반사광이 물체 색을 띱니다. Roughness가 크면 하이라이트가 넓고 흐려집니다. 반사광은 보는 방향에 따라 달라서 카메라를 돌리면 하이라이트도 움직입니다. 빛 세기를 맞춰 두어서, PBR을 끄면(Lambert) 비금속은 밝기가 비슷하고 하이라이트만 사라집니다. M11까지는 환경맵이 없어서 간접광을 "ambient x 색" 하나로 대신했고, 그래서 금속은 하이라이트 말고는 꽤 어둡게 보였습니다. M12에서 IBL로 바꿨습니다.

IBL(Image Based Lighting)은 하늘 큐브맵을 "사방에서 오는 빛"으로 보고 간접광을 계산하는 방법입니다. 픽셀마다 하늘 전체를 적분하면 너무 느려서, 처음 한 번만 컴퓨트 셰이더로 텍스처 세 장을 미리 계산해 둡니다. Irradiance 큐브맵(32x32)은 "이 노멀 방향 반구에서 들어오는 빛의 평균"이고, 확산 간접광에 씁니다. 위를 보는 면은 하늘색, 아래를 보는 면은 물빛을 받습니다. Prefiltered 큐브맵(128x128, 밉 5단계)은 roughness별로 흐리게 만든 반사 환경입니다. 밉 0은 하늘 그대로(roughness 0), 밉 4는 아주 흐린 하늘(roughness 1)이고, 셰이더는 반사 방향과 roughness로 읽을 밉을 고릅니다. BRDF LUT(256x256)는 (N·V, roughness)마다 반사 세기 배율 두 개를 미리 적분해 둔 표입니다. 반사 간접광 = prefiltered 색 x (F0 x scale + bias)로 계산합니다. 그래서 매끈한 금속 구에는 하늘(나무, 보트)이 비치고, 거칠수록 흐려집니다. SSAO는 IBL 간접광 전체에 곱합니다. IBL을 끄면 예전 "ambient x 색"으로 돌아갑니다. IBL Intensity 기본값은 0.5입니다. 하늘이 밝아서 1로 두면 그림자 속이 너무 밝아져 그림자가 잘 안 보였기 때문입니다. IBL은 하늘만 반사해서 다른 오브젝트나 바닥은 비치지 않습니다.

한 프레임은 `RenderScene` 안에서 다음 순서로 그립니다. 준비(카메라 행렬, 컬링, 빛 행렬, 프레임 상수) → 섀도우 패스 → 프리패스 + SSAO → 메인 패스(오브젝트, 스카이박스, 디버그 화면, 하이라이트, resolve) → 후처리(톤 매핑) 순서입니다. M11에서 `RenderScene`이 이 단계 함수들을 순서대로 부르기만 하도록 정리했습니다. 단계끼리 넘기는 값은 `FrameContext` 구조체에 담겨 있습니다.

HDR(High Dynamic Range)은 씬을 8비트(0~1) 대신 float 텍스처에 그려서, 1보다 밝은 값도 잘리지 않고 남게 하는 방법입니다. 이렇게 그린 값은 모니터에 바로 보여 줄 수 없어서, 마지막에 톤 매핑 패스가 0~1로 줄여서 표시용 8비트 텍스처에 씁니다. Scene 패널은 이 표시용 텍스처를 보여 줍니다. 톤 매핑 패스는 세 가지를 순서대로 합니다. 먼저 노출(Exposure)만큼 색에 2^EV를 곱합니다. 그다음 ACES 근사 곡선으로 밝기를 줄입니다. 이 곡선은 어두운 곳은 거의 그대로 두고 밝은 곳은 점점 눌러서, 아무리 밝아도 1을 넘지 않게 합니다. 톤 매핑을 끄면 1에서 그냥 자르기 때문에, 노출을 올리면 밝은 곳이 하얗게 뭉칩니다. 마지막으로 감마 보정을 합니다.

감마 보정은 "빛 계산은 선형 값으로 하고, 화면에 보낼 때만 sRGB로 바꾸는 것"입니다. 모니터용 색(sRGB)은 어두운 쪽에 값을 많이 쓰도록 휘어 있어서, 그 값으로 빛을 더하고 곱하면 중간 밝기가 실제보다 어둡게 나옵니다. 그래서 셰이더가 머티리얼 색, 하이라이트 색, 하늘 큐브맵 색을 읽자마자 2.2 제곱해서 선형으로 바꾸고, 톤 매핑 패스가 마지막에 1/2.2 제곱으로 되돌립니다. 정확한 sRGB 식은 구간이 둘로 나뉘는데, 여기서는 많이 쓰는 근사인 2.2 제곱을 썼습니다. 머티리얼에는 계속 "보이는 색"을 저장해서 색 선택기에서 고른 색이 화면에서 비슷하게 보입니다. 감마 보정을 켜면 그림자 속처럼 ambient만 받는 곳이 예전보다 덜 어둡게 보입니다. Debug View 화면(깊이, 노멀 등)은 값을 그대로 보여 줘야 해서 노출, 톤 매핑, 감마를 모두 건너뜁니다. 감마와 톤 매핑을 둘 다 끄면 M10까지와 같은 화면이 나옵니다.

노멀맵은 텍스처에 "표면이 어느 쪽으로 기울어 있는지"를 색으로 담아 두고, 픽셀마다 노멀을 바꿔서 평평한 면이 울퉁불퉁해 보이게 하는 방법입니다. 텍스처의 노멀은 표면 기준(탄젠트 공간: u 방향, v 방향, 바깥 방향)이라서, 정점의 tangent와 노멀로 월드 방향으로 바꿉니다. 노멀맵은 Tiles, Bricks, Bumps 세 가지이고, `tools/make_normal_maps.py`로 높이 함수에서 만든 이미지입니다. 멀리 있는 바닥에서 무늬가 반짝이지 않게 밉맵을 만들어서 씁니다. 인스턴싱을 켜면 같은 메시라도 노멀맵이 다르면 다른 묶음이 됩니다. 드로우콜 하나에는 텍스처를 하나만 묶을 수 있기 때문입니다.

알베도 텍스처는 M14에서 넣었습니다. Inspector > Material > Albedo Map에서 None, Tiles, Bricks, Bumps 중에 고릅니다. 최종 색은 텍스처 색 x Base Color라서 Base Color를 흰색으로 두면 텍스처 색 그대로 나오고, 다른 색을 고르면 그 색을 덧입힙니다. 무늬는 노멀맵과 같은 세 가지라서 같은 이름을 고르면 줄눈 위치가 맞습니다. 노멀맵과 따로 고를 수 있습니다(색과 요철은 다른 성질이라서). 텍스처는 `tools/make_textures.py`가 노멀맵과 같은 높이 함수로 만듭니다.

시차 매핑(Parallax Occlusion Mapping)도 M14에서 넣었습니다. 노멀맵은 빛만 바꿔서 비스듬히 보면 평평한 게 티가 납니다. 시차 매핑은 노멀맵 알파 채널에 넣은 높이를 "실제로 파인 홈"으로 보고, 보는 방향으로 들어가는 시선이 홈 바닥과 처음 만나는 곳의 UV를 찾습니다. 깊이를 8 ~ 32층으로 나눠 한 층씩 내려가며 찾고(비스듬히 볼수록 층이 많음), 마지막 두 층 사이를 보간합니다. 그 UV로 색과 노멀을 읽어서, 비스듬히 보면 앞쪽 턱이 뒤쪽을 가리는 것처럼 보입니다. 노멀맵이 있는 오브젝트에만 적용되고, Light > Height Scale로 깊이를 바꿉니다. 물체 가장자리 모양(실루엣), 그림자, SSAO는 평평한 면 기준 그대로입니다.

알파 블렌딩(반투명)은 M15에서 넣었습니다. Inspector > Material > Opacity(Base Color의 알파)가 1보다 작으면 반투명으로 그립니다. 반투명은 "이미 그려진 색" 위에 내 색을 알파 비율로 섞는 방식이라(내 색 x 알파 + 뒤 색 x (1 - 알파)) 그리는 순서가 중요합니다. 그래서 불투명 오브젝트와 하늘을 먼저 다 그리고, 반투명 오브젝트는 카메라에서 먼 것부터 가까운 것 순서로 하나씩 그립니다(순서가 깨지면 앞의 판을 통해 뒤의 판이 안 보입니다). 반투명은 깊이를 검사만 하고 쓰지 않아서, 불투명 물체 뒤에 있으면 가려지고 다른 반투명 물체는 가리지 않습니다. 순서가 필요해서 인스턴싱으로 묶지 않습니다. 큐브처럼 안쪽 면이 보여야 하는 물체를 위해, 오브젝트마다 뒷면(안쪽 면)을 먼저 그리고 앞면을 나중에 그립니다. 반투명 물체는 그림자를 드리우지 않고, SSAO도 받지 않습니다. Transparency > Alpha Blending을 끄면 알파를 무시하고 불투명으로 그립니다.

반투명을 섞는 방식은 Transparency > Blend Mode에서 고릅니다(이슈 정리 때 추가).
- Alpha: 위에 적은 "내 색 x 알파 + 뒤 색 x (1 - 알파)"입니다. 색 막이 화면을 일부 덮는 모델이라, 빨간 판과 초록 판이 겹치면 물감처럼 섞여 노란빛이 됩니다. 연기나 얇은 천에 어울립니다.
- Tinted Glass: 색 유리처럼 뒤에서 오는 빛을 유리 색으로 거릅니다. 결과 = 뒤 색 x 통과색 + 표면 빛입니다. 빨간 유리는 빨간 빛만, 초록 유리는 초록 빛만 통과시켜서 두 장이 겹친 곳은 어두워집니다. 통과색은 불투명도만큼 흰색에서 유리 색으로 바뀌고, 막는 양은 불투명도의 제곱입니다. 그래서 0.5 정도에서는 뒤가 잘 보이고, 1에 가까워질수록 빠르게 불투명해져서 불투명으로 그릴 때와 이어집니다. 픽셀 셰이더가 "더할 값"과 "곱할 값" 두 개를 내야 해서 듀얼 소스 블렌딩을 씁니다.

GPU 컬링은 M16에서 넣었습니다. 지금까지의 절두체 컬링은 CPU가 오브젝트마다 상자를 절두체와 비교해서 "그릴 목록"을 만들고, 그 목록으로 드로우콜을 기록했습니다. GPU 컬링은 이 비교를 GPU가 합니다. 순서는 이렇습니다.

1. CPU는 컬링하지 않고 불투명 오브젝트 전부를 인스턴싱 묶음으로 나눠서 올립니다. 인스턴스마다 메시의 로컬 상자와 묶음 번호도 같이 올립니다.
2. 컴퓨트 셰이더 하나가 묶음마다 "그리기 인자"(인덱스 수, 인스턴스 수 = 0)를 초기화합니다.
3. 컴퓨트 셰이더가 인스턴스 하나에 스레드 하나씩 돌면서, 월드 상자를 만들어 절두체 평면 6개와 비교합니다. 보이면 자기 묶음의 인스턴스 수를 1 늘리고(`InterlockedAdd`. 스레드 여러 개가 동시에 늘려도 값이 섞이지 않게), 늘리기 전 값을 자리 번호로 받아 결과 배열의 그 자리에 자기 데이터를 복사합니다.
4. 그릴 때는 `DrawIndexedInstanced(인덱스 수, 인스턴스 수, ...)` 대신 `ExecuteIndirect`를 씁니다. 인자를 CPU가 넘기지 않고 GPU 버퍼(3번에서 채운 것)에서 읽으라는 명령입니다. CPU는 "몇 개가 보였는지" 모르는 채로 명령을 기록하고, 실제 개수는 GPU가 그릴 때 정해집니다.

이렇게 하는 이유는 오브젝트가 아주 많을 때 CPU가 하나씩 비교하는 시간을 GPU의 수많은 스레드로 옮기기 위해서입니다. 이 프로젝트는 오브젝트가 많아야 수백 개라서 실제로 빨라지지는 않고, 구조를 직접 만들어 보는 것이 목적입니다. 그리고 GPU 결과를 CPU가 바로 읽을 수 없어서(GPU는 CPU보다 1 ~ 2프레임 늦게 돈다), Stats의 drawn / culled 수는 결과를 읽기용 버퍼에 복사해 두었다가 같은 프레임 버퍼가 다시 돌아왔을 때 읽은 2프레임 전 값입니다. 섀도우 패스(빛 절두체가 따로 있음)와 반투명(정렬이 필요함)은 지금처럼 CPU 경로로 그립니다. Optimization > GPU Culling은 Frustum Culling과 GPU Instancing이 둘 다 켜져 있어야 동작합니다.

다중 광원(점광원, 스포트)은 M17에서 넣었습니다. Create > Light > Point Light / Spot Light로 만들고, 메시 없이 빛만 있는 오브젝트라 씬 뷰에는 빛 색의 작은 구(아이콘)로 보입니다. 아이콘을 클릭하면 선택되고, Inspector > Light에서 종류, 색, 세기(Intensity), 범위(Range), 스포트 각도를 바꿉니다(Undo 가능). 스포트는 오브젝트의 앞쪽(+Z)을 비추니까 Rotation으로 방향을 정합니다.
- 거리 감쇠: 빛은 거리의 제곱에 반비례해서 약해지는데(1 / d²), 그대로 두면 아주 멀리까지 조금씩 남아서 모든 픽셀이 모든 빛을 계산해야 합니다. 그래서 Range에서 정확히 0이 되게 "창"을 곱했습니다.
- 스포트: 원뿔 중심에서 벗어난 각도로 줄입니다. 안쪽 각도까지는 100%, 바깥 각도에서 0%이고 그 사이는 부드럽게 줄어듭니다.
- 지금은 포워드 방식이라 오브젝트를 그리는 픽셀 셰이더가 픽셀마다 모든 빛을 돌면서 계산합니다. 빛이 많아질수록 느려지는 이 구조가 M18(디퍼드), M19(포워드+)에서 비교할 대상입니다.
- 점광원 / 스포트는 그림자를 만들지 않습니다. 해(방향광)가 밝으면 점광원이 잘 안 보여서 Light > Sun Intensity로 해를 어둡게 할 수 있습니다.

디퍼드 렌더링은 M18에서 넣었고 Render Settings > View > Render Path에서 Forward / Deferred를 고릅니다. 포워드는 오브젝트를 그리면서 픽셀마다 조명까지 바로 계산합니다. 그래서 물체가 겹친 곳은 뒤 물체의 조명도 계산했다가 앞 물체에 덮여서 버려집니다. 디퍼드는 두 단계로 나눕니다.
1. G-Buffer 패스: 불투명 오브젝트를 그리면서 조명 없이 "표면 정보"(색, metallic, roughness, 노멀, 깊이)만 텍스처 여러 장에 씁니다. 겹친 곳은 깊이 검사로 가장 앞 물체만 남습니다.
2. 조명 패스: 화면을 덮는 삼각형 하나를 그리면서 픽셀마다 G-Buffer를 읽고 조명을 계산합니다. 그래서 조명은 화면 픽셀 수만큼만 계산합니다.
- 조명 계산 코드(그림자, SSAO, PBR, IBL, 점광원)는 포워드와 같은 함수를 씁니다. 그래서 두 방식의 결과 화면이 거의 같습니다.
- 반투명 물체는 G-Buffer에 넣을 수 없어서(픽셀마다 표면 하나만 저장) 디퍼드에서도 조명 패스 뒤에 포워드로 그립니다. 하늘, 빛 아이콘, 선택 하이라이트도 마찬가지입니다.
- G-Buffer는 픽셀마다 표면 하나라서 MSAA와 같이 쓸 수 없습니다. Deferred를 고르면 MSAA는 꺼지고, 가장자리는 FXAA로 부드럽게 할 수 있습니다.
- Stats 아래에 패스마다 GPU가 걸린 시간(밀리초)이 나옵니다. 렌더링 방식을 비교할 때 봅니다.

포워드+(Forward+)는 M19에서 넣었고 Render Path에서 Forward+를 고릅니다. 포워드인데 "픽셀마다 모든 빛"을 "픽셀마다 근처 빛만"으로 줄인 방식입니다.
1. 프리패스: 불투명 오브젝트의 깊이를 먼저 그립니다(SSAO가 쓰던 프리패스를 같이 씁니다).
2. 빛 컬링(컴퓨트 셰이더): 화면을 16 x 16 픽셀 타일로 나눕니다. 타일마다 가장 가까운 깊이와 가장 먼 깊이로 "이 타일의 표면들이 있는 공간"을 상자로 만들고, 그 상자에 범위가 닿는 빛만 목록에 넣습니다.
3. 메인 패스: 보통 포워드처럼 그리는데, 픽셀이 속한 타일의 목록에 있는 빛만 계산합니다.
- 디퍼드와 달리 오브젝트를 그리면서 조명을 계산하는 포워드라서 MSAA를 그대로 쓸 수 있습니다.
- Show Light Tiles를 켜면 타일마다 계산하는 빛 수가 색으로 보입니다(파랑 = 적음, 초록 = 8개쯤, 빨강 = 16개 이상).
- 반투명 물체는 불투명 표면 앞에 떠 있어서 타일의 깊이 범위 밖일 수 있습니다. 그래서 포워드+에서도 반투명은 빛 전체를 계산합니다.

세 방식은 Render Path만 바꾸면 화면이 거의 같고, 비용이 드는 곳만 다릅니다(M20에서 같은 장면으로 비교, 자세한 숫자는 04_ArchitectureReview 6.5절).

| | Forward | Deferred | Forward+ |
|---|---|---|---|
| 빛 계산 횟수 | 그린 픽셀(겹친 곳 포함) x 빛 전체 | 화면 픽셀 x 빛 전체 | 그린 픽셀 x 타일의 빛 |
| 더 하는 일 | 없음 | G-Buffer 패스 (텍스처 4장) | 프리패스 깊이 + 빛 컬링 |
| MSAA | 됨 | 안 됨 (FXAA) | 됨 (가장자리 일부 샘플은 빛이 빠질 수 있음) |
| 반투명 | 포워드 | 포워드 (따로 그림) | 포워드, 빛 전체 |
| 빛 256개 장면 (불투명 조명) | 약 2.1ms | 약 1.8ms | 약 0.6 ~ 0.9ms |

#### 사용자 조작 흐름

1. 아래쪽 Render Settings 탭을 엽니다. (안 보이면 Window > Reset Layout)
2. Create > Test Grid (10x10)으로 오브젝트 100개를 만듭니다.
3. GPU Instancing을 껐다 켜면서 Draw calls 숫자를 봅니다. 화면은 같아야 합니다.
4. 카메라를 돌리거나 Far Plane을 줄이면서 culled 숫자가 바뀌는 것을 봅니다.
5. Debug View를 Depth로 바꾸면 깊이 화면이 나옵니다.
6. Light의 Yaw / Pitch를 움직이면 그림자가 돌고 길이가 바뀝니다. Depth Bias를 0으로 내리면 acne를 볼 수 있습니다.
7. Debug View를 Shadow Map으로 바꾸면 빛에서 본 깊이가 나옵니다. CSM을 켜면 구간마다 한 장씩 3장이 나란히 보입니다. Shadows > Show Cascades를 켜면 구간이 빨강, 초록, 파랑으로 칠해지고, Shadow Distance로 그림자 거리를 바꿉니다. Test Grid처럼 넓은 씬에서 Cascaded Shadows를 껐다 켜면 가까운 그림자 선명도 차이가 잘 보입니다.
8. MSAA 4x를 껐다 켜면서 가장자리 계단을 비교합니다. MSAA를 끄고 FXAA를 켜면 화면 결과만으로 다듬은 가장자리를 볼 수 있습니다.
9. SSAO를 켜고 Debug View > SSAO에서 AO만 봅니다. Radius / Intensity로 범위와 진하기를 바꿉니다. Debug View > Normal은 뷰 공간 노멀을 색으로 보여 줍니다.
10. Create > Material Test (5x5)를 누르면 구 25개가 생깁니다. 가로로 갈수록 Metallic, 안쪽으로 갈수록 Roughness가 커집니다. Light > PBR 체크로 Lambert와 비교합니다. Environment > IBL을 켜고 끄면 금속 구에 하늘이 비치는지 볼 수 있고, IBL Intensity로 간접광 세기를 바꿉니다.
11. 오브젝트를 골라 Inspector > Material에서 Normal Map을 고르고, Light > Normal Mapping 체크로 켜고 끄며 비교합니다. Create > Texture Test를 누르면 세 가지 무늬(알베도 + 노멀맵)를 붙인 큐브와 바닥 조각이 생깁니다. Light > Parallax Mapping을 껐다 켜고 Height Scale을 바꾸면서, 카메라를 낮춰 비스듬히 보면 차이가 잘 보입니다.
12. Create > Transparency Test를 누르면 색이 다른 반투명 판 3장이 생깁니다. 카메라를 돌려 보면 판끼리 겹친 곳에서 색이 섞이고 뒤의 오브젝트가 비칩니다. 오브젝트의 Opacity를 낮추면 반투명이 됩니다.
13. Create > Test Grid를 만들고 Optimization > GPU Culling을 켜고 끄며 화면이 같은지, Stats의 drawn / culled 수가 같은지 봅니다.
14. Create > Light Test로 점광원 64개를 만들고, Light > Sun Intensity를 0으로 내리면 빛마다 색이 다른 둥근 빛이 바닥에 생깁니다. Local Lights > Point / Spot Lights로 켜고 끕니다.
15. Render Path를 Deferred로 바꾸면 화면은 거의 그대로이고, Stats의 GPU time에서 G-Buffer 시간이 생기고 Main 시간이 바뀝니다.
16. Render Path를 Forward+로 바꾸고 Show Light Tiles를 켜면 화면이 16 x 16 타일로 나뉘어 빛이 많은 곳일수록 초록 → 빨강으로 보입니다.
17. Create > Light Stress Test로 빛 256개를 만들고 Render Path를 바꿔 가며 Stats의 GPU time을 보면, 빛이 많을수록 Forward+의 Main 시간이 가장 적게 늘어납니다.
18. Image 구역에서 Tone Mapping (ACES), Gamma Correction (sRGB)을 껐다 켜며 비교합니다. 둘 다 끄면 M10까지의 화면입니다. Exposure를 +3까지 올려 보면, 톤 매핑이 켜져 있을 때는 밝은 곳이 부드럽게 눌리고 꺼져 있을 때는 하얗게 뭉칩니다.
19. Reset to Default로 처음 설정으로 돌아갑니다. 설정은 껐다 켜도 남아 있습니다.

#### 주요 모듈

| 클래스 | 모듈(계층) | 책임 |
|---|---|---|
| `RenderSettings`, `RenderStats` | Renderer (공개, 값 구조체) | 에디터와 렌더러가 주고받는 값. DX12 타입 없음 |
| `Frustum`, `IsAABBInFrustum` | Core | 평면 6개 뽑기, 상자 판정 |
| `DX12Renderer` | Renderer (내부) | 패스 순서 정하기, 컬링, 통계 세기 |
| `FrameContext` | Renderer (내부, 구조체) | 한 프레임 동안 단계끼리 넘기는 값 (행렬, 그릴 목록, 프레임 상수 주소) |
| `ToneMapPass` | Renderer (내부) | HDR 씬 컬러 → 노출, ACES, 감마 → 표시용 텍스처 (FXAA를 켜면 FXAA 입력 텍스처) |
| `FxaaPass` | Renderer (내부) | FXAA 입력 텍스처, 가장자리 찾아 섞기 → 표시용 텍스처 |
| `DebugViewPass` | Renderer (내부) | 디버그 화면 (깊이, 섀도우맵, 노멀, SSAO) |
| `RenderTexture` | Renderer (내부) | 씬 뷰 크기를 따라가는 텍스처 + RTV/DSV + SRV |
| `NormalDepthPass` | Renderer (내부) | 프리패스 노멀 / 깊이 텍스처, 그리기 전후 상태 전환 |
| `SsaoPass` | Renderer (내부) | 샘플 커널, 노이즈, SSAO / 블러 PSO, AO 텍스처 두 장 |
| `SceneViewTarget` | Renderer (내부) | 씬 뷰 HDR 1x / 4x 텍스처, MSAA resolve, 표시용 텍스처 (ImGui가 읽음) |
| `TextureCache` | Renderer (내부) | 노멀맵 / 알베도 번호 → 파일, 밉맵 만들기, 업로드, SRV. 노멀맵이 없으면 평평한 1x1 |
| `LoadImageRgba8` (TextureLoader) | Renderer (내부) | WIC로 PNG를 RGBA 8비트로 읽기 |
| `Material` | Scene | 색, Metallic, Roughness, 노멀맵 번호 (파일은 모름) |
| `SetMaterialCommand` | Editor | 머티리얼 편집 Undo / Redo |
| `SceneDrawing` | Renderer (내부) | 오브젝트 모으기, MeshId 묶기, 목록 그리기, 빛 행렬 계산 (메인 / 섀도우 패스가 같이 씀) |
| `SkyboxPass` | Renderer (내부) | 하늘 PNG 6장 읽기(없으면 그라데이션), 밉맵, 큐브맵 업로드, 하늘 그리기 |
| `IblPass` | Renderer (내부) | 컴퓨트 셰이더로 BRDF LUT, irradiance, prefiltered 큐브맵을 한 번 계산 |
| `ShadowMapPass` | Renderer (내부) | 섀도우맵 텍스처 배열(구간마다 한 장), 그리기 전후 상태 전환 |
| `ShadowCascades` | Renderer (내부, 함수) | CSM 구간 나누기, 구간별 빛 행렬, 텍셀 스냅 (CPU 계산만) |
| `ScenePipeline` | Renderer (내부) | 메시 PSO 18개 (Lit, 인스턴싱, 하이라이트, 반투명 앞면 / 뒷면, 색 유리 앞면 / 뒷면 x 1x / 4x, 섀도우 깊이 2개, 프리패스 2개) |
| `GpuCullingPass` | Renderer (내부) | 컴퓨트 셰이더로 절두체 컬링, 결과 인스턴스 배열과 그리기 인자 버퍼, `ExecuteIndirect`, 통계용 읽기 버퍼 |
| `Light`, `LightType` | Scene | 점광원 / 스포트의 값 (종류, 색, 세기, 범위, 각도). 위치 / 방향은 Transform |
| `SetLightCommand` | Editor | 빛 편집 Undo / Redo |
| `CollectLights`, `LightData` | Renderer (내부) | 씬의 빛을 셰이더용 배열(t8)로 모으기 |
| `GBufferPass` | Renderer (내부) | 디퍼드 G-Buffer 텍스처 4장과 Begin / End |
| `GpuTimer` | Renderer (내부) | 타임스탬프 쿼리로 패스마다 GPU 시간 재기 |
| `LightCullingPass` | Renderer (내부) | 포워드+ 타일 빛 컬링 (컴퓨트 셰이더, 결과 버퍼 t13) |
| `ShaderCompiler` | Renderer (내부) | HLSL 컴파일 (파이프라인과 패스가 같이 씀) |
| `RenderSettingsPresenter` / `RenderSettingsView` | Editor/UI | 패널 |
| `RenderSettingsStore` | Editor/Services | `render_settings.ini` 읽기 / 쓰기 |
| `EditorCamera` | Editor/Services | Far 거리 |

#### 연동 구조

```mermaid
sequenceDiagram
    participant V as RenderSettingsView
    participant P as RenderSettingsPresenter
    participant St as RenderSettingsStore
    participant App as EditorApp
    participant R as DX12Renderer

    V->>P: OnInstancingChanged(false)
    P->>St: Save(settings, far)
    App->>R: SetSettings(P.GetSettings())
    App->>R: RenderScene(...)
    Note over R: 1. 그릴 오브젝트 고르기 (컬링)<br/>2. 섀도우 패스 (컬링 전 목록)<br/>3. 프리패스 + SSAO (필요할 때)<br/>4. 메인 패스 (1x / 4x, 인스턴싱이면 메시 + 노멀맵별로 묶기)<br/>5. 스카이박스 / 디버그 화면 / 하이라이트 / resolve<br/>6. 톤 매핑 (HDR → 표시용 텍스처)<br/>(메인 패스는 오브젝트 / 묶음마다 노멀맵 t3을 바꿔 넣는다)
    App->>P: SetStats(R.GetLastStats())
    V->>P: GetStats() 다음 프레임에 표시
```

이 그림에서 볼 점은 Presenter와 렌더러가 서로를 모른다는 것입니다. 둘 다 `RenderSettings.h`의 값 구조체만 알고, 값을 옮기는 일은 App이 합니다. 그래서 기술을 하나 추가할 때 바뀌는 곳은 구조체 필드, 렌더러 안쪽, 패널 체크박스, 저장 키 한 줄씩입니다.

## 4. 단축키와 조작법 정리

| 분류 | 조작 | 동작 |
|---|---|---|
| 편집 | Ctrl+Z | 되돌리기 (Undo) |
| 편집 | Ctrl+X | 다시 하기 (Redo) |
| 편집 | Ctrl+D | 선택한 오브젝트 복제 |
| 편집 | Delete | 선택한 오브젝트 삭제 |
| 편집 | F2 / 더블클릭 | 이름 바꾸기 (Enter, 다른 곳 클릭: 확정 / Esc: 취소) |
| 파일 | Ctrl+N | 새 씬 (Undo 이력도 비움) |
| 선택 | 클릭 / Ctrl+클릭 | 선택 / 추가 선택, 빼기 (Objects, 씬 뷰 둘 다) |
| 카메라 | 우클릭 드래그 | 둘러보기 |
| 카메라 | 우클릭 + WASDQE | 비행 이동 (Shift: 빠르게) |
| 카메라 | Alt + 좌클릭 드래그 | 피벗 기준 궤도 회전 |
| 카메라 | 휠 클릭 드래그 | 평행 이동 |
| 카메라 | 휠 | 줌 |
| 카메라 | F | 선택한 오브젝트로 포커스 |

Redo는 보통 Ctrl+Y지만, 이 프로젝트에서는 직접 쓰기 편한 Ctrl+X로 정했습니다. 그래서 Ctrl+X는 잘라내기가 아닙니다.
