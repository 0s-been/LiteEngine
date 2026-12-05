# 01. 아키텍처

구조 원칙은 두 가지다.
1. **가볍게**: 모듈은 6개뿐이고, 인터페이스는 경계(바깥 기술과 만나는 곳)에만 둔다.
2. **재사용 가능하게**: 안쪽 모듈(Core, Scene)은 그대로 떼어서 다른 프로젝트에서 쓸 수 있어야 한다.

---

## 1. 계층 (Onion)

규칙은 하나다. **의존은 바깥에서 안쪽으로만 한다.** 안쪽은 바깥의 존재를 모른다.

```mermaid
flowchart TB
    App["App — 조립(Composition Root), 메인 루프, ImGui 백엔드 연결"]
    EditorUI["Editor/UI — View(ImGui) + Presenter"]
    EditorSvc["Editor/Services — 선택, Undo, 에디터 카메라, 단축키"]
    Renderer["Renderer — IRenderer(공개) / DX12Renderer(비공개 구현)"]
    Platform["Platform — Window, Input (Win32는 비공개 구현)"]
    Scene["Scene — 오브젝트, 트랜스폼, 메시 저장소, 레이캐스트"]
    Core["Core — 수학, 로그, 이벤트, ID, 기하(메시 생성, Ray, AABB)"]
    App --> EditorUI --> EditorSvc
    App --> Renderer & Platform
    EditorSvc --> Scene & Platform
    EditorUI -.-> Renderer
    Renderer --> Scene --> Core
    Platform --> Core
```

| 계층 | 모듈 | 성격 |
|---|---|---|
| 0. 도메인 | Core, Scene | 순수 C++. OS / 그래픽스 / UI 없이 컴파일되고 테스트할 수 있다 |
| 1. 경계 | Platform, Renderer | 바깥 기술(Win32, DX12)을 감싼다. **공개 헤더는 순수 C++**, 구현만 기술을 안다 |
| 2. 애플리케이션 | Editor/Services | 에디터 기능(유스케이스) |
| 3. 프레젠테이션 | Editor/UI | 화면. MVP |
| 4. 조립 | App | 모든 구체 클래스를 만들고 연결한다. 로직은 두지 않는다 |

### 왜 RHI 같은 별도 그래픽스 추상 계층을 두지 않는가
그래픽스 API는 DX12 하나뿐이다. 그래서 `IRenderer`라는 **큰 단위 인터페이스 하나**로 DX12를 감춘다.
에디터는 "씬을 그려 줘", "결과 텍스처를 줘"만 알면 된다. 버퍼, PSO, 디스크립터는 Renderer 안에서만 다룬다.
나중에 다른 API가 필요해지면 그때 Renderer 내부를 나눈다. (리뷰 문서의 "향후 개선 방향" 후보)

---

## 2. 모듈과 책임

모든 모듈은 CMake static library 타깃이다(App만 실행 파일). 네임스페이스는 `le::<module>`이다.
각 모듈은 `include/<Module>/`(공개)와 `src/`(비공개)로 나누고, **`include/`만 PUBLIC으로 연다.**

### Core (`le::core`)
- `Math`(DirectXMath 래퍼: `Vec3`, `Quat`, `Mat4`), `Log` + `ILogSink`, `EventBus`, `Assert`
- 기하: `Vertex`, `MeshData`, `Primitives`(Cube / Sphere / Plane 생성 함수), `Ray`, `AABB`, `Intersect`(Ray-AABB, Ray-Triangle)
- 기하를 Core에 둔 이유: 메시 생성과 교차 판정은 어떤 프로젝트에서도 다시 쓸 수 있는 순수 계산이다. 모듈을 따로 나눌 만큼 크지 않다.

### Scene (`le::scene`)
- `ObjectId { uint32 index; uint32 generation; }` — 삭제된 오브젝트를 안전하게 알아낼 수 있다
- `SceneObject`: 이름, 활성 여부, `Transform`, `MeshRenderer` + `bool hasMeshRenderer`
- `Transform`: 위치, 회전(Quat), 스케일, 월드 행렬 캐시(dirty flag)
- `MeshRenderer`: `MeshId`, 색, 보이기 여부 (단순한 struct)
- `MeshLibrary`: `MeshId` → `MeshData`. 같은 도형은 하나만 만들어 공유한다
- `Scene`: 생성 / 지연 삭제 / 조회 / 순회 / 스냅샷 복원, `bool Raycast(const Ray& ray, const MeshLibrary& meshes, RaycastHit& outHit)`
- **컴포넌트 시스템을 만들지 않는 이유**: 필요한 데이터가 Transform과 MeshRenderer뿐이다. 범용 컴포넌트 구조는 지금 규모에서는 복잡도만 늘린다. 종류가 늘어나면 그때 바꾼다. (리뷰 문서 후보)

