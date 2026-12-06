# 03. 핵심 기능 명세와 로드맵

완료 기준을 모두 통과해야 `docs/project/02_Progress.md`에서 해당 기능을 "완료"로 바꿀 수 있다.

---

## F1. 툴 UI

화면 구성 (DockSpace, 처음 실행 시 DockBuilder로 배치, `imgui.ini`에 저장)
```
┌ File  Edit  Create  Window ─────────────────────────────┐
├ Objects ─────┬ Scene ─────────────────────┬ Inspector ──┤
│ Cube         │ (씬 뷰 텍스처)              │ Name        │
│ Sphere       │                            │ Transform   │
├──────────────┴────────────────────────────┴─────────────┤
│ Console                                                 │
└─────────────────────────────────────────────────────────┘
```
- **메뉴**: File(New Scene, Exit) / Edit(Undo, Redo, Duplicate, Delete) / Create(Cube, Sphere, Plane, Empty) / Window(패널 보이기, 레이아웃 초기화)
- **Objects**: 오브젝트 목록(평면 리스트), 클릭 선택, Ctrl+클릭 추가 선택, F2로 이름 변경, 우클릭 메뉴(생성, 복제, 삭제)
- **Inspector**: 선택한 오브젝트 1개의 이름, 활성 여부, 위치 / 회전(도) / 스케일, 색. 여러 개를 선택하면 "N개 선택됨"만 표시한다
- **Scene**: 씬 뷰 텍스처 표시, 카메라 조작과 픽킹 입력을 받는다
- **Console**: 로그 레벨별 색, 필터, Clear, 자동 스크롤

완료 기준
- [ ] 위 레이아웃으로 실행되고 패널을 도킹하거나 떼어 낼 수 있다
- [ ] Window 메뉴로 패널을 숨기고 다시 열 수 있고, 레이아웃 초기화가 동작한다
- [ ] 로그가 Console에 표시되고 필터가 동작한다
- [ ] Presenter에 `imgui.h` include가 없다 (검사 스크립트 통과)
- [ ] 창 리사이즈 / 최소화 / 복원에서 크래시나 Debug Layer 메시지가 없다

## F2. 기본 메시 생성과 렌더링

- `Primitives`: `Cube(1)` 정점 24개(면마다 법선이 다름), `Sphere(0.5, 32, 16)` UV 구, `Plane(10, 10)` XZ 평면. 이름 / 생성 함수 표 하나로 관리하고, Create 메뉴는 이 표를 읽어서 만든다
- `MeshLibrary`: 시작할 때 기본 도형을 한 번만 만들고 모든 오브젝트가 `MeshId`로 공유한다
- `DX12Renderer`: `MeshId`별 GPU 버퍼 캐시(처음 그릴 때 업로드), 오프스크린 컬러 + 깊이 타깃, 방향광 Lambert + 약한 ambient
- 선택 하이라이트: 선택된 오브젝트 위에 와이어프레임을 한 번 더 그린다 (가볍게. 외곽선은 범위 밖)

완료 기준
- [ ] 세 도형이 올바른 법선으로 셰이딩된다 (뒤집힌 면이 없다)
- [ ] 같은 도형 오브젝트가 여러 개여도 GPU 버퍼는 도형당 1개다
- [ ] 씬 뷰 패널 크기를 바꾸면 종횡비가 맞게 다시 그려진다
- [ ] Debug Layer 메시지 0개, 종료 시 누수 0개
- [ ] Renderer 공개 헤더에 DX12 / Win32 타입이 없다

## F3. 오브젝트 관리

- `Scene`: `ObjectId`(세대 값 포함). `Destroy`는 표시만 하고 `FlushDestroyed`에서 실제로 지운다
- `Selection`: Select / Toggle / Clear / Contains. 변경되면 `SelectionChanged`를 발행하고, `ObjectDestroyed`를 받으면 해당 ID를 목록에서 뺀다
- Command

| Command | Execute | Undo |
|---|---|---|
| `CreateObjectCommand` | 생성 | 삭제 |
| `DeleteObjectCommand` | 스냅샷 저장 후 삭제 | 스냅샷으로 **같은 ID** 복원 |
| `DuplicateObjectCommand` | 복제(이름 뒤에 " (1)") | 복제본 삭제 |
| `RenameCommand` | 이름 변경 | 이전 이름 |
| `SetTransformCommand` | 새 값 | 이전 값 |
| `SetColorCommand` | 새 색 | 이전 색 |

