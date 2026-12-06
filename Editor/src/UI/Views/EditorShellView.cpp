#include "Editor/UI/Views/EditorShellView.h"

#include "Editor/UI/Presenters/EditorShellPresenter.h"

#include "Core/Log.h"
#include "Core/Primitives.h"

#include <string>

#include <imgui.h>
#include <imgui_internal.h> // DockBuilder 함수가 여기에 있다


namespace le::editor
{
    // 기본 레이아웃 비율 (docs/guide/03_Features.md F1 그림 기준)
    const float kConsoleHeightRatio = 0.25f;
    const float kObjectsWidthRatio = 0.20f;
    const float kInspectorWidthRatio = 0.25f;

    EditorShellView::EditorShellView(EditorShellPresenter& presenter)
        : m_presenter(presenter)
        , m_resetLayoutRequested(false)
    {
    }

    void EditorShellView::AddPanel(std::unique_ptr<IPanel> panel)
    {
        PanelSlot slot;
        slot.panel = std::move(panel);
        slot.open = true;
        m_panels.push_back(std::move(slot));
    }

    void EditorShellView::Draw()
    {
        // 1. 메인 메뉴. DockSpace보다 먼저 그려야 DockSpace가 메뉴 아래 영역만 차지한다
        DrawMainMenu();

        // 2. 처음 실행이거나 초기화를 눌렀으면 기본 배치를 만든다
        //    [주의] DockSpaceOverViewport보다 먼저 해야 이번 프레임에 바로 적용된다
        const ImGuiViewport* viewport = ImGui::GetMainViewport();
        ImGuiID dockSpaceId = ImGui::GetID("MainDockSpace");
        bool noSavedLayout = (ImGui::DockBuilderGetNode(dockSpaceId) == nullptr);
        if (noSavedLayout || m_resetLayoutRequested)
        {
            BuildDefaultLayout(dockSpaceId);
            m_resetLayoutRequested = false;
        }

        // 3. 창 전체를 덮는 DockSpace
        ImGui::DockSpaceOverViewport(dockSpaceId, viewport);

        // 4. 열려 있는 패널만 그린다
        for (size_t i = 0; i < m_panels.size(); ++i)
        {
            PanelSlot& slot = m_panels[i];
            if (slot.open)
            {
                slot.panel->Draw(&slot.open);
            }
        }
    }

