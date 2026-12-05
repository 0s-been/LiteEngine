# LiteEngine 구현 현황과 개발 일정

작성자: 오승빈
최종 수정일: <!-- date 명령으로 확인한 날짜 -->

## 목차
1. 기능별 구현 현황
2. 계획 대비 실제 일정
3. 일정이 달라진 이유 정리
4. 작업 일지

---

## 1. 기능별 구현 현황

| 기능 | 상태 | 완료 기준 달성 | 관련 마일스톤 | 비고 |
|---|---|---|---|---|
| F1. 툴 UI | 완료 | 5/5 | M1, M3, M6 | 완료 기준 5개는 M1에서 모두 통과했습니다. M3에서 Objects / Inspector와 Create 메뉴를 채웠고, M6에서 Edit 메뉴의 Undo / Redo / Duplicate와 Stats 패널을 넣었습니다. 관련 기록: #1, #2 |
| F2. 기본 메시 생성과 렌더링 | 완료 | 5/5 | M2, M5 | 마지막 기준(같은 도형 여러 개 = GPU 버퍼 1개)은 M3에서, 명세의 선택 하이라이트(와이어프레임)는 M5에서 끝냈습니다. |
| F3. 오브젝트 관리 | 완료 | 5/5 | M3, M6 | 권장 기준인 Command 단위 테스트는 `tests/CommandTests.cpp`로 했습니다. 지침 표의 DuplicateObjectCommand는 CreateObjectCommand로 합쳤고, SetActiveCommand를 더했습니다. |
| F4. 픽킹 | 완료 | 5/5 | M5 | |
| F5. 입력 처리 | 완료 | 4/4 | M4, M6 | M6에서 단축키 표에 Undo / Redo / Duplicate를 넣었습니다. Redo는 Ctrl+Y로 넣었다가 사용해 본 뒤 Ctrl+X로 바꿨습니다. F 포커스 거리는 M5에서 월드 AABB 크기로 바꿨습니다. |
| F6. 그래픽스 기술 | 완료 | 6/6 | M7 ~ M10 | M2가 끝난 뒤 요청으로 추가된 기능입니다. M7에서 Render Settings 패널(설정 저장 포함), 절두체 컬링, GPU 인스턴싱, 깊이맵 보기를, M8에서 스카이박스와 섀도우맵(PCF, depth bias, 빛 방향 조절)을, M9에서 SSAO와 MSAA를, M10에서 노멀맵과 PBR을 끝냈습니다. 마지막 두 기준("기술마다 켜고 끌 수 있다", "Debug Layer 0, 누수 0")은 M10 체크리스트에서 모든 기술을 하나씩 껐다 켜 보고, 디버그 실행 후 종료할 때 Live 객체 보고를 확인했습니다. |
| F7. 그래픽스 기술 2차 | 진행 중 | - | M11 ~ M16 | M10이 끝난 뒤 요청으로 추가된 기능입니다. M11에서 렌더 구조 정리, HDR + 톤 매핑(노출), 감마 보정을 끝냈습니다. 남은 것: IBL, FXAA, CSM, 알베도 텍스처, 시차 매핑, 알파 블렌딩, GPU 컬링 |

## 2. 계획 대비 실제 일정

<!-- 작성 지침:
- 계획 날짜는 사용자가 알려 준 시작일과 03_Features.md 로드맵의 계획 일수로 계산한다. 시작일을 모르면 비워 두고 사용자에게 묻는다.
- 실제 날짜는 date / git log로 확인한 값만 쓴다.
- 차이(일) = 실제 소요일 - 계획 일수. 빠르면 음수.
-->

시작일: <!-- 사용자에게 받은 날짜 -->