- `CommandHistory`: undo / redo 스택(최대 100개). 새 Command를 실행하면 redo 스택을 비운다. 선택 변경은 Undo 대상이 아니다
- 부모 / 자식 계층과 저장 / 불러오기는 범위 밖이다

완료 기준
- [ ] 메뉴, 우클릭, 단축키로 생성 / 복제 / 삭제할 수 있다
- [ ] Inspector 드래그 한 번이 Undo 한 번이다
- [ ] 삭제 → Undo 하면 같은 ID, 같은 값으로 돌아온다
- [ ] 삭제된 ID로 조회하면 없음(`nullptr`)이 나온다
- [ ] (권장) Command의 Execute → Undo → Redo 단위 테스트 통과

## F4. 픽킹

```
SceneView(View): 이미지 기준 마우스 좌표, 이미지 크기 → ScenePresenter.OnClick(pos, size, ctrl)
ScenePresenter : 드래그가 아닌 클릭인지 판정(이동 4px 미만)
                 ray = editorCamera.ScreenPointToRay(pos, size)
                 bool hit = scene.Raycast(ray, meshLibrary, outHit)
                    ├ 월드 AABB로 1차 걸러내기
                    └ 레이를 오브젝트 로컬 공간으로 바꿔서 삼각형 검사(Möller–Trumbore), 가장 가까운 것
                 hit이 있으면 Select / Ctrl이면 Toggle, 없으면 Clear
```
- 좌표는 **씬 뷰 이미지의 왼쪽 위 기준**이다(창 기준이 아님)
- 비활성이거나 보이지 않는 오브젝트는 제외한다. 카메라 조작 중에는 픽킹하지 않는다
- 로컬 공간 레이의 t 값을 월드 거리와 비교할 수 있도록 변환 방식을 하나로 정하고 주석으로 남긴다

완료 기준
- [ ] 겹친 오브젝트 중 가장 앞의 것이 선택된다
- [ ] 구의 AABB 모서리(구 바깥)를 클릭하면 선택되지 않는다
- [ ] 회전 / 비균일 스케일이 걸린 오브젝트도 정확히 선택된다
- [ ] 씬 뷰 패널을 다른 위치로 도킹해도 정확하다
- [ ] 선택 하이라이트가 Objects, Inspector와 동기화된다

## F5. 입력 처리

```
Win32 메시지 → (ImGui 훅) → Window(Platform) → Input: 상태 저장
                                                 ├ Shortcuts      : 키 조합 → 동작
                                                 └ EditorCamera   : 씬 뷰에서만
```
- `Input`: `IsDown / IsPressed / IsReleased`, 마우스 위치 / 델타 / 휠. 창이 포커스를 잃으면 모든 키를 뗀 상태로 초기화한다
- 입력 분배: ImGui가 키보드를 잡고 있으면(텍스트 입력 중) 단축키와 카메라를 막는다. 마우스는 **씬 뷰 이미지가 hover 상태이거나 카메라 조작 중일 때만** 카메라 / 픽킹으로 보낸다. 조작이 시작된 뒤에는 마우스가 패널 밖으로 나가도 유지한다
- 에디터 카메라

| 조작 | 동작 |
|---|---|
| 우클릭 드래그 / + WASDQE | 둘러보기 / 비행 이동 (Shift: 빠르게) |
| Alt + 좌클릭 드래그 | 피벗 기준 궤도 회전 |
| 휠 클릭 드래그 | 평행 이동 |
| 휠 | 줌 |
| F | 선택한 오브젝트로 포커스 |

- 단축키(Ctrl+Z, Ctrl+X(Redo), Ctrl+D, Delete, F2, Ctrl+N)는 `Shortcuts` 한 곳에서 관리한다. 메뉴의 단축키 표시도 여기서 읽는다

완료 기준
- [ ] 카메라 조작이 모두 동작하고 프레임레이트와 상관없이 같은 속도로 움직인다
- [ ] Inspector에서 이름을 입력하는 중에 W / Delete를 눌러도 카메라가 움직이거나 오브젝트가 지워지지 않는다
- [ ] 우클릭 드래그 중 마우스가 패널 밖으로 나가도 회전이 유지된다
- [ ] Alt+Tab 후 돌아와도 키가 눌린 상태로 남지 않는다

