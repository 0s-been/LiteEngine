#pragma once

#include "Editor/UI/Views/IPanel.h"

namespace le::editor
{
    // Objects 패널. 씬의 오브젝트 목록을 보여 준다.
    // TODO(M3): 아직 빈 패널이다. Presenter와 함께 내용을 채운다.
    class ObjectsView : public IPanel
    {
    public:
        const char* GetName() const override;
        void Draw(bool* open) override;
    };
}
