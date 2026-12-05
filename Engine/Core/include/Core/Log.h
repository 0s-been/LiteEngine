#pragma once

namespace le::core
{
    class ILogSink;

    enum class LogLevel
    {
        Info,
        Warn,
        Error
    };

    // 레벨별 로그를 남긴다. printf와 같은 형식 문자열을 쓴다.
    // 로그는 항상 stdout에 출력되고, 등록된 ILogSink들에도 전달된다.
    // [설계] 프로젝트에서 유일하게 허용한 전역 접근 객체다. (CLAUDE.md 3절)
    //        로그는 모든 모듈이 어디서든 남겨야 해서, 생성자 주입으로 넘기면 모든 클래스 생성자가 지저분해진다.
    class Log
    {
    public:
        static void Info(const char* format, ...);
        static void Warn(const char* format, ...);
        static void Error(const char* format, ...);

        // [주의] 등록한 쪽이 파괴되기 전에 반드시 RemoveSink를 호출해야 한다.
        //        Log는 sink를 소유하지 않고 포인터만 들고 있다.
        static void AddSink(ILogSink* sink);
        static void RemoveSink(ILogSink* sink);

    private:
        static void Write(LogLevel level, const char* message);
    };
}
