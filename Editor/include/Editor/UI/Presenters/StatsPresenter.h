#pragma once

#include <cstdint>

namespace le::scene
{
    class Scene;
}

namespace le::editor
{
    // Stats 패널에 보여 줄 값
    struct StatsState
    {
        float fps;
        float frameMs;
        uint32_t objectCount;
        uint32_t drawCallCount;
    };

    // FPS, 프레임 시간, 오브젝트 수, 드로우콜 수를 모아서 Stats 패널에 넘긴다.
    // [설계] 구조 검증 시나리오 2: 새 패널 = Presenter + View 한 쌍 + EditorApp 등록 줄.
    //        Editor는 Renderer를 Camera만 알 수 있어서(의존성 표), 드로우콜 수와 프레임 시간은 App이 숫자로 넘겨 준다.
    class StatsPresenter
    {
    public:
        explicit StatsPresenter(const scene::Scene& scene);

        StatsPresenter(const StatsPresenter&) = delete;
        StatsPresenter& operator=(const StatsPresenter&) = delete;

        // 매 프레임 App이 부른다
        void OnFrame(float deltaTime, uint32_t drawCallCount);

        const StatsState& GetState() const;

    private:
        const scene::Scene& m_scene;
        StatsState m_state;

        // FPS는 매 프레임 바꾸면 숫자가 너무 빨리 바뀌어 읽을 수 없어서, 0.5초 동안 평균을 내서 보여 준다
        float m_accumulatedTime;
        uint32_t m_accumulatedFrames;
    };
}
