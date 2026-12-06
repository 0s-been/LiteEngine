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
| #3 | 셰이더에서 UV를 읽기 시작하자 Debug 빌드가 시작하자마자 꺼짐 | [렌더링] | | M10 | 측정 안 함 |
| #4 | 구의 명암 경계에 그림자 점박이(acne)가 남고, bias를 올리면 그림자가 떨어짐 | [렌더링] | | M10 | 측정 안 함 |
| #5 | 포워드+ 셰이더를 넣자 Debug 실행이 셰이더 컴파일 에러로 시작하지 못함 | [렌더링] | | M19 | 측정 안 함 |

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

### #3. 셰이더에서 UV를 읽기 시작하자 Debug 빌드가 시작하자마자 꺼짐

- 분류: [렌더링]
- 날짜:
- 마일스톤: M10
- 소요 시간: 측정 안 함

#### 증상
PBR 셰이더를 넣고 Debug 빌드를 실행하면 창이 뜨기 전에 프로그램이 꺼졌습니다. 빌드 경고와 에러는 0이었습니다. 로그는 여기까지만 나왔습니다.
```
[Info ] D3D12 Debug Layer 켜짐
```
Release 빌드(Debug Layer 없음)는 멀쩡히 실행됐습니다.

#### 재현 방법
1. 입력 레이아웃 배열에 TEXCOORD, TANGENT를 추가하고 `NumElements`는 2로 둔다.
2. Mesh.hlsl의 정점 셰이더가 `TEXCOORD`, `TANGENT`를 입력으로 받게 한다.
3. Debug 빌드로 실행한다.

#### 분석 과정
처음에는 빌드 결과물이 꼬였다고 생각했습니다. 사실 정점에 UV를 넣은 직후에도 한 번 실행하자마자 꺼진 적이 있었는데, 그때는 로그가 한 줄도 나오지 않았고 처음부터 다시 빌드하니 재현되지 않았습니다. 이 일의 원인은 끝내 확인하지 못했습니다. 그래서 이번에도 헤더의 구조체 크기를 바꾼 뒤라 오래된 .obj가 남은 줄 알았습니다. 그런데 헤더보다 오래된 .obj를 찾아보니 하나도 없었습니다.

두 번째로 Windows 이벤트 로그를 봤습니다. 예외 코드가 `0x0000087A`였는데, 이건 D3D12 Debug Layer가 에러 메시지에서 멈추게 해 둔 설정(`SetBreakOnSeverity`) 때문에 나는 예외였습니다. 디버거 없이 실행하면 멈추는 대신 꺼지고, 에러 메시지는 매 프레임 끝에 로그로 옮기기 때문에 로그에 남기 전에 꺼진 것이었습니다.

그래서 멈춤 설정을 잠깐 끄고 실행해서 메시지를 봤습니다.
```
[Error] PSO 생성 실패 (hr = 0x80070057)
[Error] [D3D12] ID3D12Device::CreateInputLayout: The provided input signature expects to read an element with SemanticName/Index: 'TEXCOORD'/0, but the declaration doesn't provide a matching name.
```

#### 원인
`ScenePipeline::CreatePipelineState`에서 입력 레이아웃 배열은 4개로 늘렸는데, `desc.InputLayout.NumElements = 2;`는 그대로였습니다. 정점에 UV를 넣은 단계에서는 셰이더가 UV를 읽지 않아서 문제가 드러나지 않았고, 셰이더가 읽기 시작한 PBR 단계에서 PSO 생성이 실패했습니다.

#### 해결
고치기 전:
```cpp
desc.InputLayout.NumElements = 2;
```
고친 후:
```cpp
desc.InputLayout.NumElements = static_cast<UINT>(sizeof(inputLayout) / sizeof(inputLayout[0]));
```
배열 크기로 구하면 레이아웃을 늘릴 때 개수를 같이 고칠 필요가 없습니다.

#### 확인 방법
멈춤 설정을 원래대로 돌리고 Debug 빌드로 실행해서, 창이 뜨고 로그에 Error가 없는 것을 확인했습니다.