### Platform (`le::platform`)
- 공개: `Window`(생성, 메시지 처리, 크기, 네이티브 핸들은 `void*`로), `Input`(키 / 마우스 상태), `KeyCode`, `MouseButton`
- 비공개(`src/`): Win32 구현. 공개 헤더에 `windows.h`가 없다
- `Window`가 Win32 메시지를 `Input`에 전달한다. ImGui가 메시지를 먼저 받을 수 있도록 **메시지 훅** 하나(함수 포인터 `MessageHook`)를 둔다

### Renderer (`le::renderer`)
- 공개: `IRenderer`, `Camera`(뷰 / 투영 데이터), `RenderOptions`
  ```cpp
  class IRenderer {
  public:
      virtual ~IRenderer() = default;
      virtual void BeginFrame() = 0;
      virtual void RenderScene(const scene::Scene& scene, const scene::MeshLibrary& meshes,
                               const Camera& camera, const std::vector<scene::ObjectId>& selected) = 0;
      virtual void ResizeSceneView(uint32_t w, uint32_t h) = 0;
      virtual uint64_t GetSceneViewTextureId() const = 0;   // ImGui::Image에 그대로 넘길 값
      virtual void EndFrame() = 0;                           // UI 그리기 이후 Present
  };
  ```
- 비공개(`src/`): `DX12Renderer`, 디바이스 / 스왑체인 / 프레임 리소스 / 디스크립터 할당 / 업로드 / DeferredRelease / 셰이더 / PSO
- `DX12Renderer.h`는 `include/Renderer/DX12/`에 두되 **App에서만** include한다. App이 ImGui DX12 백엔드를 연결할 때 디바이스 등에 접근해야 하기 때문이다

### Editor (`le::editor`)
- `Services/`: `Selection`, `CommandHistory` + `ICommand` 구현들, `EditorCamera`(조작 포함), `Shortcuts`
- `UI/Presenters/`: 패널별 Presenter (**ImGui include 금지**)
- `UI/Views/`: 패널별 View, `IPanel` (**ImGui는 여기서만**)

### App
- `main.cpp`, `EditorApp`(생성 / 연결 / 루프 / 종료), `ImGuiLayer`(ImGui 컨텍스트와 Win32 / DX12 백엔드 초기화, 프레임 시작 / 그리기)

---

## 3. 의존성 표 (이 표에 없는 의존은 금지)

| 모듈 | 의존 가능 | 외부 |
|---|---|---|
| Core | - | DirectXMath |
| Scene | Core | - |
| Platform | Core | user32 (비공개) |
| Renderer | Core, Scene | d3d12, dxgi, d3dcompiler, d3dx12 (비공개) |
| Editor | Core, Scene, Platform, Renderer(`Camera`, `RenderSettings` 값 구조체만. M7에서 `RenderSettings` 추가) | imgui (Views만) |
| App | 전부 | imgui 백엔드 |

- CMake `target_link_libraries`로 강제한다. 허용되지 않은 모듈 헤더는 include 경로에 없어서 **컴파일 에러**가 난다.
- "imgui는 Views만" 같은 폴더 단위 규칙은 `tools/check_includes.py`로 검사한다. 마일스톤마다 실행한다.

---

## 4. 적용하는 원칙과 패턴 (이것만 쓴다)

| 원칙 / 패턴 | 적용 위치 | 이유 |
|---|---|---|
| SRP | View(그리기) / Presenter(로직), Input(상태) / Shortcuts(해석) / EditorCamera(사용) | 바뀌는 이유가 다른 코드를 나눈다 |
| OCP | 패널 목록(`std::vector<std::unique_ptr<IPanel>>`), 기본 도형 목록(표 하나) | 패널 / 도형 추가 시 기존 코드는 등록 한 줄만 바뀐다 |
| ISP / DIP | `IRenderer`, Platform 공개 헤더 | 에디터가 DX12, Win32를 모르게 한다 |
| Composition Root + 생성자 주입 | `EditorApp` | 의존 관계가 생성자에 드러나고, 전역 상태가 없다 |
| MVP (Passive View) | Editor/UI | UI 코드와 에디터 로직 분리, Presenter는 ImGui 없이 테스트할 수 있다 |
| Command | `ICommand`, `CommandHistory` | Undo / Redo |
| Observer | `EventBus` | 선택 변경, 오브젝트 생성 / 삭제를 여러 Presenter에 알린다 |

