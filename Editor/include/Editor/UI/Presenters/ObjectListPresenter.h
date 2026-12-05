#pragma once

#include "Core/ObjectId.h"
#include "Core/Primitives.h"

#include <cstdint>
#include <string>
#include <vector>

namespace le::core
{
    class EventBus;
}

namespace le::scene
{
    class Scene;
}

namespace le::editor
{
    class ObjectActions;
    class Selection;
    class Shortcuts;

    // Objects 패널이 그릴 한 줄 (ViewModel)
    struct ObjectListItem
    {
        core::ObjectId id;
        std::string name;
        bool selected;
        bool active;
    };

    // Objects 패널의 Presenter.
    // [설계] 목록은 매 프레임 만들지 않고, 오브젝트 생성 / 삭제 / 이름 변경 / 선택 변경 이벤트를 받았을 때만 다시 만든다.
    class ObjectListPresenter
    {
    public:
        ObjectListPresenter(const scene::Scene& scene, Selection& selection, ObjectActions& actions,
                            const Shortcuts& shortcuts, core::EventBus& events);
        ~ObjectListPresenter();

        ObjectListPresenter(const ObjectListPresenter&) = delete;
        ObjectListPresenter& operator=(const ObjectListPresenter&) = delete;

        const std::vector<ObjectListItem>& GetItems();
        // 우클릭 메뉴의 Create 항목
        const std::vector<core::PrimitiveInfo>& GetCreatableTypes() const;

        // View에서 들어오는 사용자 조작
        void OnClicked(core::ObjectId id, bool ctrlPressed);
        void OnRightClicked(core::ObjectId id);
        void OnEmptySpaceClicked();
        void OnRename(core::ObjectId id, const std::string& newName);
        void OnCreatePrimitive(core::PrimitiveType type);
        void OnCreateEmpty();
        void OnDuplicateSelected();
        void OnDeleteSelected();
        bool HasSelection() const;

        // F2가 눌렸으면 이름을 바꿀 오브젝트를 돌려준다 (정확히 1개 선택일 때만)
        bool GetRenameRequest(core::ObjectId& outId) const;
        const std::string& GetDeleteShortcutLabel() const;
        const std::string& GetDuplicateShortcutLabel() const;

    private:
        void RebuildItems();

        const scene::Scene& m_scene;
        Selection& m_selection;
        ObjectActions& m_actions;
        const Shortcuts& m_shortcuts;
        core::EventBus& m_events;

        std::vector<uint32_t> m_subscriptions;
        std::vector<ObjectListItem> m_items;
        bool m_itemsDirty;
    };
}