| 마일스톤 | 계획 일수 | 계획 시작 | 계획 종료 | 실제 시작 | 실제 종료 | 실제 소요 | 차이 |
|---|---|---|---|---|---|---|---|
| M0 골격 | 1 | | | | | | |
| M1 창 + DX12 + UI 셸 | 4 | | | | | | |
| M2 메시 + 씬 뷰 | 4 | | | | | | |
| M3 씬 + 편집 UI | 4 | | | | | | |
| M4 입력 + 카메라 | 2 | | | | | | |
| M5 픽킹 | 3 | | | | | | |
| M6 Undo + 정리 | 4 | | | | | | |
| M7 깊이 + 컬링 + 인스턴싱 | 3 | | | | | | |
| M8 스카이박스 + 섀도우맵 | 3 | | | | | | |
| M9 SSAO + MSAA | 3 | | | | | | |
| M10 노멀맵 + PBR | 4 | | | | | | |
| M11 렌더 구조 + HDR / 감마 | 4 | | | | | | |
| M12 IBL | 4 | | | | | | |
| M13 FXAA + CSM | 3 | | | | | | |
| M14 알베도 텍스처 + 시차 매핑 | 3 | | | | | | |
| M15 알파 블렌딩 | 2 | | | | | | |
| M16 GPU 컬링 | 3 | | | | | | |
| 합계 | 54 | | | | | | |

## 3. 일정이 달라진 이유 정리

<!-- 작성 지침:
- 차이가 1일 이상 난 마일스톤만 쓴다.
- "무엇 때문에, 며칠, 어떻게 해결했는지"를 2~4문장으로. DebugLog 번호 연결.
- 다음 계획을 세울 때 무엇을 다르게 할지도 한 문장 쓴다.
-->

## 4. 작업 일지

날짜는 적지 않기로 해서 마일스톤 단위로 적었습니다.

### M0 골격
- 한 일: 모듈 6개를 CMake static library 타깃으로 나눴습니다. Core에 Log와 LE_ASSERT를 만들었고, imgui docking 브랜치와 d3dx12를 external에 넣었습니다. include 규칙 검사 스크립트(tools/check_includes.py)도 만들었습니다. 금지된 include를 일부러 넣어 보고 컴파일 에러나 스크립트 위반으로 막히는지 확인했습니다.
- 막힌 일: 지침은 Visual Studio 2022 기준이었는데 PC에는 VS 2026만 있어서 생성기를 바꿨습니다. Python이 없어서 새로 설치했습니다. imgui를 컴파일할 때 C4819 경고가 나서 imgui 타깃에도 /utf-8을 줬습니다.
- 다음에 할 일: 창, DX12 초기화, ImGui 셸 (M1)