    void EditorShellView::DrawMainMenu()
    {
        if (!ImGui::BeginMainMenuBar())
        {
            return;
        }

        // File
        if (ImGui::BeginMenu("File"))
        {
            if (ImGui::MenuItem("New Scene", m_presenter.GetNewSceneShortcutLabel().c_str()))
            {
                m_presenter.OnNewSceneClicked();
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Exit"))
            {
                m_presenter.OnExitClicked();
            }
            ImGui::EndMenu();
        }

        // Edit
        if (ImGui::BeginMenu("Edit"))
        {
            std::string undoText = m_presenter.GetUndoMenuText();
            std::string redoText = m_presenter.GetRedoMenuText();
            if (ImGui::MenuItem(undoText.c_str(), m_presenter.GetShortcutLabel(ShortcutAction::Undo).c_str(),
                                false, m_presenter.CanUndo()))
            {
                m_presenter.OnUndoClicked();
            }
            if (ImGui::MenuItem(redoText.c_str(), m_presenter.GetShortcutLabel(ShortcutAction::Redo).c_str(),
                                false, m_presenter.CanRedo()))
            {
                m_presenter.OnRedoClicked();
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Duplicate", m_presenter.GetShortcutLabel(ShortcutAction::DuplicateSelected).c_str(),
                                false, m_presenter.CanDelete()))
            {
                m_presenter.OnDuplicateClicked();
            }
            if (ImGui::MenuItem("Delete", m_presenter.GetDeleteShortcutLabel().c_str(), false, m_presenter.CanDelete()))
            {
                m_presenter.OnDeleteClicked();
            }
            ImGui::EndMenu();
        }

        // Create: 기본 도형 표를 읽어서 메뉴를 만든다
        if (ImGui::BeginMenu("Create"))
        {
            const std::vector<core::PrimitiveInfo>& types = m_presenter.GetCreatableTypes();
            for (size_t i = 0; i < types.size(); ++i)
            {
                if (ImGui::MenuItem(types[i].name))
                {
                    m_presenter.OnCreatePrimitiveClicked(types[i].type);
                }
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Empty"))
            {
                m_presenter.OnCreateEmptyClicked();
            }
            if (ImGui::BeginMenu("Light"))
            {
                if (ImGui::MenuItem("Point Light"))
                {
                    m_presenter.OnCreateLightClicked(scene::LightType::Point);
                }
                if (ImGui::MenuItem("Spot Light"))
                {
                    m_presenter.OnCreateLightClicked(scene::LightType::Spot);
                }
                ImGui::EndMenu();
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Test Grid (10x10)"))
            {
                m_presenter.OnCreateTestGridClicked();
            }
            if (ImGui::MenuItem("Material Test (5x5)"))
            {
                m_presenter.OnCreateMaterialTestClicked();
            }
            if (ImGui::MenuItem("Texture Test"))
            {
                m_presenter.OnCreateTextureTestClicked();
            }
            if (ImGui::MenuItem("Transparency Test"))
            {
                m_presenter.OnCreateTransparencyTestClicked();
            }
            if (ImGui::MenuItem("Light Test (8x8 point lights)"))
            {
                m_presenter.OnCreateLightTestClicked(8);
            }
            if (ImGui::MenuItem("Light Stress Test (16x16 point lights)"))
            {
                m_presenter.OnCreateLightTestClicked(16);
            }
            ImGui::EndMenu();
        }

        // Window: 패널 보이기 / 숨기기, 레이아웃 초기화
        if (ImGui::BeginMenu("Window"))
        {
            for (size_t i = 0; i < m_panels.size(); ++i)
            {
                PanelSlot& slot = m_panels[i];
                ImGui::MenuItem(slot.panel->GetName(), nullptr, &slot.open);
            }

            ImGui::Separator();
            if (ImGui::MenuItem("Reset Layout"))
            {
                m_resetLayoutRequested = true;
            }
            ImGui::EndMenu();
        }

        ImGui::EndMainMenuBar();
    }

    void EditorShellView::BuildDefaultLayout(unsigned int dockSpaceId)
    {
        const ImGuiViewport* viewport = ImGui::GetMainViewport();

        // 1. 기존 노드를 지우고 빈 DockSpace 노드를 새로 만든다
        ImGui::DockBuilderRemoveNode(dockSpaceId);
        ImGui::DockBuilderAddNode(dockSpaceId, ImGuiDockNodeFlags_DockSpace);
        ImGui::DockBuilderSetNodeSize(dockSpaceId, viewport->WorkSize);

        // 2. 영역 나누기
        //    아래 Console을 먼저 잘라야 Console이 화면 가로 전체를 차지한다
        ImGuiID centerId = dockSpaceId;
        ImGuiID bottomId = ImGui::DockBuilderSplitNode(centerId, ImGuiDir_Down, kConsoleHeightRatio, nullptr, &centerId);
        ImGuiID leftId = ImGui::DockBuilderSplitNode(centerId, ImGuiDir_Left, kObjectsWidthRatio, nullptr, &centerId);
        ImGuiID rightId = ImGui::DockBuilderSplitNode(centerId, ImGuiDir_Right, kInspectorWidthRatio, nullptr, &centerId);

        // 3. 패널을 이름으로 각 영역에 넣는다
        //    [주의] 이 이름은 각 View의 GetName()과 같아야 한다
        ImGui::DockBuilderDockWindow("Objects", leftId);
        ImGui::DockBuilderDockWindow("Inspector", rightId);
        ImGui::DockBuilderDockWindow("Console", bottomId);
        ImGui::DockBuilderDockWindow("Stats", bottomId); // Console 옆 탭
        ImGui::DockBuilderDockWindow("Render Settings", bottomId);
        ImGui::DockBuilderDockWindow("Scene", centerId);
        ImGui::DockBuilderFinish(dockSpaceId);

        // 4. 초기화했으면 닫았던 패널도 다시 연다
        for (size_t i = 0; i < m_panels.size(); ++i)
        {
            m_panels[i].open = true;
        }

        core::Log::Info("기본 레이아웃 적용");
    }
}
