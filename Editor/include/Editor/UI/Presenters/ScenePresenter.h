#pragma once

#include <cstdint>

namespace le::editor
{
    // Scene 패널의 Presenter. 지금은 패널 크기와 보여 줄 텍스처 ID만 들고 있다.
    // [설계] Editor는 IRenderer를 모른다(의존성 표: Renderer는 Camera만). 그래서 렌더러와 값을 주고받는 일은
    //        App(EditorApp)이 이 Presenter와 렌더러 사이에서 값만 옮겨 준다.
    // TODO(M4): 에디터 카메라 조작, TODO(M5): 클릭 판정과 픽킹을 여기에 추가한다.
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

        // App → Presenter: 렌더러가 만든 씬 뷰 텍스처. 0이면 아직 없다
        void SetTextureId(uint64_t textureId);
        uint64_t GetTextureId() const;

    private:
        uint32_t m_viewportWidth;
        uint32_t m_viewportHeight;
        uint64_t m_textureId;
    };
}
