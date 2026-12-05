# 02. 코딩 규칙

## 1. 이름

| 대상 | 규칙 | 예 |
|---|---|---|
| 네임스페이스 | `le::<module>` | `le::scene` |
| 타입 | PascalCase, 인터페이스는 `I` 접두사 | `SceneObject`, `IRenderer` |
| 함수 | PascalCase | `CreateObject()` |
| 지역 변수 / 매개변수 | camelCase | `deltaTime` |
| 멤버 / 정적 멤버 | `m_` / `s_` | `m_objects` |
| 상수 | `k` 접두사 | `kFrameCount` |
| enum | `enum class` | `PrimitiveType::Cube` |
| 매크로 | `LE_` 접두사 | `LE_ASSERT`, `LE_HR` |
| 파일 | 클래스 하나에 `.h` / `.cpp` 하나, 클래스 이름과 같게 | `Scene.h` |
| MVP / Command | `<패널>View`, `<패널>Presenter`, `<동사><대상>Command` | `InspectorView`, `DeleteObjectCommand` |

## 2. 파일과 헤더
- `#pragma once`. 헤더에서는 전방 선언을 쓰고 구체 include는 `.cpp`로 내린다.
- include 순서: 짝 헤더 → 같은 모듈 → 다른 모듈 → 외부 → 표준.
- 파일이 400줄을 넘으면 책임이 너무 많지 않은지 검토한다.

## 3. 소유권
| 상황 | 사용 |
|---|---|
| 단독 소유 | `std::unique_ptr` |
| 함수 안에서 잠깐 빌림 | `T&` / `T*` |
| 생성자 주입받은 서비스 (수명 보장됨) | 참조 멤버 |
| 오래 들고 있는 오브젝트 참조 | `ObjectId` |
| COM 객체 | `ComPtr` — Renderer `src/`에서만 |
- `new` / `delete`, `shared_ptr`는 쓰지 않는다(꼭 필요하면 이유를 주석으로).
- 서비스와 GPU 래퍼는 복사를 `= delete`한다.

## 4. 에러 처리
- 있을 수 없는 상태: `LE_ASSERT(cond, "메시지")`
- 실패할 수 있는 조회 / 입력: `bool` 반환 또는 `nullptr` (6절 참고)
- `HRESULT`: `LE_HR(hr)` — 실패하면 값, 파일, 줄을 로그로 남기고 중단 (Renderer에서만)
- 초기화 실패: 로그를 남기고 `EditorApp::Init()`가 `false`를 반환한다
- 예외(`throw`)는 쓰지 않는다. 실패를 조용히 무시하지 않는다(최소 `Log::Warn`).

## 5. 주석 (한국어)
- "무엇"보다 **"왜"**를 쓴다.
- 클래스 위에 책임을 한두 줄로 쓴다.
- 구조적인 결정에는 `// [설계]`, 실수하기 쉬운 곳에는 `// [주의]`, 임시 코드에는 `// TODO(M번호):`를 붙인다.

## 6. 코드 문체 — "프로그래밍 2년차 주니어가 쓴 코드"

코드는 **C++과 DX12를 2년 정도 공부한 주니어 프로그래머가 직접 쓴 것처럼** 작성한다.
AI가 선호하는 짧고 영리한 코드보다, **조금 비효율적이고 길더라도 위에서 아래로 읽으면 바로 이해되는 코드**를 우선한다.
단, "주니어 같다"는 것은 **표현 방식**의 이야기다. 버그, 경고, 누수, 구조 규칙(의존성, 소유권) 위반은 허용하지 않는다.

### 이렇게 쓴다
- 반복은 **인덱스 for문이나 범위 for문**으로 쓴다. `std::find_if`, `std::transform`, `std::accumulate`, ranges 대신 직접 반복하면서 찾는다.
- 타입은 **명시적으로** 쓴다. `auto`는 반복자, `ComPtr`의 긴 타입, 템플릿 반환값 정도에만 쓴다.
- 조건은 **if / else, switch**로 풀어 쓴다. 중첩 삼항 연산자나 한 줄짜리 영리한 식은 쓰지 않는다.
- 함수는 **하는 일 순서대로** 쓴다. 20~50줄 정도는 괜찮다. 단계마다 `// 1. 정점 버퍼 만들기`처럼 번호 주석을 단다.
- 중간 결과는 **이름 있는 지역 변수**에 담는다. 식 하나에 함수 호출을 여러 개 이어 붙이지 않는다.
- 비슷한 코드가 2~3번 반복되는 정도는 괜찮다. 3번을 넘으면 그때 함수로 뺀다. (도형 생성 함수처럼 비슷하지만 조금씩 다른 코드를 억지로 합치지 않는다)
- 컨테이너는 주로 `std::vector`, `std::unordered_map`, `std::string`을 쓴다.
- 실패할 수 있는 함수는 `bool` 반환 + 출력 매개변수(`bool TryGetObject(ObjectId id, SceneObject*& outObject)`), 또는 `nullptr` 반환을 쓴다. `std::optional`은 쓰지 않는다. (레이캐스트도 `bool Raycast(..., RaycastHit& outHit)` 형태)
- 디버깅용 로그를 넉넉하게 남긴다. (`Log::Info("씬 뷰 텍스처 다시 생성: %u x %u", w, h);`)
- 매직 넘버는 파일 위쪽 `const` 상수로 뺀다. (`const float kCameraMoveSpeed = 5.0f;`)

### 이렇게 쓰지 않는다
- 템플릿 메타프로그래밍, `if constexpr`, concepts, CRTP, variadic template, fold expression
- 람다를 여러 개 이어 붙이는 코드, 람다 안의 람다, IIFE(즉시 실행 람다). 람다는 이벤트 구독처럼 꼭 필요한 곳에 짧게만 쓴다.
- `std::variant` / `std::visit`, structured binding 남용, `std::span`, `std::string_view`를 모든 매개변수에 쓰는 것
  - 매개변수는 `const std::vector<T>&`, `const std::string&`으로 받는다.
