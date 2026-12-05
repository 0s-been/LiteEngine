#include "Editor/UI/Views/ObjectListView.h"

#include "Editor/UI/Presenters/ObjectListPresenter.h"

#include <imgui.h>

#include <cstdio>
#include <vector>

namespace le::editor
{
    const ImVec4 kInactiveTextColor(0.5f, 0.5f, 0.5f, 1.0f);

    ObjectListView::ObjectListView(ObjectListPresenter& presenter)
        : m_presenter(presenter)
        , m_renamingId()
        , m_renameBuffer()
        , m_focusRenameInput(false)
    {
    }

    const char* ObjectListView::GetName() const
    {
        return "Objects";
    }

    void ObjectListView::Draw(bool* open)
    {
        if (!ImGui::Begin(GetName(), open))
        {
            ImGui::End();
            return;
        }

        const std::vector<ObjectListItem>& items = m_presenter.GetItems();
        bool anyItemClicked = false;

        core::ObjectId renameTargetId;
        bool renameRequested = m_presenter.GetRenameRequest(renameTargetId);

        for (size_t i = 0; i < items.size(); ++i)
        {
            const ObjectListItem& item = items[i];

            // ImGui는 같은 라벨이 여러 개면 구분하지 못해서 ObjectId로 ID를 붙인다
            ImGui::PushID(static_cast<int>(item.id.index));
            ImGui::PushID(static_cast<int>(item.id.generation));

            // 1. 이름 바꾸는 중인 줄은 입력 칸으로 그린다
            if (item.id == m_renamingId)
            {
                if (m_focusRenameInput)
                {
                    ImGui::SetKeyboardFocusHere();
                    m_focusRenameInput = false;
                }

                ImGui::SetNextItemWidth(-1.0f);
                bool enterPressed = ImGui::InputText("##Rename", m_renameBuffer, sizeof(m_renameBuffer),
                                                     ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
                if (enterPressed)
                {
                    m_presenter.OnRename(item.id, m_renameBuffer);
                    m_renamingId = core::ObjectId();
                }
                else if (ImGui::IsItemDeactivated())
                {
                    // 입력 칸에서 빠져나왔다: Esc면 취소, 다른 곳을 클릭했으면 확정
                    // [주의] "지금 활성이 아님"으로 판단하면 안 된다. 포커스는 다음 프레임에 들어와서
                    //        이름 바꾸기를 시작한 첫 프레임에 바로 끝나 버린다. 그래서 "활성 → 비활성"이 된 순간만 본다.
                    if (!ImGui::IsKeyPressed(ImGuiKey_Escape))
                    {
                        m_presenter.OnRename(item.id, m_renameBuffer);
                    }
                    m_renamingId = core::ObjectId();
                }
            }
            else
            {
                // 2. 보통 줄: 비활성 오브젝트는 흐리게
                if (!item.active)
                {
                    ImGui::PushStyleColor(ImGuiCol_Text, kInactiveTextColor);
                }

                if (ImGui::Selectable(item.name.c_str(), item.selected, ImGuiSelectableFlags_AllowDoubleClick))
                {
                    anyItemClicked = true;
                    if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
                    {
                        BeginRename(item.id, item.name.c_str());
                    }
                    else
                    {
                        bool ctrlPressed = ImGui::GetIO().KeyCtrl;
                        m_presenter.OnClicked(item.id, ctrlPressed);
                    }
                }
                if (ImGui::IsItemClicked(ImGuiMouseButton_Right))
                {
                    anyItemClicked = true;
                    m_presenter.OnRightClicked(item.id);
                }

                if (!item.active)
                {
                    ImGui::PopStyleColor();
                }

                // 3. F2(Shortcuts): 선택된 줄 하나를 이름 바꾸기
                if (renameRequested && item.id == renameTargetId)
                {
                    BeginRename(item.id, item.name.c_str());
                }
            }

            ImGui::PopID();
            ImGui::PopID();
        }

        // 4. 빈 곳을 클릭하면 선택 해제
        if (!anyItemClicked && ImGui::IsWindowHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left)
            && !ImGui::IsAnyItemHovered())
        {
            m_presenter.OnEmptySpaceClicked();
        }

        DrawContextMenu();
        ImGui::End();
    }

    void ObjectListView::DrawContextMenu()
    {
        // 패널 아무 곳이나 우클릭하면 열린다 (줄 위에서도)
        if (!ImGui::BeginPopupContextWindow("ObjectsContextMenu"))
        {
            return;
        }

        if (ImGui::BeginMenu("Create"))
        {
            const std::vector<core::PrimitiveInfo>& types = m_presenter.GetCreatableTypes();
            for (size_t i = 0; i < types.size(); ++i)
            {
                if (ImGui::MenuItem(types[i].name))
                {
                    m_presenter.OnCreatePrimitive(types[i].type);
                }
            }
            if (ImGui::MenuItem("Empty"))
            {
                m_presenter.OnCreateEmpty();
            }
            ImGui::EndMenu();
        }

        if (ImGui::MenuItem("Duplicate", m_presenter.GetDuplicateShortcutLabel().c_str(), false, m_presenter.HasSelection()))
        {
            m_presenter.OnDuplicateSelected();
        }
        if (ImGui::MenuItem("Delete", m_presenter.GetDeleteShortcutLabel().c_str(), false, m_presenter.HasSelection()))
        {
            m_presenter.OnDeleteSelected();
        }

        ImGui::EndPopup();
    }

    void ObjectListView::BeginRename(core::ObjectId id, const char* currentName)
    {
        m_renamingId = id;
        std::snprintf(m_renameBuffer, sizeof(m_renameBuffer), "%s", currentName);
        m_focusRenameInput = true;
    }
}
