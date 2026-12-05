#include "Editor/UI/Presenters/ObjectListPresenter.h"

#include "Editor/Services/ObjectActions.h"
#include "Editor/Services/Selection.h"

#include "Core/EventBus.h"
#include "Scene/Scene.h"

namespace le::editor
{
    ObjectListPresenter::ObjectListPresenter(const scene::Scene& scene, Selection& selection, ObjectActions& actions,
                                             core::EventBus& events)
        : m_scene(scene)
        , m_selection(selection)
        , m_actions(actions)
        , m_events(events)
        , m_itemsDirty(true)
    {
        // 목록에 영향을 주는 이벤트 4개를 구독한다. 받으면 "다시 만들어야 함" 표시만 한다
        core::EventType watchedTypes[4] =
        {
            core::EventType::ObjectCreated,
            core::EventType::ObjectDestroyed,
            core::EventType::ObjectChanged,
            core::EventType::SelectionChanged,
        };
        for (int i = 0; i < 4; ++i)
        {
            uint32_t subscription = m_events.Subscribe(watchedTypes[i],
                [this](const core::Event&) { m_itemsDirty = true; });
            m_subscriptions.push_back(subscription);
        }
    }

    ObjectListPresenter::~ObjectListPresenter()
    {
        for (size_t i = 0; i < m_subscriptions.size(); ++i)
        {
            m_events.Unsubscribe(m_subscriptions[i]);
        }
    }

    const std::vector<ObjectListItem>& ObjectListPresenter::GetItems()
    {
        if (m_itemsDirty)
        {
            RebuildItems();
            m_itemsDirty = false;
        }
        return m_items;
    }

    const std::vector<core::PrimitiveInfo>& ObjectListPresenter::GetCreatableTypes() const
    {
        return core::GetPrimitiveTable();
    }

    void ObjectListPresenter::OnClicked(core::ObjectId id, bool ctrlPressed)
    {
        if (ctrlPressed)
        {
            m_selection.Toggle(id);
        }
        else
        {
            m_selection.Select(id);
        }
    }

    void ObjectListPresenter::OnRightClicked(core::ObjectId id)
    {
        // 선택 안 된 걸 우클릭하면 그것만 선택한다. 이미 선택된 걸 우클릭하면 여러 개 선택을 유지한다
        if (!m_selection.Contains(id))
        {
            m_selection.Select(id);
        }
    }

    void ObjectListPresenter::OnEmptySpaceClicked()
    {
        m_selection.Clear();
    }

    void ObjectListPresenter::OnRename(core::ObjectId id, const std::string& newName)
    {
        m_actions.Rename(id, newName);
    }

    void ObjectListPresenter::OnCreatePrimitive(core::PrimitiveType type)
    {
        m_actions.CreatePrimitive(type);
    }

    void ObjectListPresenter::OnCreateEmpty()
    {
        m_actions.CreateEmpty();
    }

    void ObjectListPresenter::OnDeleteSelected()
    {
        m_actions.DeleteSelected();
    }

    bool ObjectListPresenter::HasSelection() const
    {
        return m_selection.GetCount() > 0;
    }

    void ObjectListPresenter::RebuildItems()
    {
        m_items.clear();

        const std::vector<core::ObjectId>& ids = m_scene.GetObjectIds();
        for (size_t i = 0; i < ids.size(); ++i)
        {
            const scene::SceneObject* object = m_scene.FindObject(ids[i]);
            if (object == nullptr)
            {
                continue;
            }

            ObjectListItem item;
            item.id = ids[i];
            item.name = object->name;
            item.selected = m_selection.Contains(ids[i]);
            item.active = object->active;
            m_items.push_back(item);
        }
    }
}
