# CLAUDE.md — LiteEngine (DirectX 12 경량 에디터)

Claude Code가 세션을 시작할 때 가장 먼저 읽는 지침이다. 항상 지킬 규칙만 적었고, 세부 내용은 `docs/guide/`에 있다.

---

## 1. 프로젝트 요약

DirectX 12로 만드는 **작고 가벼운 자체 엔진 에디터(툴)**.
목표는 기능을 많이 넣는 것이 아니라 **엔진 구조를 직접 설계해 보는 것**이다.
SOLID, Onion Architecture, MVP를 필요한 만큼만 적용해서 **결합도는 낮고 응집도는 높은, 재사용하기 쉬운 구조**를 만든다.
"가볍게"가 원칙이다. 모듈, 인터페이스, 패턴은 **지금 필요한 것만** 만든다.

### 핵심 기능 (이 범위 밖의 기능은 사용자가 요청할 때만 만든다)
1. **툴 UI**: 도킹 레이아웃, 메인 메뉴, 오브젝트 목록, 속성 편집, 씬 뷰, 콘솔
2. **기본 메시 생성 및 렌더링**: 큐브, 구, 평면 / 단색 + 방향광
3. **오브젝트 관리**: 생성 / 삭제 / 복제 / 이름 변경 / 트랜스폼 편집 / Undo·Redo
4. **픽킹**: 씬 뷰 클릭으로 선택, 선택 하이라이트
5. **입력 처리**: 입력 상태 관리, 에디터 카메라, 단축키, UI와 씬 뷰 사이 입력 분배
6. **그래픽스 기술** (사용자 요청으로 추가, F1~F5 이후): 깊이맵, 절두체 컬링, GPU 인스턴싱, 큐브맵 스카이박스, 섀도우맵, SSAO, MSAA, 노멀맵, PBR

### 기술 스택
- C++20, Visual Studio 2026 (v145 툴셋), x64, Windows 10/11
- CMake 3.25+ (모듈마다 static library 타깃 → 의존성 규칙을 빌드가 강제)
- DirectX 12, DirectXMath, `d3dx12.h`, HLSL(`D3DCompileFromFile`, SM 5.1)
- Dear ImGui **docking 브랜치** (Win32 + DX12 백엔드)
- `external/`의 외부 라이브러리는 수정하지 않는다

---

## 2. 작업 방식

- 사용자는 엔진 구조를 공부하는 게임 프로그래머다. 결과물보다 **"왜 이렇게 나눴는지" 이해하는 것**을 중요하게 생각한다.
- **대화, 코드 주석, 문서 모두 한국어.**
- 이미지나 GUI 다이어그램은 요청할 때만 만든다. 문서 안의 UML은 Mermaid 텍스트로 쓴다.

### 마일스톤 작업 순서
1. `docs/guide/03_Features.md`의 로드맵에서 현재 마일스톤을 확인한다.
2. **계획을 먼저 보여 주고 승인받는다.** 만들 파일과 소속 모듈, 새 클래스와 책임 한 줄, 그렇게 나누는 이유를 보여 준다.
3. 작은 단위로 구현하고, 단위마다 빌드해서 **경고 0, 에러 0**을 확인한다.
4. 화면 결과는 직접 볼 수 없다. 사용자에게 확인할 항목을 체크리스트로 주고 결과를 받는다.
5. `docs/guide/04_DocRules.md`의 갱신 표에 따라 `docs/project/` 문서를 갱신한다.
6. 커밋한다. (사용자가 커밋하지 말라고 하면 하지 않는다)
7. 사용자에게 짧게 정리해 준다: 이번에 적용한 구조와 이유, 다음 단계에서 주의할 점.

---

## 3. 절대 규칙

### 의존성
- 모듈 의존은 `docs/guide/01_Architecture.md`의 **의존성 표**만 허용한다. 순환 의존은 금지다.
- `d3d12.h`, `dxgi*.h`는 **Renderer 모듈의 `src/`(비공개 구현)와 App에서만** include한다. Renderer의 공개 헤더에는 DX12 타입이 나오지 않는다.
- `windows.h`는 **Platform 모듈의 `src/`, Renderer `src/`, App에서만** include한다.
- `imgui.h`는 **`Editor/UI/Views/`와 App에서만** include한다. Presenter는 ImGui를 모른다.
- `Core`와 `Scene`은 OS, 그래픽스 API, UI 라이브러리를 전혀 모른다.

