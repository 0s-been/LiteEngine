#pragma once

#include <cstdint>

namespace le::scene
{
    class MeshLibrary;
    class Scene;
}

namespace le::editor
{
    class EditorCamera;
    class Selection;

    // Scene 패널의 Presenter. 패널 크기, 보여 줄 텍스처 ID, 마우스가 이미지 위에 있는지를 들고 있다.
    // [설계] Editor는 IRenderer를 모른다(의존성 표: Renderer는 Camera만). 그래서 렌더러와 값을 주고받는 일은
    //        App(EditorApp)이 이 Presenter와 렌더러 사이에서 값만 옮겨 준다.
    // [설계] hover 값은 EditorCamera가 "씬 뷰에서 드래그를 시작했나"를 판단할 때 쓴다 (입력 분배).
    // [설계] 픽킹: View는 이미지 기준 좌표만 넘기고, "클릭인지(드래그가 아닌지)" 판정, 레이 만들기, Raycast,
    //        선택 변경은 여기서 한다. (03_Features.md F4)
    class ScenePresenter
    {
    public:
        ScenePresenter(const scene::Scene& scene, const scene::MeshLibrary& meshes, Selection& selection,
                       const EditorCamera& camera);

        ScenePresenter(const ScenePresenter&) = delete;
        ScenePresenter& operator=(const ScenePresenter&) = delete;

        // View → Presenter: 이번 프레임의 이미지 영역 크기 (픽셀)
        void OnViewportResized(uint32_t width, uint32_t height);
        uint32_t GetViewportWidth() const;
        uint32_t GetViewportHeight() const;

        // 프레임 시작에 부른다. hover를 false로 되돌린다
        // (패널이 닫혀서 View가 그려지지 않는 프레임에 예전 값이 남지 않게)
        void BeginFrame();

        // View → Presenter: 마우스가 씬 이미지 위에 있나
        void OnViewportHovered(bool hovered);
        bool IsViewportHovered() const;

        // View → Presenter: 이미지 위에서 왼쪽 버튼을 눌렀다 / 뗐다 (좌표는 이미지 왼쪽 위 기준 픽셀)
        // altPressed: Alt + 좌클릭은 카메라 궤도 회전이라 픽킹하지 않는다
        void OnPointerPressed(float x, float y, bool altPressed);
        void OnPointerReleased(float x, float y, bool ctrlPressed);

        // App → Presenter: 렌더러가 만든 씬 뷰 텍스처. 0이면 아직 없다
        void SetTextureId(uint64_t textureId);
        uint64_t GetTextureId() const;

    private:
        void Pick(float x, float y, bool ctrlPressed);

        const scene::Scene& m_scene;
        const scene::MeshLibrary& m_meshes;
        Selection& m_selection;
        const EditorCamera& m_camera;

        bool m_pointerDown;     // 이미지 위에서 눌러서 아직 안 뗐나
        float m_pressX;
        float m_pressY;

        uint32_t m_viewportWidth;
        uint32_t m_viewportHeight;
        uint64_t m_textureId;
        bool m_viewportHovered;
    };
}
