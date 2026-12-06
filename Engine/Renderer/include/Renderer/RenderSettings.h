#pragma once

#include <cstdint>

namespace le::renderer
{
    // 씬 뷰에 무엇을 보여 줄지 (디버그 화면)
    enum class DebugView
    {
        Final,  // 보통 화면
        Depth,  // 깊이 버퍼를 선형 깊이로 (가까우면 어둡고 멀면 밝다)
        ShadowMap, // 섀도우맵 (빛에서 가까우면 어둡다). 정사각형이라 씬 뷰 가운데에 그린다
        Normal, // 프리패스의 뷰 공간 노멀 (x 빨강, y 초록, z 파랑)
        Ssao,   // SSAO 결과 (흰색 = 안 가려짐, 어두울수록 주변이 막힘)
        Count
    };

    // 불투명 오브젝트의 조명을 어떻게 계산할지 (M18)
    enum class RenderPath
    {
        Forward,  // 오브젝트를 그리면서 바로 조명까지 계산한다 (픽셀마다 모든 빛)
        Deferred, // G-Buffer에 표면 정보만 그리고, 화면 전체에서 한 번에 조명을 계산한다 (MSAA 없음)
        ForwardPlus, // 포워드인데, 화면 타일마다 닿는 빛만 계산한다 (프리패스 깊이 + 컴퓨트 빛 컬링, M19)
        Count
    };

    // 그래픽스 기술 켜기 / 끄기. Render Settings 패널이 바꾸고 렌더러가 읽는다.
    // [설계] Editor와 Renderer가 주고받는 값은 이 파일의 구조체뿐이다. DX12 타입이 없어서 Editor가 include 해도 된다.
    //        기술을 추가하는 마일스톤에서 필드를 하나씩 늘린다. (아직 없는 기술의 필드는 미리 만들지 않는다)
    struct RenderSettings
    {
        DebugView debugView = DebugView::Final;
        RenderPath renderPath = RenderPath::Forward;
        bool showLightTiles = false; // 포워드+: 타일마다 계산하는 빛 수를 색으로 덮어 보여 준다 (디버그, M19)
        bool frustumCulling = true;
        bool instancing = true;
        bool gpuCulling = false;     // 절두체 컬링을 컴퓨트 셰이더로 (Frustum Culling + Instancing이 켜져 있을 때만, M16)
        bool skybox = true;          // 큐브맵 하늘 (끄면 단색 배경)
        bool ibl = true;             // 간접광을 하늘 큐브맵에서 계산한 IBL 텍스처로 (끄면 예전 "ambient * 색")
        float iblIntensity = 0.5f;   // IBL 간접광 세기 배율. 하늘이 밝아서 1이면 그림자 대비가 거의 없어져 0.5로 했다
        bool fxaa = false;           // 톤 매핑 뒤 화면에서 밝기 가장자리를 찾아 부드럽게 (MSAA가 못 잡는 하이라이트 / 그림자 계단도)
        bool msaa = true;            // 씬 뷰를 4x MSAA로 그리고 resolve (끄면 1x, 가장자리가 계단진다)
        bool toneMapping = true;     // HDR 색을 ACES 곡선으로 0 ~ 1에 맞춘다 (끄면 1에서 잘라서 밝은 곳이 하얗게 뭉친다)
        float exposure = 0.0f;       // 노출 (EV). 톤 매핑 전에 색에 2^exposure를 곱한다. +1이면 두 배 밝게
        bool gammaCorrection = true; // 색을 선형으로 바꿔 계산하고 마지막에 sRGB로 되돌린다 (끄면 M10까지의 계산 방식)
        bool parallax = true;        // 시차 매핑: 노멀맵 알파(높이)로 UV를 밀어 홈이 파인 것처럼 (노멀맵이 있는 오브젝트만)
        float parallaxScale = 0.04f; // 가장 깊은 곳의 깊이 (UV 단위, 0 ~ 0.1)
        bool normalMapping = true;   // 머티리얼의 노멀맵을 쓴다 (끄면 정점 노멀만)
        bool pbr = true;             // PBR(Cook-Torrance, metallic / roughness). 끄면 예전 Lambert
        bool ssao = true;            // 화면 공간 앰비언트 오클루전 (구석, 물체가 닿는 곳의 ambient를 줄인다)
        float ssaoRadius = 0.5f;     // 주변을 살펴볼 반구 크기 (월드 단위)
        float ssaoIntensity = 1.5f;  // AO 진하기 (AO를 이만큼 제곱한다)
        // 방향광. yaw: 위에서 봤을 때 빛이 나아가는 방향(도, +Z가 0, +X 쪽으로 돈다), pitch: 수평선 위 높이(도, 90이면 바로 위)
        // 기본값은 M7까지 쓰던 고정 방향 (0.4, -1, 0.6)과 같다
        float lightYaw = 34.0f;
        float lightPitch = 54.0f;
        float sunIntensity = 1.0f;   // 방향광(해) 세기 배율. 낮추면 점광원 / 스포트가 잘 보인다 (M17)
        bool shadows = true;         // 방향광 섀도우맵
        bool softShadows = true;     // PCF 3x3 (끄면 한 번만 비교해서 경계가 계단진다)
        bool cascadedShadows = true; // CSM: 카메라 가까운 곳부터 구간 3개로 나눠 섀도우맵을 한 장씩 (끄면 씬 전체에 한 장)
        float shadowDistance = 50.0f; // CSM에서 그림자를 그리는 카메라 깊이 (이보다 멀면 그림자가 없다)
        bool showCascades = false;   // CSM 구간마다 색을 칠한다 (빨강, 초록, 파랑)
        float shadowBias = 0.002f;   // 섀도우맵 깊이(0 ~ 1) 단위. 너무 작으면 줄무늬(acne), 너무 크면 그림자가 뜬다
        bool pointLights = true;     // 점광원 / 스포트 계산 (끄면 방향광만, M17)
        bool lightIcons = true;      // 빛 위치에 작은 구 아이콘을 그린다 (에디터 표시용)
        bool alphaBlending = true;   // Base Color 알파가 1보다 작은 오브젝트를 반투명으로 (끄면 알파를 무시하고 불투명)
        bool tintedGlass = false;    // 반투명 블렌딩 방식. false = 알파(색을 섞음), true = 색 유리(뒤 색을 유리 색으로 거름)
    };

