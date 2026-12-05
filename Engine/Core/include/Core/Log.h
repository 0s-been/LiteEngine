#pragma once

namespace le::core
{
    enum class LogLevel
    {
        Info,
        Warn,
        Error
    };

    // 레벨별 로그를 남긴다. printf와 같은 형식 문자열을 쓴다.
    // [설계] 프로젝트에서 유일하게 허용한 전역 접근 객체다. (CLAUDE.md 3절)
    //        로그는 모든 모듈이 어디서든 남겨야 해서, 생성자 주입으로 넘기면 모든 클래스 생성자가 지저분해진다.
    // TODO(M1): Console 패널이 생기면 ILogSink를 추가해서 출력 대상을 늘린다. 지금은 stdout으로만 출력한다.
    class Log
    {
    public:
        static void Info(const char* format, ...);
        static void Warn(const char* format, ...);
        static void Error(const char* format, ...);

    private:
        static void Write(LogLevel level, const char* message);
    };
}