## F6. 그래픽스 기술 (사용자 요청으로 추가)

핵심 기능(F1~F5)이 끝난 뒤에 렌더러에 얹는다. 기술마다 **켜고 끄며 차이를 볼 수 있어야** 한다.

- **Render Settings 패널(MVP)**: 기술별 켜기 / 끄기, 화면 표시 선택(최종 / 깊이 / 섀도우맵 / SSAO / 노멀), 통계(전체 / 컬링된 오브젝트 수, 드로우콜 수). Editor는 `IRenderer`의 공개 구조체(`RenderSettings`, `RenderStats`)로만 주고받고 DX12를 모른다
- **깊이맵**: 씬 깊이 버퍼를 셰이더에서 읽을 수 있게 만들고(typeless 포맷) 선형 깊이로 바꿔 보여 준다
- **절두체 컬링**: Core에 `Frustum`(평면 6개). 오브젝트의 월드 AABB가 절두체 밖이면 그리지 않는다
- **GPU 인스턴싱**: 같은 `MeshId` 오브젝트를 모아 `DrawIndexedInstanced` 한 번으로 그린다. 인스턴스 데이터(월드 행렬, 색)는 프레임별 StructuredBuffer
- **큐브맵 스카이박스**: 큐브맵 텍스처 6면을 배경으로 그린다. 깊이는 가장 먼 값으로 고정한다
- **섀도우맵**: 방향광 기준 직교 투영으로 깊이만 그리는 섀도우 패스 → 메인 패스에서 비교. PCF로 가장자리를 부드럽게, depth bias로 그림자 여드름을 막는다
- **SSAO**: 노멀 + 깊이 → 반구 샘플 커널 + 노이즈 → 블러 → ambient에 곱한다. 풀스크린 삼각형 패스로 그린다
- **MSAA**: 씬 컬러 타깃을 4x MSAA로 그리고 resolve 해서 Scene 패널에 보여 준다. 켜고 끌 수 있다
- **노멀맵**: 정점에 UV, 탄젠트를 추가하고 탄젠트 공간 노멀맵을 적용한다. 텍스처는 WIC로 PNG를 읽는다(외부 라이브러리 추가 없음)
- **PBR**: Cook-Torrance(GGX, Schlick Fresnel, Smith 기하 항). 머티리얼은 baseColor / metallic / roughness, Inspector에서 편집한다. 이미지 기반 조명(IBL)은 범위 밖

[설계] 패스(섀도우, SSAO, 스카이박스 등)는 `Renderer/src/`에 패스마다 클래스 하나로 둔다. `DX12Renderer`는 패스를 순서대로 부르는 조율만 한다.

완료 기준
- [ ] 기술마다 Render Settings에서 켜고 끌 수 있고, 끄면 그 기술이 없는 결과와 같다
- [ ] 깊이 / 섀도우맵 / SSAO / 노멀 화면 표시가 각각 올바르게 보인다
- [ ] 카메라를 돌리면 화면 밖 오브젝트가 컬링 수에 반영되고, 화면 안 오브젝트가 잘못 사라지지 않는다
- [ ] 같은 도형 100개를 만들어도 드로우콜은 도형 종류 수만큼이다
- [ ] 그림자에 여드름(acne)과 뜬 그림자(peter-panning)가 눈에 띄지 않는다
- [ ] Debug Layer 메시지 0개, 종료 시 누수 0개, Renderer 공개 헤더에 DX12 타입이 없다

---

## F7. 그래픽스 기술 2차 (M10 이후 사용자 요청으로 추가)

F6 위에 얹는다. F6처럼 기술마다 **켜고 끄며 차이를 볼 수 있어야** 한다.

