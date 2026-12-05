# LiteEngine 디버깅 기록

작성자: 오승빈
최종 수정일: <!-- date 명령으로 확인한 날짜 -->

## 목차
1. 기록 목록
2. 디버깅 기록
3. 자주 쓴 디버깅 방법

---

<!-- 작성 지침 (전체):
- 실제로 겪은 문제만 기록한다. 지어내지 않는다.
- 에러 메시지는 Debug Layer / 컴파일러 출력 그대로 복사한다.
- 틀린 가설도 지우지 않는다.
- 기록 기준과 분류 태그는 docs/guide/04_DocRules.md 참고.
-->

## 1. 기록 목록

| 번호 | 제목 | 분류 | 날짜 | 마일스톤 | 소요 시간 |
|---|---|---|---|---|---|
| #1 | d3dx12를 include 하자 컴파일 에러가 100개 넘게 남 | [빌드] | | M1 | 측정 안 함 |
| #2 | IsMinimized를 정의했는데 IsIconic이 없다는 에러가 남 | [빌드] | | M1 | 측정 안 함 |

## 2. 디버깅 기록

<!-- 아래 틀을 복사해서 기록 하나씩 추가한다.

### #번호. 제목 (증상을 한 줄로)

- 분류: [태그]
- 날짜: YYYY-MM-DD
- 마일스톤: M?
- 소요 시간: 약 ?시간

#### 증상
어떤 화면 / 메시지가 나왔는지. 에러 메시지는 코드 블록으로 그대로.

#### 재현 방법
1. ...
2. ...

#### 분석 과정
처음 의심한 것 → 확인 방법 → 결과(틀렸다면 왜 틀렸는지)
두 번째 의심한 것 → ...

#### 원인
진짜 원인. 확실하지 않으면 "추정"이라고 쓴다.

#### 해결
고치기 전:
```cpp
```
고친 후:
```cpp
```
왜 이렇게 고쳤는지 한두 문장.

#### 확인 방법
어떻게 다시 확인했는지 (재현 절차 반복, Debug Layer 메시지 0개 등).

#### 배운 점
다음에 같은 문제를 빨리 찾으려면 무엇을 먼저 볼지. 구체적으로.
-->

### #1. d3dx12를 include 하자 컴파일 에러가 100개 넘게 남

- 분류: [빌드]
- 날짜:
- 마일스톤: M1
- 소요 시간: 측정 안 함

#### 증상
DX12Renderer.cpp에서 리소스 상태 전환에 쓰려고 `d3dx12.h`를 처음 include 했더니, 우리 코드가 아니라 d3dx12 헤더 안에서 에러가 쏟아졌습니다.
```
d3dx12_core.h(1574,16): error C2737: 'bRecomputeAlignment': const 개체를 초기화해야 합니다
d3dx12_core.h(1575,56): error C2065: 'D3D12_RESOURCE_FLAG_USE_TIGHT_ALIGNMENT': 선언되지 않은 식별자입니다.
d3dx12_core.h(1637,40): error C2504: 'D3D12_RESOURCE_DESC2': 기본 클래스를 정의하지 않았습니다.
...
d3dx12_core.h(1825,48): error C1003: 오류 수가 100개를 초과했습니다. 컴파일을 중지합니다.
```

#### 재현 방법
1. external/d3dx12에 DirectX-Headers v1.721.2의 d3dx12 헤더를 넣는다
2. Renderer/src의 cpp에서 `#include <d3dx12.h>`를 하고 빌드한다

#### 분석 과정
에러에 나온 이름(`D3D12_RESOURCE_DESC2`, `D3D12_RESOURCE_FLAG_USE_TIGHT_ALIGNMENT`)이 전부 d3d12.h에 있어야 하는 타입이었습니다. 그래서 d3dx12가 기대하는 d3d12.h와 실제로 include 된 d3d12.h가 다르다고 의심했습니다.

d3dx12_core.h는 `#include "d3d12.h"`를 하는데, 우리 프로젝트에는 DirectX-Headers의 d3d12.h를 넣지 않았기 때문에 Windows SDK(10.0.26100)의 d3d12.h가 잡힙니다. M0에서 d3dx12를 받을 때 "제일 최신 안정 버전"을 골랐는데, 그게 SDK보다 훨씬 새로운 버전이었습니다. 그때는 아무 cpp에서도 include 하지 않아서 문제가 드러나지 않았습니다.

#### 원인
d3dx12(v1.721.2)가 Windows SDK 10.0.26100의 d3d12.h에 아직 없는 타입을 사용했습니다. d3dx12는 같이 배포되는 d3d12.h와 짝을 맞춰 써야 하는 헤더였습니다.

#### 해결
DirectX-Headers 전체(d3d12.h 포함)를 가져오는 방법도 있었지만, 그러면 SDK의 dxgi 헤더와 섞여서 더 헷갈릴 것 같았습니다. 그래서 SDK에 맞는 예전 버전의 d3dx12만 가져왔습니다.

고치기 전 (external/CMakeLists.txt 주석):
```cmake
#   d3dx12  : DirectX-Headers v1.721.2 의 include/directx/d3dx12*.h
```
고친 후:
```cmake
#   d3dx12  : DirectX-Headers v1.614.1 의 include/directx/d3dx12*.h
#             [주의] 최신(v1.721)은 Windows SDK 10.0.26100의 d3d12.h에 없는 타입을 써서 컴파일되지 않는다.
```
v1.614를 고른 이유는 SDK 26100이 나온 시기의 버전이라서입니다. 정확히 짝이 맞는 버전인지는 확인하지 못했고(추정), 빌드가 되는 것으로 확인했습니다.

