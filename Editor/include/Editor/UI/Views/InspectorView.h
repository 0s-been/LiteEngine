#pragma once

#include "Editor/UI/Views/IPanel.h"

namespace le::editor
{
    // Inspector 패널. 선택한 오브젝트의 이름, 트랜스폼, 색을 편집한다.
    // TODO(M3): 아직 빈 패널이다. Presenter와 함께 내용을 채운다.
    class InspectorView : public IPanel
    {
    public:
        const char* GetName() const override;
        void Draw(bool* open) override;
    };
}