- **렌더 구조 정리**: 후처리 패스가 붙기 전에 `RenderScene`을 "패스를 순서대로 부르는" 구조로 정리한다. 렌더 그래프(자동 순서 결정)는 만들지 않는다
- **HDR + 톤 매핑**: 씬을 float 텍스처에 그리고, 톤 매핑(ACES 근사, 노출 조절)으로 0 ~ 1에 맞춘다
- **감마 보정**: 조명 계산은 선형 공간에서 한다. 색 선택기와 알베도 텍스처의 색은 sRGB로 보고 선형으로 바꿔서 쓰고, 마지막에 sRGB로 내보낸다
- **IBL**: 스카이 큐브맵으로 확산광(irradiance) 큐브맵, 반사광(prefiltered) 큐브맵, BRDF LUT를 미리 계산해서 간접광으로 쓴다. 미리 계산은 컴퓨트 셰이더로 한다
- **FXAA**: 톤 매핑 뒤 화면에 풀스크린 패스로 적용한다
- **CSM(캐스케이드 섀도우맵)**: 카메라 절두체를 거리별로 나눠 단계마다 섀도우맵을 따로 만든다 (그림자 블록 문제)
- **알베도 텍스처**: 머티리얼에 기본 색 텍스처를 추가한다. 텍스처는 스크립트로 만든다
- **시차 매핑(Parallax)**: 높이 값(노멀맵의 알파 채널)으로 UV를 밀어 깊이감을 준다
- **알파 블렌딩**: 머티리얼에 Opacity를 추가한다. 불투명 → 반투명(뒤에서 앞으로 정렬) 순서로 그린다
- **GPU 컬링**: 컴퓨트 셰이더로 절두체 검사를 하고 `ExecuteIndirect`로 그린다. CPU 컬링과 바꿔 가며 비교할 수 있다

완료 기준
- [ ] 기술마다 Render Settings에서 켜고 끌 수 있고, 끄면 그 기술이 없는 결과와 같다
- [ ] 노출을 바꿔도 밝은 곳이 하얗게 잘리지 않고, 감마를 끄고 켜면 차이가 보인다
- [ ] IBL을 켜면 그림자 안과 금속 표면이 하늘 색 빛을 받는다
- [ ] 카메라 가까운 곳의 그림자 가장자리가 블록처럼 보이지 않는다
- [ ] 반투명 오브젝트 뒤의 물체가 비쳐 보이고, 여러 개가 겹쳐도 순서가 맞다
- [ ] GPU 컬링과 CPU 컬링의 그려지는 결과가 같다
- [ ] Debug Layer 메시지 0개, 종료 시 누수 0개, Renderer 공개 헤더에 DX12 타입이 없다

---

## F8. 조명 구조 (M16 이후 사용자 요청으로 추가)

빛이 여러 개일 때의 조명 계산 방식을 직접 만들어 보고, 같은 장면에서 비용을 비교한다.

- **다중 광원**: 점광원(Point), 스포트라이트(Spot)를 씬 오브젝트로 만들고 Inspector에서 편집한다(Undo 가능). 포워드 방식으로 픽셀마다 모든 빛을 계산한다. 점광원 / 스포트의 그림자는 범위 밖이다
- **디퍼드 렌더링**: G-Buffer(알베도, 노멀, 머티리얼, 깊이)에 먼저 그리고 라이팅 패스에서 조명한다. 반투명은 포워드로 덧그린다. 디퍼드에서는 MSAA를 쓰지 않는다
- **포워드+**: 컴퓨트 셰이더로 화면 타일마다 빛 목록을 만들고, 포워드 셰이더가 자기 타일의 빛만 계산한다
- **비교**: Render Settings의 Rendering Path(Forward / Deferred / Forward+)로 바꾸고, GPU 타임스탬프로 패스별 시간을 본다

완료 기준
- [ ] 점광원 / 스포트를 만들고 지우고 복제하고 편집할 수 있고 Undo / Redo가 된다. 씬 뷰에서 클릭으로 고를 수 있다
- [ ] 세 Rendering Path의 화면 결과가 같다 (디퍼드의 MSAA 차이는 제외)
- [ ] 빛이 많은 테스트 장면에서 세 방식의 GPU 시간을 Stats에서 비교할 수 있다
- [ ] Debug Layer 메시지 0개, 종료 시 누수 0개, Renderer 공개 헤더에 DX12 타입이 없다

---

## 로드맵

- 하루 4~5시간 기준 추정이다. 사용자가 **시작일**을 알려 주면 Progress 문서의 계획 날짜를 채운다(주말 포함 여부는 물어본다).
- 실제 날짜는 `date`로 확인한 값만 기록한다.

