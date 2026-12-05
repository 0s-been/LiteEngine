#include "Core/Log.h"

#include <cstdarg>
#include <cstdio>

namespace le::core
{
    // 로그 한 줄의 최대 길이. 넘으면 잘린다.
    const int kMaxLogLength = 1024;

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
    }
}
