#include "Editor/UI/Presenters/RenderSettingsPresenter.h"

#include "Editor/Services/EditorCamera.h"
#include "Editor/Services/RenderSettingsStore.h"

#include "Core/Log.h"

namespace le::editor
{
    // 화면에 보여 줄 DebugView 이름. 순서는 DebugView enum과 같다
    static const char* kDebugViewNames[] = { "Final", "Depth" };
    static_assert(sizeof(kDebugViewNames) / sizeof(kDebugViewNames[0]) == static_cast<size_t>(renderer::DebugView::Count),
                  "DebugView를 추가하면 kDebugViewNames에도 이름을 추가해야 한다");

    RenderSettingsPresenter::RenderSettingsPresenter(RenderSettingsStore& store, EditorCamera& camera)
        : m_store(store)
        , m_camera(camera)
        , m_settings()
        , m_stats()
    {
        float farPlane = m_camera.GetFarPlane();
        m_store.Load(m_settings, farPlane);
        m_camera.SetFarPlane(farPlane);
    }

    const renderer::RenderSettings& RenderSettingsPresenter::GetSettings() const
    {
        return m_settings;
    }

    void RenderSettingsPresenter::SetStats(const renderer::RenderStats& stats)
    {
        m_stats = stats;
    }

    const renderer::RenderStats& RenderSettingsPresenter::GetStats() const
    {
        return m_stats;
    }

    int RenderSettingsPresenter::GetDebugViewCount() const
    {
        return static_cast<int>(renderer::DebugView::Count);
    }

    const char* RenderSettingsPresenter::GetDebugViewName(int index) const
    {
        if (index < 0 || index >= GetDebugViewCount())
        {
            return "";
        }
        return kDebugViewNames[index];
    }

    float RenderSettingsPresenter::GetFarPlane() const
    {
        return m_camera.GetFarPlane();
    }

    float RenderSettingsPresenter::GetMinFarPlane() const
    {
        return EditorCamera::GetMinFarPlane();
    }

    float RenderSettingsPresenter::GetMaxFarPlane() const
    {
        return EditorCamera::GetMaxFarPlane();
    }

    void RenderSettingsPresenter::OnFarPlaneChanged(float farPlane)
    {
        m_camera.SetFarPlane(farPlane);
    }

    void RenderSettingsPresenter::OnFarPlaneEditFinished()
    {
        SaveSettings();
    }

    void RenderSettingsPresenter::OnDebugViewChanged(int index)
    {
        if (index < 0 || index >= GetDebugViewCount())
        {
            return;
        }
        m_settings.debugView = static_cast<renderer::DebugView>(index);
        SaveSettings();
    }

    void RenderSettingsPresenter::OnFrustumCullingChanged(bool enabled)
    {
        m_settings.frustumCulling = enabled;
        SaveSettings();
    }

    void RenderSettingsPresenter::OnInstancingChanged(bool enabled)
    {
        m_settings.instancing = enabled;
        SaveSettings();
    }

    void RenderSettingsPresenter::OnSkyboxChanged(bool enabled)
    {
        m_settings.skybox = enabled;
        SaveSettings();
    }

    void RenderSettingsPresenter::OnResetClicked()
    {
        m_settings = renderer::RenderSettings();
        m_camera.SetFarPlane(EditorCamera::GetDefaultFarPlane());
        SaveSettings();
        core::Log::Info("렌더 설정을 기본값으로 되돌렸습니다");
    }

    void RenderSettingsPresenter::SaveSettings()
    {
        m_store.Save(m_settings, m_camera.GetFarPlane());
    }
}