- `EventBus`는 **이미 일어난 일을 알리는 데만** 쓴다(`SelectionChanged`, `ObjectCreated`, `ObjectDestroyed`). 명령을 이벤트로 보내지 않는다. 호출 흐름을 추적할 수 없게 되기 때문이다.
- 위 표에 없는 패턴은 필요해지면 사용자와 상의하고 추가한다.

---

## 5. MVP (ImGui 위에서)

ImGui는 매 프레임 UI를 다시 그리는 즉시 모드다. 그래서 **Passive View** 방식으로 나눈다.

| | 하는 일 | 하면 안 되는 일 |
|---|---|---|
| Model | `Scene`, `Selection`, `CommandHistory` | UI를 아는 것 |
| Presenter | Model을 읽어 ViewModel(그릴 데이터)을 만든다. View가 전달한 사용자 의도를 처리한다 | `imgui.h` include |
| View | ViewModel을 ImGui로 그린다. 클릭 / 입력을 Presenter 메서드로 전달한다 | 판단 로직, Scene 직접 접근 |

```cpp
// Presenter — ImGui를 모른다
struct ObjectListItem
{
    scene::ObjectId id;
    std::string name;
    bool selected;
};

class ObjectListPresenter
{
public:
    ObjectListPresenter(scene::Scene& scene, Selection& selection,
                        CommandHistory& history, core::EventBus& events);

    // 이벤트를 받았을 때만 목록을 다시 만든다
    const std::vector<ObjectListItem>& GetItems();

    void OnClicked(scene::ObjectId id, bool ctrl);
    void OnRename(scene::ObjectId id, const std::string& newName);
    void OnCreate(core::PrimitiveType type);
    void OnDeleteSelected();
};

// View — 그리기와 전달만 한다
void ObjectListView::Draw()
{
    if (ImGui::Begin("Objects"))
    {
        const std::vector<ObjectListItem>& items = m_presenter.GetItems();
        for (size_t i = 0; i < items.size(); ++i)
        {
            const ObjectListItem& item = items[i];
            if (ImGui::Selectable(item.name.c_str(), item.selected))
            {
                bool ctrlPressed = ImGui::GetIO().KeyCtrl;
                m_presenter.OnClicked(item.id, ctrlPressed);
            }
        }
    }
    ImGui::End();
}
```
- 트랜스폼 드래그 편집: View는 `OnEditBegin / OnEditPreview / OnEditCommit`만 호출한다(`IsItemActivated`, `IsItemDeactivatedAfterEdit`). Presenter는 시작 값을 기억했다가 커밋할 때 Command 하나로 기록한다. 드래그 한 번이 Undo 한 번이 된다.

---

## 6. 프레임 루프 (`EditorApp::Tick`)

순서를 고정한다. 단계를 바꾸면 이 목록부터 고친다.
```
1. window.PollEvents()          Win32 메시지 → (ImGui 훅) → Input
2. input.NewFrame()             이번 프레임 눌림 / 뗌 계산, deltaTime
3. imgui.BeginFrame()
   panels[i]->Draw()            View → Presenter → Scene / Command
4. shortcuts.Update(input)      UI가 키보드를 잡고 있으면 건너뜀
   editorCamera.Update(input)   씬 뷰가 hover / 조작 중일 때만
5. scene.FlushDestroyed()       지연 삭제 처리 + ObjectDestroyed 이벤트
6. renderer.BeginFrame()
   renderer.SetSettings(...)    Render Settings 패널의 값 (M7)
   renderer.RenderScene(...)    씬 뷰 오프스크린 텍스처에 그림, 통계는 패널로 (M7)
   imgui.Render()               백버퍼에 UI (씬 뷰 텍스처 포함)
   renderer.EndFrame()          Present
```

## 7. 수명과 종료

- `EditorApp`이 모든 객체를 `std::unique_ptr` 멤버로 가진다. **멤버 선언 순서 = 생성 순서**, 파괴는 역순이다. 의존받는 쪽을 먼저 선언한다.
- 종료 순서: GPU 대기 → ImGui 종료 → Editor → Renderer → Platform. Debug 빌드에서는 누수 리포트를 확인한다.

## 8. 구조 검증 (M6에서 실제로 해 보고 리뷰 문서에 기록)

| 시나리오 | 목표 |
|---|---|
| 새 도형(실린더) 추가 | Core에 생성 함수 1개 + 도형 표에 1줄. 메뉴는 자동으로 나타남 |
| 새 패널(Stats: FPS, 오브젝트 수) 추가 | View + Presenter 1쌍 + `EditorApp`에 등록 1줄 |
| Core + Scene만 떼어서 콘솔 테스트 프로그램 빌드 | DX12, Win32, ImGui 없이 링크 성공 |