#### 배운 점
Debug 빌드만 바로 꺼지고 로그가 Debug Layer 직후에서 끊기면, 먼저 D3D12 에러에서 멈춘 것인지 의심합니다. 이벤트 로그의 예외 코드(0x87A)로 바로 알 수 있었습니다. 그리고 배열과 개수를 따로 적는 코드는 나중에 한쪽만 고치게 되기 쉬워서, 개수는 배열에서 구하는 게 좋습니다.

### #4. 구의 명암 경계에 그림자 점박이(acne)가 남고, bias를 올리면 그림자가 떨어짐

- 분류: [렌더링]
- 날짜:
- 마일스톤: M10
- 소요 시간: 측정 안 함

#### 증상
기본 Depth Bias(0.002)에서 구의 어두워지는 경계 근처에 작은 점들이 보였습니다. Depth Bias 슬라이더를 올리면 점은 줄지만, 그림자가 물체 밑에서 떨어져 보여서 어색했습니다(peter-panning).

#### 재현 방법
1. 기본 씬을 연다 (빛 Yaw 34, Pitch 54).
2. 구의 오른쪽 아래, 빛이 비스듬히 닿는 부분을 확대해서 본다.

#### 분석 과정
처음 받은 의견은 "acne가 조금 있고, 슬라이더를 올리면 그림자가 떨어진다"였습니다. 화면을 확대해 보니 점은 구 전체가 아니라 빛이 비스듬히 닿는 쪽에만 있었습니다. 섀도우맵 텍셀 하나는 빛에서 보면 같은 크기지만, 비스듬한 면 위에서는 깊이 차이가 큰 넓은 영역을 덮습니다. 그래서 정면 면에 맞춘 bias로는 비스듬한 면이 모자라고, 비스듬한 면에 맞추면 정면 면에서 너무 커져서 그림자가 떨어진다고 판단했습니다. 값 하나로는 둘 다 맞출 수 없는 문제였습니다.

#### 원인
그림자 비교에 고정 depth bias 하나만 썼기 때문입니다. 면이 빛과 이루는 각도를 생각하지 않았습니다.

#### 해결
비교하기 전에 위치를 면 노멀 쪽으로 밀어서 비교하게 했습니다(normal offset). 미는 거리는 섀도우맵 텍셀 1.5개의 월드 크기에 `(1 - N·L)`을 곱해서, 빛을 정면으로 받는 면은 거의 밀지 않고 비스듬한 면일수록 많이 밉니다.
```hlsl
float NdotL = saturate(dot(geometryNormal, -lightDirection));
float3 offsetPosition = worldPosition + geometryNormal * (shadowNormalOffset * (1.0f - NdotL));
```
노멀맵을 적용한 노멀로 밀면 무늬 때문에 그림자가 흔들릴 것 같아서, 노멀맵 적용 전 면 노멀을 씁니다. Depth Bias 슬라이더는 정면 면을 위해 그대로 두었습니다.

#### 확인 방법
같은 곳을 확대해서 고치기 전과 비교했습니다. 기본값에서 점이 사라졌고, 큐브와 구 밑의 그림자도 물체에 붙어 있었습니다. 빛을 낮게(Pitch 20) 했을 때도 확인했습니다. Depth Bias를 0으로 하면 정면 면에 acne가 다시 생겨서, 슬라이더로 acne를 보여 주는 기능은 그대로 남았습니다.

#### 배운 점
acne와 peter-panning이 동시에 문제가 되면 bias 값을 바꿀 문제가 아니라 "각도에 따라 다른 값이 필요한" 문제입니다. 어디에 생기는지 먼저 확대해서 보면 각도와 관련이 있는지 바로 알 수 있었습니다.

### #5. 포워드+ 셰이더를 넣자 Debug 실행이 셰이더 컴파일 에러로 시작하지 못함

- 분류: [렌더링]
- 날짜:
- 마일스톤: M19
- 소요 시간: 측정 안 함

#### 증상
포워드+를 넣고 빌드는 경고 0, 에러 0으로 끝났는데, 실행하면 바로 꺼졌습니다. 로그에는 이렇게 남았습니다.
```
Mesh.hlsl(322,5): error X3129: warning treated as error
Mesh.hlsl(322,5): error X4000: use of potentially uninitialized variable (ComputeOneLight)
```