| ID | 마일스톤 | 작업 | 기능 | 계획 일수 |
|---|---|---|---|---|
| M0 | 골격 | CMake, 모듈 6개 타깃, `include/` 구조, external 추가, Log / Assert, include 검사 스크립트, docs/project 초기화. 허용되지 않은 include가 컴파일 에러로 막히는지 확인 | - | 1 |
| M1 | 창 + DX12 + UI 셸 | Platform(Window, Input 이벤트), DX12Renderer 초기화(Debug Layer, 스왑체인, 프레임 2개, 펜스, 디스크립터, DeferredRelease), ImGuiLayer, DockSpace, 빈 패널들, Console(**첫 MVP**) | F1 | 4 |
| M2 | 메시 + 씬 뷰 | Primitives, MeshLibrary, 셰이더 / PSO, 업로드, 오프스크린 타깃 → Scene 패널, 리사이즈, 임시 고정 카메라 | F2 | 4 |
| M3 | 씬 + 편집 UI | Scene / ObjectId / Transform / 지연 삭제, EventBus, Selection, Objects / Inspector(MVP), Create 메뉴. 편집은 직접 반영하고 `TODO(M6)`를 남긴다 | F1, F3 | 4 |
| M4 | 입력 + 카메라 | Input 상태, deltaTime, EditorCamera, Shortcuts, 입력 분배 | F5 | 2 |
| M5 | 픽킹 | Ray / AABB / 삼각형 교차, Scene::Raycast, ScreenPointToRay, 클릭 판정, 와이어프레임 하이라이트 | F4 | 3 |
| M6 | Undo + 정리 | Command / CommandHistory, `TODO(M6)` 교체, Duplicate, 구조 검증 시나리오(01_Architecture 8절), 경고 / 누수 0개, 문서 마무리 | F3, 전체 | 4 |
| M7 | 깊이 + 컬링 + 인스턴싱 | Render Settings 패널, 깊이맵 표시, Frustum 컬링, DrawList(MeshId별 묶기), 인스턴싱 | F6 | 3 |
| M8 | 스카이박스 + 섀도우맵 | 큐브맵 텍스처와 스카이박스 패스, 섀도우 패스, PCF, depth bias | F6 | 3 |
| M9 | SSAO + MSAA | 노멀 + 깊이 프리패스, SSAO / 블러 패스, 4x MSAA와 resolve | F6 | 3 |
| M10 | 노멀맵 + PBR | 정점 UV / 탄젠트, WIC 텍스처 로딩, 노멀맵, Cook-Torrance PBR, 머티리얼 편집 | F6 | 4 |
| M11 | 렌더 구조 + HDR / 감마 | `RenderScene` 패스 구조 정리, HDR 씬 타깃, 톤 매핑(노출), 감마 보정(sRGB 색 → 선형) | F7 | 4 |
| M12 | IBL | 컴퓨트 셰이더 기반, irradiance / prefiltered 큐브맵, BRDF LUT, 간접광 적용 | F7 | 4 |
| M13 | FXAA + CSM | FXAA 후처리 패스, 캐스케이드 섀도우맵 | F7 | 3 |
| M14 | 알베도 텍스처 + 시차 매핑 | 머티리얼 알베도 텍스처, 높이(노멀맵 알파), parallax | F7 | 3 |
| M15 | 알파 블렌딩 | Opacity, 반투명 패스, 뒤에서 앞으로 정렬 | F7 | 2 |
| M16 | GPU 컬링 | 컴퓨트 컬링, ExecuteIndirect, CPU / GPU 컬링 비교 | F7 | 3 |
| M17 | 다중 광원 | Scene `Light`, Create / Inspector / Undo, 빛 목록 버퍼, 빛 아이콘, 빛 픽킹 | F8 | 4 |
| M18 | 디퍼드 렌더링 | G-Buffer, 라이팅 패스, 반투명 포워드 덧그리기, Rendering Path, GPU 타임스탬프 | F8 | 4 |
| M19 | 포워드+ | 타일 깊이 범위, 컴퓨트 빛 컬링, 타일 빛 목록으로 포워드 조명 | F8 | 3 |
| M20 | 마무리 | 세 방식 비교 정리, 최종 리뷰, 문서 마무리 | F8, 전체 | 2 |
| | **합계** | | | **67** |

범위 밖(요청 시에만): 부모 / 자식 계층, 저장 / 불러오기, 기즈모, GPU 픽킹, 모델 임포트, 플레이 모드
