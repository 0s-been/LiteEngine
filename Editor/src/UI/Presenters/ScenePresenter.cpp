#include "Editor/UI/Presenters/ScenePresenter.h"

namespace le::editor
{
    ScenePresenter::ScenePresenter()
        : m_viewportWidth(0)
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
}
