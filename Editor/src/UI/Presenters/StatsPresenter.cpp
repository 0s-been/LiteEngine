#include "Editor/UI/Presenters/StatsPresenter.h"

#include "Scene/Scene.h"

namespace le::editor
{
    // FPS를 다시 계산하는 간격(초)
    const float kFpsUpdateInterval = 0.5f;

    StatsPresenter::StatsPresenter(const scene::Scene& scene)
        : m_scene(scene)
        , m_state()
        , m_accumulatedTime(0.0f)
        , m_accumulatedFrames(0)
    {
    }

    void StatsPresenter::OnFrame(float deltaTime, uint32_t drawCallCount)
    {
        // 1. 시간과 프레임 수를 모으다가 0.5초가 넘으면 평균을 낸다
        m_accumulatedTime = m_accumulatedTime + deltaTime;
        m_accumulatedFrames = m_accumulatedFrames + 1;
        if (m_accumulatedTime >= kFpsUpdateInterval)
        {
            m_state.fps = static_cast<float>(m_accumulatedFrames) / m_accumulatedTime;
            m_state.frameMs = m_accumulatedTime * 1000.0f / static_cast<float>(m_accumulatedFrames);
            m_accumulatedTime = 0.0f;
            m_accumulatedFrames = 0;
        }

        // 2. 나머지는 지금 값 그대로
        m_state.objectCount = static_cast<uint32_t>(m_scene.GetObjectCount());
        m_state.drawCallCount = drawCallCount;
    }

    const StatsState& StatsPresenter::GetState() const
    {
        return m_state;
    }
}
