#include "Platform/Timer.h"

#include <windows.h>

namespace le::platform
{
    const float kMaxDeltaSeconds = 0.1f;

    Timer::Timer()
        : m_frequency(0)
        , m_lastCounter(0)
        , m_started(false)
    {
        LARGE_INTEGER frequency;
        QueryPerformanceFrequency(&frequency);
        m_frequency = frequency.QuadPart;
    }

    float Timer::Tick()
    {
        LARGE_INTEGER counter;
        QueryPerformanceCounter(&counter);

        // 1. 처음에는 기준만 잡는다
        if (!m_started)
        {
            m_lastCounter = counter.QuadPart;
            m_started = true;
            return 0.0f;
        }

        // 2. 지난번과의 차이를 초로 바꾼다
        long long elapsed = counter.QuadPart - m_lastCounter;
        m_lastCounter = counter.QuadPart;
        float seconds = static_cast<float>(static_cast<double>(elapsed) / static_cast<double>(m_frequency));

        if (seconds > kMaxDeltaSeconds)
        {
            seconds = kMaxDeltaSeconds;
        }
        return seconds;
    }
}
