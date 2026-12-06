#pragma once

// Renderer 비공개 구현에서 공통으로 쓰는 DX12 include와 매크로.
// [주의] 이 파일은 Renderer/src 안에서만 include 한다. 공개 헤더에서 include 하면 DX12 타입이 밖으로 샌다.

#include <windows.h>
#include <d3d12.h>
#include <dxgi1_6.h>
#include <wrl/client.h>

#include <cstdint>

namespace le::renderer
{
    using Microsoft::WRL::ComPtr;

    // 프레임 in flight 개수. 프레임마다 CommandAllocator와 펜스 값을 따로 둔다.
    const uint32_t kFrameCount = 2;

    // 백버퍼 포맷. ImGui DX12 백엔드에도 같은 값을 넘겨야 한다.
    const DXGI_FORMAT kBackBufferFormat = DXGI_FORMAT_R8G8B8A8_UNORM;

    // 씬 뷰 오프스크린 타깃 포맷. 텍스처(SceneViewTarget)와 PSO(ScenePipeline)가 같은 값을 써야 해서 여기 한 곳에서 정한다
    // M11부터 씬은 HDR(1보다 밝은 값도 담는 float)로 그리고, 톤 매핑 패스가 0 ~ 1의 표시용 텍스처로 바꾼다
    const DXGI_FORMAT kSceneColorFormat = DXGI_FORMAT_R16G16B16A16_FLOAT;
    // 톤 매핑 결과(표시용). ImGui가 Scene 패널에 이 텍스처를 그린다
    const DXGI_FORMAT kSceneDisplayFormat = DXGI_FORMAT_R8G8B8A8_UNORM;
    const DXGI_FORMAT kSceneDepthFormat = DXGI_FORMAT_D32_FLOAT;            // DSV, PSO에서 보는 포맷
    // 깊이 텍스처를 셰이더에서도 읽으려면(깊이맵 보기, M7) 리소스는 TYPELESS로 만들고 뷰마다 포맷을 따로 준다
    const DXGI_FORMAT kSceneDepthResourceFormat = DXGI_FORMAT_R32_TYPELESS;
    const DXGI_FORMAT kSceneDepthSrvFormat = DXGI_FORMAT_R32_FLOAT;
    // MSAA(M9)를 켰을 때 씬 컬러 / 깊이의 샘플 수. 4x는 D3D12 하드웨어가 이 포맷들에서 반드시 지원한다
    const UINT kSceneMsaaSampleCount = 4;
    // 노멀 + 깊이 프리패스(M9)의 노멀 텍스처. 뷰 공간 노멀(-1 ~ 1)을 그대로 담으려고 부호 있는 float를 쓴다
    const DXGI_FORMAT kSceneNormalFormat = DXGI_FORMAT_R16G16B16A16_FLOAT;

    // 디퍼드 렌더링 G-Buffer (M18)
    // 알베도: 8비트 sRGB. 셰이더는 선형 값을 쓰고 읽고, 저장할 때만 하드웨어가 sRGB로 바꿔서 어두운 색의 단계가 덜 보인다
    const DXGI_FORMAT kGBufferAlbedoFormat = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
    // 노멀: -1 ~ 1을 그대로 담으려고 부호 있는 float
    const DXGI_FORMAT kGBufferNormalFormat = DXGI_FORMAT_R16G16B16A16_FLOAT;

    // HRESULT 실패를 로그로 남기고 멈춘다. LE_HR 매크로에서만 호출한다.
    void ReportHResultFailure(HRESULT hr, const char* expression, const char* file, int line);
}

// DX12 함수 호출 결과를 검사한다. 실패하면 값, 식, 파일, 줄을 로그로 남기고 멈춘다.
#define LE_HR(expression)                                                                   \
    do                                                                                      \
    {                                                                                       \
        HRESULT hrResult = (expression);                                                    \
        if (FAILED(hrResult))                                                               \
        {                                                                                   \
            ::le::renderer::ReportHResultFailure(hrResult, #expression, __FILE__, __LINE__); \
        }                                                                                   \
    } while (0)
