#pragma once

#include "Core/Log.h"

namespace le::core
{
    // 로그 한 줄을 받는 쪽. Log에 등록하면 로그가 남을 때마다 OnLog가 호출된다.
    // [설계] Core는 UI를 모르기 때문에, Console 패널처럼 바깥 모듈이 이 인터페이스를 구현해서 등록한다.
    class ILogSink
    {
    public:
        virtual ~ILogSink() = default;

        virtual void OnLog(LogLevel level, const char* message) = 0;
    };
}
