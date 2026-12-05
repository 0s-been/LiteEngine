#pragma once

#include "Editor/UI/Views/IPanel.h"

namespace le::editor
{
    // Scene 패널. 씬 뷰 텍스처를 보여 주고 카메라 / 픽킹 입력을 받는다.
    // TODO(M2): 아직 빈 패널이다. Presenter와 함께 내용을 채운다.
    class SceneView : public IPanel
    {
    public:
        const char* GetName() const override;
        void Draw(bool* open) override;
    };
}