### M1 창 + DX12 + UI 셸
- 한 일: Platform(Window, Input), DX12Renderer(Debug Layer, 스왑체인, 프레임 2개, 펜스, 디스크립터 할당기, DeferredRelease), ImGuiLayer, 도킹 레이아웃과 메인 메뉴를 만들었습니다. Console 패널을 첫 MVP로 만들었습니다. F1 완료 기준 5개를 직접 실행해서 모두 확인했습니다.
- 막힌 일: 최신 d3dx12가 Windows SDK와 맞지 않아 컴파일 에러가 100개 넘게 났습니다(#1). windows.h의 IsMinimized 매크로 때문에 Window 함수 이름을 바꿨습니다(#2).
- 다음에 할 일: 기본 도형, MeshLibrary, 셰이더 / PSO, 씬 뷰 오프스크린 타깃 (M2)

### M2 메시 + 씬 뷰
- 한 일: M1 리뷰에서 400줄을 넘었다고 적은 DX12Renderer.cpp를 디바이스, 스왑체인, 커맨드로 먼저 나눴습니다. Core에 Math(Vec3, Mat4), 기본 도형 표(Primitives)를, Scene에 MeshLibrary를 만들었습니다. 씬 뷰 오프스크린 텍스처를 Scene 패널에 띄우고, 셰이더 / PSO / 메시 GPU 버퍼로 큐브, 구, 평면을 그렸습니다. F2 완료 기준 중 4개를 확인했습니다.
- 막힌 일: 구의 인덱스 순서를 처음 생각한 대로 하면 삼각형 960개가 전부 뒤집힌다는 걸 코드에 넣기 전에 계산으로 확인해서 순서를 바꿨습니다. 실제로 화면에서 문제가 난 적은 없어서 디버깅 기록에는 넣지 않았습니다.
- 다음에 할 일: Scene / ObjectId / Transform, Objects / Inspector 패널, Create 메뉴 (M3)

### M3 씬 + 편집 UI
- 한 일: Core에 Quat, ObjectId, EventBus를 만들고, Scene 모듈에 Scene / Transform / SceneObject를 만들었습니다. Editor에는 Selection, ObjectActions, Objects / Inspector 패널(MVP), Create / Edit / File 메뉴를 넣었습니다. 렌더러는 고정 도형 3개 대신 씬의 오브젝트를 그리게 바꿨습니다.
- 막힌 일: ObjectId를 Scene에 두려고 했는데 Core의 EventBus가 이벤트에 ID를 실어야 해서 Core로 옮겼습니다. Scene의 조회 함수를 GetObject로 지으려다가 windows.h(wingdi.h)에 같은 이름의 매크로가 있다는 걸 알고 처음부터 FindObject로 지었습니다. (M1의 IsMinimized 일 때문에 미리 확인했습니다)
- 다음에 할 일: Input 상태, deltaTime, EditorCamera, Shortcuts, 입력 분배 (M4)

### M4 입력 + 카메라
- 한 일: Input에 프레임 단위 눌림 / 뗌, 마우스 이동량, 휠을 추가하고 Timer로 deltaTime을 쟀습니다. EditorCamera(둘러보기, 비행, 궤도, 평행 이동, 줌, 포커스)와 Shortcuts(단축키 표)를 만들고, 메뉴의 단축키 글자도 같은 표에서 읽게 했습니다. 글자 입력 중에는 키보드를, 씬 뷰 밖에서는 카메라 드래그 시작을 막았습니다. F5 완료 기준 4개를 모두 확인했습니다.
- 막힌 일: F2 이름 바꾸기는 Objects 패널 안의 일이라 Shortcuts가 직접 할 수 없었습니다. 이벤트로 보내면 "명령을 이벤트로 보내지 않는다" 규칙에 걸려서, Shortcuts가 눌렸다는 표시만 남기고 패널이 다음 프레임에 가져가게 했습니다.
- 다음에 할 일: Ray / AABB / 삼각형 교차, Scene::Raycast, 클릭 판정, 선택 하이라이트 (M5)

### M5 픽킹
- 한 일: Core에 Ray, AABB, 레이-AABB(slab), 레이-삼각형(Möller–Trumbore) 교차를 만들고 Scene::Raycast를 만들었습니다. 씬 뷰 클릭을 레이로 바꿔서 선택하고, 선택된 오브젝트를 와이어프레임으로 한 번 더 그려서 표시했습니다. F4 완료 기준 5개를 모두 확인했습니다.
- 막힌 일: 교차 공식은 C++에 넣기 전에 Python으로 무작위 검증을 먼저 했습니다. 특히 "레이를 로컬 공간으로 바꿀 때 방향을 정규화하지 않으면 t가 월드와 같다"는 것을 1000개로 확인하고 나서 썼습니다. 하이라이트 PSO로 바꿀 때 루트 시그니처를 다시 지정하면 루트 CBV가 지워진다는 점을 미리 알고 있어서 상수를 다시 넣었습니다.
- 다음에 할 일: Command / CommandHistory, Duplicate, 구조 검증 시나리오 (M6)

### M6 Undo + 정리
- 한 일: ICommand와 CommandHistory를 만들고, 생성 / 삭제 / 이름 / 트랜스폼 / 색 / 활성 Command를 넣었습니다. Scene에 같은 ID로 되살리는 RestoreObject를 만들고, ObjectActions 안을 Command 실행으로 바꿨습니다. Inspector는 편집 시작 / 끝을 받아서 드래그 한 번이 Undo 한 번이 되게 했습니다. Duplicate와 Ctrl+Z / Ctrl+X / Ctrl+D를 넣었습니다. 구조 검증 시나리오 3개(실린더, Stats 패널, Core + Scene 콘솔 테스트)를 실제로 해 보고 결과를 리뷰 문서 4.3절에 적었습니다. 테스트 실행 파일은 SceneTests(확인 34개)와 CommandTests(확인 32개)이고 모두 통과했습니다. Debug / Release 둘 다 경고 0개로 빌드했고, 종료할 때 D3D12 누수 보고가 없는 것을 확인했습니다.
- 막힌 일: 처음에는 색 고르기 팝업을 껐습니다. 팝업 안에서는 위젯을 "놓았다"는 신호를 받을 수 없다고 생각했기 때문입니다. 팝업을 다시 켜 달라는 요청을 받고 ImGui 소스(`ColorEdit4` 끝부분)를 읽어 보니, 팝업 안에서도 `IsItemActive`는 맞게 나오고 `IsItemDeactivated`만 오지 않았습니다. 그래서 색 위젯만 "지난 프레임에 잡고 있었는지"를 직접 비교하는 방식으로 팝업을 되살렸습니다. Active 체크를 바꿨을 때 Objects 목록의 흐린 글씨가 갱신되지 않는 것도 이번에 발견해서, Scene::SetObjectActive가 ObjectChanged를 보내게 고쳤습니다.
- 다음에 할 일: Render Settings 패널, 깊이맵 보기, 절두체 컬링, GPU 인스턴싱 (M7)

### M7 깊이 + 컬링 + 인스턴싱
- 한 일: 먼저 M6 리뷰에 적은 두 가지를 정리했습니다. 씬 뷰 포맷 상수를 한 곳으로 옮기고, "그릴지 거르기" 조건을 함수 하나로 모았습니다. 그다음 Render Settings 패널을 만들었습니다. 이 패널에서 Debug View, 컬링과 인스턴싱 켜기 / 끄기, 카메라 Far 거리를 바꾸고 통계를 볼 수 있습니다. 설정은 `render_settings.ini`에 저장해서 다시 켜도 남아 있습니다. Core에 Frustum을 만들고 SceneTests에 컬링 테스트 9개를 넣었습니다. 같은 MeshId끼리 묶어서 DrawIndexedInstanced 한 번으로 그리는 인스턴싱을 넣었고, 깊이 텍스처를 셰이더에서 읽어 선형 깊이로 보여 주는 DepthViewPass도 만들었습니다. 확인용으로 Create > Test Grid(오브젝트 100개)도 넣었습니다. 기본 카메라 위치에서 Test Grid를 만들고 Render Settings 통계를 읽어 보니, 오브젝트 103개 중 67개를 그리고 36개를 컬링했습니다. 드로우콜은 3개(큐브, 구, 평면 묶음)였습니다.
- 막힌 일: 계획에서는 인스턴스 데이터용 InstanceBuffer 클래스를 새로 만들려고 했습니다. 그런데 인스턴스 하나의 데이터가 기존 오브젝트 상수와 모양이 같아서, 이미 있는 프레임 업로드 버퍼에 배열로 올리면 됐습니다. 그래서 클래스를 만들지 않았습니다. 깊이 텍스처는 처음에 `DENY_SHADER_RESOURCE`로 만들어 둔 상태였습니다. 셰이더에서 읽으려면 TYPELESS 포맷으로 바꾸고 DSV와 SRV에 포맷을 따로 줘야 한다는 걸 이번에 알았습니다. 기능 확인 뒤에 "절두체 길이도 조절하고 싶다"는 요청이 있어서 카메라 Far 슬라이더를 추가했습니다.
- 다음에 할 일: 큐브맵 스카이박스, 섀도우맵 (M8)

### M8 스카이박스 + 섀도우맵
- 한 일: M7 리뷰에 적은 대로 먼저 `DX12Renderer.cpp`의 그리기 도우미 함수들을 `SceneDrawing`으로 옮겼습니다. 그래서 605줄이던 파일이 425줄이 됐습니다. Core에는 직교 투영 행렬을 추가하고 테스트 4개를 넣었습니다. 스카이박스는 하늘 이미지 파일이 없어서, 큐브맵 6면을 코드로 만들었습니다(위는 파란 하늘, 수평선은 밝게, 아래는 땅색). 섀도우맵은 빛 시점에서 깊이만 그리는 패스를 만들고, 메인 셰이더에서 그 깊이와 비교해서 그림자를 넣었습니다. 깊이만 그리는 PSO는 `ScenePipeline`에 두 개(일반, 인스턴싱)를 추가했습니다. Render Settings에는 Skybox, Light(Yaw / Pitch), Shadows(켜기, PCF 3x3, Depth Bias) 항목과 Debug View > Shadow Map을 넣었습니다. Depth Bias를 0으로 내리면 바닥 전체에 줄무늬(acne)가 생기고, 기본값 0.002에서는 사라지는 것을 화면으로 확인했습니다.
- 막힌 일: 그림자 비교 함수에서 if 안에서 바로 return했더니, HLSL 컴파일러가 "초기화되지 않았을 수 있는 변수" 경고(X4000)를 냈습니다. 셰이더 경고는 실행할 때 로그에만 나와서 빌드 경고 0에 잡히지 않았고, 로그를 보다가 알았습니다. 결과를 변수 하나에 모아서 마지막에 한 번만 return하게 바꿨습니다. 그리고 메인 패스에서 PSO를 바꿀 때마다 루트 시그니처를 다시 지정하면서 섀도우맵 바인딩이 지워지는 문제가 있었습니다. 그래서 프레임 상수와 섀도우맵을 `ScenePassBindings`로 묶어 `Bind` 안에서 같이 넣게 했습니다.
- 다음에 할 일: SSAO, MSAA (M9)

### M9 SSAO + MSAA
- 한 일: M8 리뷰에 적은 대로 먼저 `RenderScene`에서 프레임 상수 만들기와 디버그 화면 그리기를 함수로 뺐습니다. MSAA를 켜면 씬 깊이가 멀티샘플 텍스처가 돼서 셰이더가 바로 읽을 수 없습니다. 그래서 깊이를 읽는 쪽(깊이 화면, SSAO)은 항상 1x로 그리는 노멀 + 깊이 프리패스를 읽게 했습니다. 씬 뷰 크기를 따라가는 텍스처가 네 장(노멀, 프리패스 깊이, AO, 블러 AO) 생겨서 `RenderTexture` 클래스를 만들었습니다. 깊이만 보여 주던 `DepthViewPass`는 보여 줄 화면이 네 가지가 되어서 `DebugViewPass`로 이름을 바꿨습니다. MSAA는 4x 컬러 / 깊이 텍스처에 그리고 1x로 resolve 합니다. PSO는 1x와 4x를 처음에 다 만들어 둬서, 끄고 켤 때 다시 만들지 않습니다. SSAO는 반구 커널 16개와 4x4 노이즈로 AO를 구하고, 4x4 평균 블러를 한 뒤 ambient에만 곱합니다. Render Settings에는 MSAA, SSAO(Radius, Intensity), Debug View > Normal / SSAO를 넣었습니다.
- 막힌 일: SSAO 화면에서 아무것도 없는 바닥의 먼 쪽이 회색 띠처럼 어둡게 나왔습니다. 비스듬히 멀리 보이는 바닥은 픽셀 하나가 덮는 깊이 폭이 비교 bias(0.02)보다 커서, 바닥이 자기 자신에게 가려진다고 계산된 것으로 봤습니다. bias를 거리에 비례하게 늘렸더니 띠가 사라졌습니다. 그리고 SSAO 셰이더에서 int 나머지 연산 때문에 FXC 경고(X3556)가 나와서 uint로 바꿨습니다. M8에서 셰이더 경고를 늦게 발견한 일이 있어서, 이번에는 실행할 때마다 로그의 Warn을 확인했습니다.
- 다음에 할 일: 노멀맵, PBR (M10)

### M10 노멀맵 + PBR
- 한 일: 먼저 정점에 UV와 tangent를 넣고 도형 4개가 그 값을 만들게 했습니다. tangent 방향이 틀리면 노멀맵이 뒤집혀 보이는데 화면으로는 찾기 어려울 것 같아서, "cross(노멀, tangent)가 v가 커지는 방향과 같은지"를 SceneTests로 먼저 확인했습니다. 그다음 색 하나였던 `color`를 `Material`(색, metallic, roughness, 노멀맵)로 바꾸고 `SetColorCommand`를 `SetMaterialCommand`로 바꿨습니다. 노멀맵은 Scene에서는 번호와 이름만 알고, 파일은 Renderer의 `TextureCache`가 정합니다. PBR은 Cook-Torrance(GGX, Smith, Schlick)로 했고, 빛 세기를 맞춰서 비금속은 PBR을 꺼도(Lambert) 밝기가 비슷하게 했습니다. 노멀맵 이미지는 프로젝트에 없어서 Python 스크립트로 높이 함수에서 만들었고, PNG는 WIC로 읽습니다. 인스턴싱 묶음은 드로우콜 하나에 텍스처를 하나만 묶을 수 있어서 (메시, 노멀맵)별로 나눴습니다. 확인용으로 Create > Material Test (5x5) 메뉴를 넣었습니다.
- 막힌 일: PBR 셰이더를 넣자마자 Debug 빌드가 시작하자마자 꺼졌습니다. 입력 레이아웃 배열은 4개로 늘렸는데 개수(`NumElements`)를 2로 적어 둔 걸 안 고쳤던 것이 원인이었습니다(DebugLog #3). 그리고 체크리스트를 확인하면서 구의 명암 경계에 그림자 acne가 조금 남아 있다는 말을 들었습니다. Depth Bias를 올리면 그림자가 떨어져서, 비교 위치를 노멀 쪽으로 미는 normal offset을 넣었습니다(DebugLog #4).
- 다음에 할 일: F6까지 모든 기능을 끝냈습니다. 문서 정리와 리뷰가 남았습니다. (이후 그래픽스 기술을 더 넣기로 해서 F7, M11~M16이 생겼습니다)

### M11 렌더 구조 + HDR / 감마
- 한 일: M10 리뷰에 적은 대로 먼저 `RenderScene`을 정리했습니다. 152줄이던 함수를 `PrepareFrame`, `RenderShadowPass`, `RenderPrepass`, `RenderMainPass`, `RenderPostProcess` 다섯 단계로 나눴고, 지금 `RenderScene`은 이 함수들을 순서대로 부르기만 합니다(36줄). 단계끼리 넘기는 값(행렬, 그릴 목록, 프레임 상수 주소)은 `FrameContext` 구조체에 모아서 `PushFrameConstants`의 인자 8개도 하나로 줄었습니다. 이 단계에서는 화면이 바뀌면 안 돼서, 정리 전후 화면을 캡처해 비교했습니다. 그다음 씬 컬러를 float 텍스처(R16G16B16A16_FLOAT)로 바꾸고, Scene 패널이 보여 주는 8비트 표시용 텍스처를 따로 만들었습니다. 그 사이에 `ToneMapPass`를 넣었는데, 처음에는 값을 그대로 복사만 하게 해서 화면이 같은지 먼저 확인했습니다. 그 뒤 노출과 ACES 톤 매핑, 마지막으로 감마 보정(색을 선형으로 바꿔 계산하고 마지막에 sRGB로 되돌리기)을 넣었습니다. 머티리얼 색은 계속 "보이는 색"으로 저장하고 셰이더에서만 바꿔서, Scene과 Undo 쪽은 고치지 않았습니다. Render Settings에 Image 구역(Tone Mapping, Gamma Correction, Exposure)을 만들었습니다.
- 막힌 일: 코드에서는 크게 막힌 곳이 없었습니다. 감마와 톤 매핑을 둘 다 끄면 M10 화면과 같아야 한다는 기준을 정해 두고 캡처로 비교했는데, 같게 나왔습니다. 하늘을 껐을 때 보이는 배경색은 지우기 색이 선형 값이 되면서, 감마를 끄면 거의 검게 보입니다. 비교용 모드라서 그대로 두었습니다.
- 다음에 할 일: IBL (M12)