### 설계
- 전역 싱글턴은 만들지 않는다. 객체는 App의 `EditorApp`(Composition Root)에서 만들고 **생성자 주입**으로 넘긴다. 예외는 `Log` 하나다.
- 멤버로 오래 들고 있는 오브젝트 참조는 포인터 대신 **`ObjectId`**를 쓴다.
- 오브젝트 삭제는 **프레임 끝에 지연 처리**한다.
- GPU 리소스는 **GPU가 다 쓴 뒤에 해제**한다(DeferredRelease).
- 씬을 바꾸는 사용자 조작은 **Command**로 만들어 `CommandHistory`로 실행한다.

### 코드 문체
- 코드는 **프로그래밍 2년차 주니어가 직접 쓴 것처럼** 작성한다. 짧고 영리한 코드보다 조금 길고 비효율적이어도 **읽으면 바로 이해되는 코드**를 쓴다. (`02_CodingRules.md` 6절)
- 표준 알고리즘 / ranges / 람다 체인 대신 직접 for문, `auto` 대신 명시적 타입, 템플릿 기교 금지, Allman 중괄호, 단계별 번호 주석.
- 단, 버그, 경고, 누수, 구조 규칙 위반은 허용하지 않는다. "주니어스러움"은 표현 방식의 이야기다.

### 범위
- 현재 마일스톤 범위를 넘는 기능, "나중에 쓸 것 같은" 인터페이스와 추상화는 만들지 않는다.
- 구조를 바꿔야 하면 먼저 이유와 대안을 설명하고 승인을 받는다.

### 문서
- `docs/project/` 문서는 **입문 프로그래머가 직접 쓴 것 같은 문체**로 쓴다. (`04_DocRules.md`)
- **디버깅 기록과 날짜는 절대 지어내지 않는다.** 날짜는 `date`, `git log --date=short`로 확인한다.
- `docs/guide/`는 사용자가 요청할 때만 수정한다.

---

## 4. 문서 지도

| 문서 | 내용 |
|---|---|
| `docs/guide/01_Architecture.md` | 계층, 모듈, 의존성 표, 적용 원칙과 패턴, MVP, 프레임 루프 |
| `docs/guide/02_CodingRules.md` | 코딩 컨벤션, 소유권, 에러 처리, DX12 구현 규칙 |
| `docs/guide/03_Features.md` | 핵심 기능 6개 명세, 완료 기준, 로드맵 |
| `docs/guide/04_DocRules.md` | 산출물 문서 문체와 작성 규칙, 갱신 시점 |
| `docs/project/01_CoreFeatures.md` | (산출물) 핵심 기능, 동작 방식, 사용자 조작 흐름, 주요 모듈, 연동 구조 |
| `docs/project/02_Progress.md` | (산출물) 기능별 구현 현황, 계획 대비 실제 일정 |
| `docs/project/03_DebugLog.md` | (산출물) 문제의 증상, 분석, 해결 |
| `docs/project/04_ArchitectureReview.md` | (산출물) UML 구조 시각화, 프로젝트 리뷰 |

---

## 5. 빌드와 실행

```bat
cmake -S . -B build -G "Visual Studio 18 2026" -A x64
cmake --build build --config Debug
build\bin\Debug\LiteEditor.exe
```
- 컴파일 옵션은 `/W4 /permissive- /utf-8`. Debug 빌드에서는 D3D12 Debug Layer를 항상 켠다.
- `assets/shaders/*.hlsl`은 빌드 후 실행 파일 폴더로 복사한다.

## 6. 커밋 규칙

```
<type>(<module>): <한국어 요약>

- 무엇을, 왜 바꿨는지
```
- type: `feat`, `fix`, `refactor`, `docs`, `build`, `chore`
- module: `core`, `scene`, `platform`, `renderer`, `editor`, `app`, `docs`
- 한 커밋에는 목적 하나만 담는다.
