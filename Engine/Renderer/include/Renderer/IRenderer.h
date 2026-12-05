#pragma once

#include "Renderer/Camera.h"
#include "Renderer/RenderSettings.h"

#include "Core/ObjectId.h"

#include <cstdint>
#include <vector>

namespace le::scene
{
    class MeshLibrary;
    class Scene;
}

namespace le::renderer
{
    // 에디터가 아는 렌더러의 모습. DX12 타입은 하나도 나오지 않는다.
    // [설계] 그래픽스 API가 DX12 하나뿐이라서 RHI 같은 작은 단위 추상화 대신 큰 단위 인터페이스 하나로 감춘다.
    class IRenderer
    {
    public:
        virtual ~IRenderer() = default;

        // 프레임 시작: 백버퍼를 지우고 그릴 준비를 한다
        virtual void BeginFrame() = 0;

        // 씬 뷰 오프스크린 텍스처에 씬을 그린다. selected는 선택 하이라이트로 한 번 더 그린다
        virtual void RenderScene(const scene::Scene& scene, const scene::MeshLibrary& meshes,
                                 const Camera& camera, const std::vector<core::ObjectId>& selected) = 0;

        // 씬 뷰 패널 크기가 바뀌면 텍스처를 다시 만든다. 크기가 같거나 0이면 아무것도 하지 않는다.
        virtual void ResizeSceneView(uint32_t width, uint32_t height) = 0;

        // ImGui::Image에 그대로 넘길 값. 텍스처가 아직 없으면 0
        virtual uint64_t GetSceneViewTextureId() const = 0;

        // 그래픽스 기술 켜기 / 끄기. 다음 RenderScene부터 반영된다
        virtual void SetSettings(const RenderSettings& settings) = 0;

        // 마지막 RenderScene의 통계 (Stats, Render Settings 패널용)
        virtual RenderStats GetLastStats() const = 0;

        // 프레임 끝: UI까지 그린 뒤 화면에 내보낸다(Present)
        virtual void EndFrame() = 0;
    };
}
