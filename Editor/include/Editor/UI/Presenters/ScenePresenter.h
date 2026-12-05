#pragma once

#include <cstdint>

namespace le::editor
{
    // Scene 패널의 Presenter. 패널 크기, 보여 줄 텍스처 ID, 마우스가 이미지 위에 있는지를 들고 있다.
    // [설계] Editor는 IRenderer를 모른다(의존성 표: Renderer는 Camera만). 그래서 렌더러와 값을 주고받는 일은
    //        App(EditorApp)이 이 Presenter와 렌더러 사이에서 값만 옮겨 준다.
    // [설계] hover 값은 EditorCamera가 "씬 뷰에서 드래그를 시작했나"를 판단할 때 쓴다 (입력 분배).
    // TODO(M5): 클릭 판정과 픽킹을 여기에 추가한다.
    class ScenePresenter
    {
    public:
        ScenePresenter();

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

        // App → Presenter: 렌더러가 만든 씬 뷰 텍스처. 0이면 아직 없다
        void SetTextureId(uint64_t textureId);
        uint64_t GetTextureId() const;

    private:
        uint32_t m_viewportWidth;
        uint32_t m_viewportHeight;
        uint64_t m_textureId;
        bool m_viewportHovered;
    };
}