    // 마지막 RenderScene의 통계
    struct RenderStats
    {
        uint32_t totalObjects = 0;    // 그릴 수 있는 오브젝트 (비활성, Empty 제외)
        uint32_t drawnObjects = 0;    // 실제로 그린 오브젝트
        uint32_t culledObjects = 0;   // 절두체 밖이라 건너뛴 오브젝트
        uint32_t drawCalls = 0;       // DrawIndexedInstanced 호출 수 (하이라이트 포함, UI 제외)
        uint32_t instanceBatches = 0; // 인스턴싱으로 묶어서 그린 묶음 수
        uint32_t shadowDrawCalls = 0; // 섀도우 패스의 드로우콜 수 (drawCalls에는 넣지 않는다)
        uint32_t prepassDrawCalls = 0; // 노멀 + 깊이 프리패스의 드로우콜 수 (필요할 때만 그린다)
        uint32_t transparentObjects = 0; // 반투명으로 그린 오브젝트 (drawnObjects에도 들어간다)
        uint32_t lightCount = 0;      // 이번 프레임에 계산한 점광원 / 스포트 수 (M17)
        // GPU 시간 (밀리초, M18). 타임스탬프 쿼리로 재고, 2프레임 전 값이다
        bool gpuTimes = false;        // 아래 값이 채워졌는지 (처음 두 프레임은 결과가 없다)
        float gpuShadowMs = 0.0f;     // 섀도우 패스
        float gpuPrepassMs = 0.0f;    // GPU 컬링 + 프리패스 + SSAO + 환경 준비
        float gpuLightCullingMs = 0.0f; // 타일 빛 컬링 (포워드+만, M19)
        float gpuGBufferMs = 0.0f;    // G-Buffer 패스 (디퍼드만)
        float gpuMainMs = 0.0f;       // 메인 패스 (불투명 조명 또는 디퍼드 조명 + 하늘 + 반투명 + 하이라이트)
        float gpuPostMs = 0.0f;       // 톤 매핑 + FXAA
        bool gpuCulling = false;      // 이번 프레임에 GPU 컬링을 썼는지. 쓰면 불투명 drawn / culled는 같은 버퍼를 썼던 프레임의 값이다
    };
}
