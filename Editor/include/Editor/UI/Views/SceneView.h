#pragma once

#include "Editor/UI/Views/IPanel.h"

namespace le::editor
{
    class ScenePresenter;

    // Scene 패널. 패널 안 이미지 영역의 크기를 재서 Presenter에 알리고, 씬 뷰 텍스처를 그 크기로 그린다.
    // 마우스가 이미지 위에 있는지(hover)도 Presenter에 알린다. TODO(M5): 픽킹 클릭을 Presenter로 전달한다.
    class SceneView : public IPanel
    {
    public:
        explicit SceneView(ScenePresenter& presenter);

        const char* GetName() const override;
        void Draw(bool* open) override;

    private:
        ScenePresenter& m_presenter;
    };
}
