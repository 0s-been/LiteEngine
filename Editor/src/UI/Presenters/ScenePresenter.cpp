#include "Editor/UI/Presenters/ScenePresenter.h"

#include "Editor/Services/EditorCamera.h"
#include "Editor/Services/Selection.h"

#include "Scene/Scene.h"

#include <cmath>

namespace le::editor
{
    // 눌렀다 뗄 때까지 이만큼(픽셀) 넘게 움직이면 클릭이 아니라 드래그로 본다
    const float kClickMoveThreshold = 4.0f;

    ScenePresenter::ScenePresenter(const scene::Scene& scene, const scene::MeshLibrary& meshes, Selection& selection,
                                   const EditorCamera& camera)
        : m_scene(scene)
        , m_meshes(meshes)
        , m_selection(selection)
        , m_camera(camera)
        , m_pointerDown(false)
        , m_pressX(0.0f)
        , m_pressY(0.0f)
        , m_viewportWidth(0)
        , m_viewportHeight(0)
        , m_textureId(0)
        , m_viewportHovered(false)
    {
    }

    void ScenePresenter::OnViewportResized(uint32_t width, uint32_t height)
    {
        m_viewportWidth = width;
        m_viewportHeight = height;
    }

    uint32_t ScenePresenter::GetViewportWidth() const
    {
        return m_viewportWidth;
    }

    uint32_t ScenePresenter::GetViewportHeight() const
    {
        return m_viewportHeight;
    }

    void ScenePresenter::BeginFrame()
    {
        m_viewportHovered = false;
    }

    void ScenePresenter::OnViewportHovered(bool hovered)
    {
        m_viewportHovered = hovered;
    }

    bool ScenePresenter::IsViewportHovered() const
    {
        return m_viewportHovered;
    }

    void ScenePresenter::SetTextureId(uint64_t textureId)
    {
        m_textureId = textureId;
    }

    uint64_t ScenePresenter::GetTextureId() const
    {
        return m_textureId;
    }

    void ScenePresenter::OnPointerPressed(float x, float y, bool altPressed)
    {
        if (altPressed)
        {
            return;
        }
        m_pointerDown = true;
        m_pressX = x;
        m_pressY = y;
    }

    void ScenePresenter::OnPointerReleased(float x, float y, bool ctrlPressed)
    {
        if (!m_pointerDown)
        {
            return;
        }
        m_pointerDown = false;

        // 1. 누른 곳에서 많이 움직였으면 드래그라서 픽킹하지 않는다
        float moveX = x - m_pressX;
        float moveY = y - m_pressY;
        float moved = std::sqrt(moveX * moveX + moveY * moveY);
        if (moved >= kClickMoveThreshold)
        {
            return;
        }

        // 2. 누른 위치로 픽킹 (뗀 위치보다 사용자가 노린 곳에 가깝다)
        Pick(m_pressX, m_pressY, ctrlPressed);
    }

    void ScenePresenter::Pick(float x, float y, bool ctrlPressed)
    {
        if (m_viewportWidth == 0 || m_viewportHeight == 0)
        {
            return;
        }

        // 1. 화면 점 → 월드 레이
        core::Ray ray = m_camera.ScreenPointToRay(x, y, static_cast<float>(m_viewportWidth),
                                                  static_cast<float>(m_viewportHeight));

        // 2. 가장 가까운 오브젝트
        scene::RaycastHit hit;
        bool found = m_scene.Raycast(ray, m_meshes, hit);

        // 3. 맞으면 선택 (Ctrl이면 추가 / 빼기), 빈 곳이면 선택 해제
        if (!found)
        {
            if (!ctrlPressed)
            {
                m_selection.Clear();
            }
            return;
        }

        if (ctrlPressed)
        {
            m_selection.Toggle(hit.id);
        }
        else
        {
            m_selection.Select(hit.id);
        }
    }
}