#### 재현 방법
1. Mesh.hlsl의 `ComputeOneLight`를 "범위 밖이면 `return float3(0, 0, 0);`" 하고 중간에 끝나게 쓴다.
2. 함수 끝도 PBR / Lambert 분기마다 따로 `return` 하게 쓴다.
3. Debug 빌드로 실행한다 (Debug에서는 셰이더 경고를 에러로 처리한다).

#### 분석 과정
셰이더는 C++ 빌드 때가 아니라 프로그램이 시작할 때 컴파일되기 때문에 빌드 결과에는 아무것도 나오지 않았습니다. 로그의 줄 번호(322)가 새로 만든 `ComputeOneLight` 함수 안이었고, 바꾸기 전 코드(M17의 `ComputeLocalLights` 안의 같은 계산)는 `if (distance < light.range) { ... }` 안에서 결과에 더하기만 하고 `return`은 함수 끝에 하나만 있었습니다. 이번에 바뀐 점은 `return`이 여러 군데라는 것뿐이라서 그쪽을 의심했습니다.

#### 원인
함수 중간에 `return`이 여러 개 있는 모양을 컴파일러(FXC)가 "어떤 경로에서는 값이 정해지지 않을 수 있다"고 보고 경고 X4000을 냈고, Debug 빌드의 셰이더 컴파일 옵션이 경고를 에러로 바꿔서 실패했습니다. 코드를 보면 모든 경로에서 값을 돌려주기 때문에, 컴파일러가 정확히 왜 그렇게 판단했는지는 확인하지 못했습니다.

#### 해결
고치기 전 (요약):
```hlsl
if (distance >= light.range)
{
    return float3(0.0f, 0.0f, 0.0f);
}
...
if (pbrEnabled > 0.5f)
{
    return ComputePbrReflectance(...) * radiance * kPi;
}
return albedo * saturate(dot(normal, toLight)) * radiance;
```
고친 후 (요약):
```hlsl
float3 result = float3(0.0f, 0.0f, 0.0f);
if (distance < light.range)
{
    ...
    if (pbrEnabled > 0.5f)
    {
        result = ComputePbrReflectance(...) * radiance * kPi;
    }
    else
    {
        result = albedo * saturate(dot(normal, toLight)) * radiance;
    }
}
return result;
```

#### 확인 방법
Debug 빌드로 다시 실행해서 로그에 Error가 없는 것을 확인했습니다. 그다음 같은 장면을 포워드와 포워드+로 캡처해서 픽셀이 똑같은 것(차이 0)까지 확인했습니다.

#### 배운 점
셰이더는 C++ 빌드가 통과해도 실행할 때 처음 컴파일되므로, 셰이더를 고친 뒤에는 한 번 실행해서 로그를 봐야 합니다. 셰이더 경고를 에러로 처리하게 해 둔 덕분에(이슈 정리 때 넣은 설정) 경고를 놓치지 않았습니다. 셰이더 함수는 결과 변수 하나에 담고 끝에서 한 번만 돌려주게 쓰면 이런 경고를 피할 수 있었습니다.

## 3. 자주 쓴 디버깅 방법

컴파일 에러를 볼 때는 출력 창 맨 위의 첫 에러부터 봤습니다. 에러가 100개 넘게 나와도 원인은 첫 몇 줄에 있었습니다(#1).

헤더 검색으로 확인하기: 에러에 나온 이름이 어디에 정의되어 있는지 Windows SDK 폴더에서 직접 검색했습니다. 짐작으로 결론을 냈다가 틀린 적이 있어서(#2), 이제는 꼭 검색해서 확인합니다.

Debug Layer에서 멈춘 경우: Debug 빌드만 바로 꺼지면 Windows 이벤트 로그(응용 프로그램, ID 1000)의 예외 코드를 봤습니다. 0x87A면 D3D12 에러에서 멈춘 것이라, 멈춤 설정을 잠깐 끄고 로그로 메시지를 확인했습니다(#3).

확대해서 보기: 그림자처럼 작은 화면 문제는 캡처를 확대해서 어디에 생기는지부터 봤습니다(#4).

캡처 비교: 렌더링 방식만 바꾼 두 캡처의 픽셀 차이를 세어서, 결과가 같아야 하는 기능(GPU 컬링, 디퍼드, 포워드+)이 정말 같은지 확인했습니다. 셰이더를 고친 뒤에는 실행 로그에 셰이더 컴파일 에러가 없는지도 같이 봤습니다(#5).
