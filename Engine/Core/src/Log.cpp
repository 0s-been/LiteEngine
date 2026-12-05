#include "Core/Log.h"

#include "Core/ILogSink.h"

#include <cstdarg>
#include <cstdio>
#include <vector>

namespace le::core
{
    // 로그 한 줄의 최대 길이. 넘으면 잘린다.
    const int kMaxLogLength = 1024;

    // 등록된 sink 목록
    // [주의] 전역 변수 대신 함수 안 static으로 둔다. 다른 파일의 전역 객체 생성자에서 로그를 남겨도
    //        목록이 먼저 만들어져 있도록 하기 위해서다.
    static std::vector<ILogSink*>& GetSinks()
    {
        static std::vector<ILogSink*> s_sinks;
        return s_sinks;
    }

    void Log::AddSink(ILogSink* sink)
    {
        if (sink == nullptr)
        {
            return;
        }
        GetSinks().push_back(sink);
    }

    void Log::RemoveSink(ILogSink* sink)
    {
        std::vector<ILogSink*>& sinks = GetSinks();
        for (size_t i = 0; i < sinks.size(); ++i)
        {
            if (sinks[i] == sink)
            {
                sinks.erase(sinks.begin() + i);
                return;
            }
        }
    }

    void Log::Info(const char* format, ...)
    {
        // 1. 가변 인자를 형식 문자열에 맞춰 문자열로 만든다
        char buffer[kMaxLogLength];
        va_list args;
        va_start(args, format);
        vsnprintf(buffer, sizeof(buffer), format, args);
        va_end(args);

        // 2. 출력
        Write(LogLevel::Info, buffer);
    }

    void Log::Warn(const char* format, ...)
    {
        char buffer[kMaxLogLength];
        va_list args;
        va_start(args, format);
        vsnprintf(buffer, sizeof(buffer), format, args);
        va_end(args);

        Write(LogLevel::Warn, buffer);
    }

    void Log::Error(const char* format, ...)
    {
        char buffer[kMaxLogLength];
        va_list args;
        va_start(args, format);
        vsnprintf(buffer, sizeof(buffer), format, args);
        va_end(args);

        Write(LogLevel::Error, buffer);
    }

    void Log::Write(LogLevel level, const char* message)
    {
        // 1. 레벨에 맞는 머리말을 고른다
        const char* prefix = "";
        switch (level)
        {
        case LogLevel::Info:
            prefix = "[Info ] ";
            break;
        case LogLevel::Warn:
            prefix = "[Warn ] ";
            break;
        case LogLevel::Error:
            prefix = "[Error] ";
            break;
        }

        // 2. stdout에 출력한다
        // [주의] 크래시 직전 로그가 버퍼에 남아 사라지지 않도록 매번 flush 한다
        printf("%s%s\n", prefix, message);
        fflush(stdout);

        // 3. 등록된 sink에 전달한다 (Console 패널 등)
        std::vector<ILogSink*>& sinks = GetSinks();
        for (size_t i = 0; i < sinks.size(); ++i)
        {
            sinks[i]->OnLog(level, message);
        }
    }
}