#### 확인 방법
같은 코드로 다시 빌드해서 경고 0, 에러 0을 확인했습니다. 실행해서 리소스 전환(`CD3DX12_RESOURCE_BARRIER::Transition`)을 써도 Debug Layer 메시지가 없었습니다.

#### 배운 점
헤더만 있는 외부 라이브러리는 받아 두기만 하면 문제가 안 보이고, 처음 include 하는 순간에 터집니다. 외부 라이브러리를 추가하면 그 자리에서 아무 cpp에서나 한 번 include 해서 빌드해 봐야 한다는 걸 알게 되었습니다. 그리고 외부 헤더 안에서 "선언되지 않은 식별자" 에러가 무더기로 나오면, 내 코드보다 버전 짝부터 의심하는 게 빠릅니다.

### #2. IsMinimized를 정의했는데 IsIconic이 없다는 에러가 남

- 분류: [빌드]
- 날짜:
- 마일스톤: M1
- 소요 시간: 측정 안 함

#### 증상
Window 클래스에 `bool IsMinimized() const`를 만들고 빌드했더니, 쓴 적도 없는 `IsIconic`이라는 이름으로 에러가 났습니다.
```
Window.cpp(196,18): error C2039: 'IsIconic': 'le::platform::Window'의 멤버가 아닙니다.
Window.cpp(196,18): error C2270: 'IsIconic': 비멤버 함수에 한정자를 사용할 수 없습니다.
Window.cpp(196,18): warning C4003: 함수 같은 매크로 호출 'IsMinimized'에 대해 인수가 부족합니다.
```

#### 재현 방법
1. Window.h에 `bool IsMinimized() const;`를 선언한다
2. Window.cpp에서 `<windows.h>`, `<windowsx.h>`를 include 한 뒤 `bool Window::IsMinimized() const { ... }`를 정의하고 빌드한다

#### 분석 과정
C4003 경고에 "매크로 호출 'IsMinimized'"라고 나와서 IsMinimized가 매크로라는 건 바로 알았습니다. 처음에는 windows.h에 있는 매크로라고 생각했고, App에서도 windows.h를 include 하니까 같은 문제가 날 거라고 보고 함수 이름을 `IsWindowMinimized`로 바꿨습니다.

나중에 문서를 쓰면서 SDK 헤더를 검색해 보니 이 생각은 틀렸습니다. 매크로는 windows.h가 아니라 windowsx.h에 있었습니다. windowsx.h는 마우스 좌표용 `GET_X_LPARAM` 때문에 Window.cpp에서만 include 했기 때문에, App에서는 문제가 나지 않았을 겁니다.

재미있었던 점은 Window.h의 선언은 멀쩡했다는 것입니다. include 순서 규칙(짝 헤더를 맨 먼저)대로 Window.h를 windowsx.h보다 먼저 include 해서 선언은 매크로가 생기기 전에 읽혔습니다. 그런데 cpp의 정의는 매크로가 생긴 뒤라 `IsIconic`으로 바뀌어서, 선언과 정의의 이름이 달라졌습니다.

#### 원인
windowsx.h에 `#define IsMinimized(hwnd) IsIconic(hwnd)` 매크로가 있습니다. 매크로는 네임스페이스나 클래스를 가리지 않고 이름을 바꿔 버립니다.

#### 해결
고치기 전:
```cpp
bool IsMinimized() const;
```
고친 후:
```cpp
bool IsWindowMinimized() const; // [주의] IsMinimized는 windowsx.h의 매크로(IsIconic)와 이름이 겹쳐서 쓰지 않는다
```
`#undef IsMinimized`로 매크로를 지우는 방법도 있었지만, 나중에 다른 파일에서 또 걸릴 수 있어서 이름을 피하는 쪽을 골랐습니다.

#### 확인 방법
다시 빌드해서 경고 0, 에러 0을 확인했습니다. 창을 최소화했다가 복원하는 것도 직접 확인했습니다.

#### 배운 점
에러 메시지에 내가 쓴 적 없는 이름이 나오면 먼저 매크로를 의심합니다. 그리고 어느 헤더에 있는 매크로인지는 짐작하지 말고 SDK 폴더에서 `#define 이름`으로 검색해서 확인해야 합니다. 이번에는 짐작이 틀렸습니다. windows.h 같은 헤더를 정해진 폴더에서만 include 하게 한 규칙이 이런 매크로가 퍼지는 범위도 줄여 준다는 걸 알게 되었습니다.

## 3. 자주 쓴 디버깅 방법

컴파일 에러를 볼 때는 출력 창 맨 위의 첫 에러부터 봤습니다. 에러가 100개 넘게 나와도 원인은 첫 몇 줄에 있었습니다(#1).

헤더 검색으로 확인하기: 에러에 나온 이름이 어디에 정의되어 있는지 Windows SDK 폴더에서 직접 검색했습니다. 짐작으로 결론을 냈다가 틀린 적이 있어서(#2), 이제는 꼭 검색해서 확인합니다.
