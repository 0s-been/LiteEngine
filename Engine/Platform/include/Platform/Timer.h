#pragma once

namespace le::platform
{
    // 프레임 사이 시간(deltaTime)을 잰다.
    // [설계] 카메라 이동처럼 "초당 얼마"인 값은 deltaTime을 곱해야 프레임레이트와 상관없이 같은 속도가 된다.
    //        고해상도 타이머(QueryPerformanceCounter)는 Win32라서 src/ 안에만 둔다.
    class Timer
    {
    public:
        Timer();

        // 지난 Tick부터 지금까지 걸린 시간(초)을 돌려준다. 처음 부르면 0
        // [주의] 창을 끌고 있거나 디버거에서 멈췄다 오면 아주 큰 값이 나온다. 그러면 카메라가 순간이동하니까
        //        kMaxDeltaSeconds로 자른다.
        float Tick();

    private:
        long long m_frequency;     // 1초당 카운터 값
        long long m_lastCounter;
        bool m_started;
    };
}