- `[[nodiscard]]`, `noexcept`, `constexpr`를 모든 함수에 붙이는 것. 꼭 필요한 곳에만 붙인다.
- 연산자 오버로딩 남발 (수학 타입의 `+`, `-`, `*` 정도만)
- 지나치게 일반화한 헬퍼("나중을 위해" 만든 범용 함수, 템플릿 유틸리티 모음)
- 모든 함수를 한 줄짜리로 쪼개는 것, 클래스 하나에 메서드 30개를 만드는 것

### 예시
AI가 선호하는 방식 (쓰지 않음):
```cpp
auto it = std::ranges::find_if(m_objects, [&](const auto& o) { return o && o->Id() == id; });
return it != m_objects.end() ? it->get() : nullptr;
```
이 프로젝트의 방식:
```cpp
// ID로 오브젝트를 찾는다. 삭제된 오브젝트면 세대 값이 달라서 nullptr를 돌려준다.
SceneObject* Scene::FindObject(ObjectId id)
{
    if (id.index >= m_slots.size())
    {
        return nullptr;
    }

    Slot& slot = m_slots[id.index];
    if (slot.generation != id.generation || slot.object == nullptr)
    {
        return nullptr;
    }

    return slot.object.get();
}
```

### 그 밖의 C++ 규칙
- C++20으로 빌드하지만, 위 문체 규칙 때문에 실제로는 C++11~17 수준의 문법을 주로 쓴다.
- 중괄호는 함수, 클래스, if / for 모두 **다음 줄에** 쓴다(Allman 스타일). 한 줄짜리 if에도 중괄호를 쓴다.
- `override`는 빠짐없이 쓰고, 인터페이스에는 `virtual ~I() {}` 또는 `= default`를 둔다.
- `dynamic_cast`, 헤더의 `using namespace`는 쓰지 않는다.

## 7. 좌표계와 수학
- **왼손 좌표계, Y-up**, +Z가 화면 안쪽. 시계 방향(CW) 감기가 앞면이다.
- DirectXMath 규칙(행 벡터)을 따르고, 월드 행렬은 `S * R * T` 순서로 만든다.
- 셰이더로 넘기는 행렬은 **전치(transpose)**한다. 프로젝트 전체에서 이 방식 하나로 통일한다.
- 회전은 쿼터니언으로 저장하고, UI에서는 오일러 각(도)으로 보여 준다.

---

## 8. DX12 구현 규칙 (Renderer)

### 디버깅
- Debug 빌드: Debug Layer, InfoQueue(ERROR / CORRUPTION에서 중단), InfoQueue 메시지를 콘솔 패널로 전달한다.
- 모든 D3D12 객체에 `SetName(L"...")`으로 이름을 붙인다. 종료할 때 `ReportLiveObjects`로 누수를 확인한다.
- Device Removed가 나면 `GetDeviceRemovedReason()`을 로그로 남긴다.

### 프레임과 동기화
- 프레임 in flight는 2개(`kFrameCount = 2`). 프레임마다 CommandAllocator, 상수 업로드 영역, 펜스 값을 따로 둔다.
- 리사이즈와 종료 전에는 `WaitIdle()`을 호출한다.
- GPU가 쓰고 있을 수 있는 리소스는 바로 해제하지 않고 펜스 값과 함께 **DeferredRelease 큐**에 넣는다.

### 리소스와 디스크립터
- 리소스는 현재 상태를 기억하는 래퍼로 감싸고, 상태 전환 함수 하나로만 바꾼다.
- 씬 뷰 텍스처 상태 흐름: `PIXEL_SHADER_RESOURCE → RENDER_TARGET → PIXEL_SHADER_RESOURCE`
- 셰이더에서 보이는 CBV_SRV_UAV 힙은 **ImGui와 공유하는 하나**만 쓴다. ImGui 폰트와 씬 뷰 SRV도 같은 할당기에서 받는다.
- ImGui DX12 백엔드 초기화는 버전마다 다르다. `external/imgui/examples/example_win32_directx12`를 기준으로 맞춘다.
- 씬 뷰 텍스처를 다시 만들 때 이전 SRV 슬롯도 DeferredRelease로 늦춰서 해제한다.

### 버퍼와 파이프라인
- 정점 / 인덱스 버퍼는 DEFAULT 힙에 만들고 업로드 버퍼로 복사한다.
- 상수 버퍼의 크기와 오프셋은 **256바이트 정렬**이다.
- 루트 시그니처: `b0` 프레임 상수, `b1` 오브젝트 상수 (둘 다 루트 CBV).
- 포맷은 컬러 `R8G8B8A8_UNORM`, 깊이 `D32_FLOAT`. 셰이더 컴파일 에러는 콘솔에 그대로 출력한다.
- 창이 최소화되면(크기 0) 렌더링을 건너뛴다.

### 문제가 생기면 먼저 확인할 것
- [ ] 리소스 상태 전환이 빠졌거나 중복되지 않았는가
- [ ] 그리기 전에 `SetDescriptorHeaps`를 했고, ImGui와 같은 힙인가
- [ ] 상수 버퍼가 256바이트 정렬인가, 행렬을 전치했는가
- [ ] 뷰포트 / 시저를 설정했는가, 깊이 버퍼를 Clear했는가
- [ ] 감기 순서와 컬링 모드가 맞는가
- [ ] 투영 행렬의 종횡비가 씬 뷰 패널 기준인가
- [ ] GPU가 아직 쓰는 Allocator나 리소스를 Reset / Release하지 않았는가
