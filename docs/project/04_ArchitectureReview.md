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

| 모듈 | 하는 일 | 현재 상태 (M0) |
|---|---|---|
| Core | 수학, 로그, 이벤트, ID, 기하 같은 순수 계산 | `Log`, `LE_ASSERT`만 있음 |
| Scene | 오브젝트, 트랜스폼, 메시 저장소, 레이캐스트 | 자리표시 파일만 있음 |
| Platform | Win32 창과 입력을 감쌈 | 자리표시 파일만 있음 |
| Renderer | DX12를 `IRenderer` 뒤에 감춤 | 자리표시 파일만 있음 |
| Editor | 선택, Undo, 카메라 같은 에디터 기능과 화면(MVP) | 자리표시 파일만 있음 |
| App | 모든 객체를 만들고 연결하고, 메인 루프를 돌림 | 모듈 연결만 확인하는 `main.cpp` |

### "안쪽은 바깥을 모른다"를 지키는 방법

규칙을 사람이 기억해서 지키는 건 금방 깨질 것 같아서, 빌드가 대신 막게 했습니다. 방법은 두 가지입니다.

첫째는 CMake 타깃입니다. 모듈마다 static library 타깃을 만들고, `include/` 폴더만 PUBLIC으로 열었습니다. 그러면 `target_link_libraries`에 적지 않은 모듈의 헤더는 include 경로에 아예 없어서 컴파일 에러가 납니다. M0에서 실제로 금지된 include 6가지(Scene→Platform, Platform→Scene, Platform→Renderer, Renderer→Platform, Renderer→Editor, Editor→imgui 백엔드)를 하나씩 넣어 봤고, 모두 `error C1083: 포함 파일을 열 수 없습니다`로 막혔습니다. 반대로 허용된 Renderer→Scene은 그대로 빌드됐습니다.

처음에는 위반 5개를 한꺼번에 넣고 빌드했는데 에러가 Core 하나만 나왔습니다. Core가 실패하니까 Core에 의존하는 나머지 모듈은 아예 빌드를 시도하지 않았기 때문입니다. 그래서 위반을 하나씩 따로 넣어서 다시 확인했습니다.

둘째는 include 검사 스크립트(`tools/check_includes.py`)입니다. CMake는 모듈 단위로만 막을 수 있다는 걸 하다 보니 알게 됐습니다. 예를 들어 Editor는 Renderer의 `Camera` 타입만 써야 하는데, Renderer를 링크하는 순간 `IRenderer.h`까지 다 보입니다. "imgui는 Views 폴더에서만" 같은 폴더 단위 규칙도 CMake로는 나눌 수 없습니다. 이런 규칙은 스크립트가 `#include` 줄을 읽어서 검사합니다. 컴파일은 되지만 규칙에 어긋나는 include 5가지(Scene에 `windows.h`, Core에 `d3d12.h`, Editor 일반 폴더에 `imgui.h`, Editor에 `Renderer/RendererModule.h`, Renderer에 `DirectXMath.h`)를 넣어 보니 스크립트가 5개를 모두 찾았습니다.

### 일부러 하지 않은 것

RHI 같은 별도 그래픽스 추상 계층은 만들지 않았습니다. 쓰는 API가 DX12 하나뿐이라서, `IRenderer` 인터페이스 하나로 DX12를 감추는 것으로 충분하다고 판단했습니다. 다른 API가 필요해지면 그때 Renderer 내부를 나눌 생각입니다.

컴포넌트 시스템도 만들지 않기로 했습니다. 오브젝트에 필요한 데이터가 Transform과 MeshRenderer 두 개뿐이라서, 범용 구조를 만들면 복잡도만 늘어난다고 봤습니다.

## 2. 모듈별 클래스 구조 (UML)

<!-- 작성 지침: 모듈마다 classDiagram 1개, 클래스 10개 이하. 그림 아래에 "이 그림에서 볼 점"을 2~3문장 쓴다. -->

### 2.1 Core / Scene
### 2.2 Platform / Renderer
### 2.3 Editor Services
### 2.4 Editor UI (MVP)

## 3. 주요 흐름 (시퀀스 다이어그램)

<!-- 작성 지침: 실제 코드의 호출 순서와 같아야 한다. -->

### 3.1 한 프레임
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
<!-- 구조적으로 아쉬운 부분. 책임이 너무 많은 클래스, 어색한 의존 등 -->

### 6.2 이슈
<!-- 아직 고치지 못한 버그, 알려진 제약 -->

### 6.3 개선점
<!-- 지금 규모에서 바로 고칠 수 있는 것, 예상 작업량 -->

### 6.4 향후 개선 방향
<!-- 규모가 커지면 필요한 것. 예: 컴포넌트 시스템, 렌더러 내부 계층 분리, 부모 / 자식 계층, 직렬화, GPU 픽킹. 각각 왜 필요한지 -->

## 7. 마치며

<!-- 작성 지침: 프로젝트를 하면서 구조에 대한 생각이 어떻게 바뀌었는지 5~8문장. 구체적인 경험을 근거로 쓴다. -->
