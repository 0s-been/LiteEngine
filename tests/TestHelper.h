#pragma once

#include <cstdio>

// 아주 작은 테스트 도우미. 외부 테스트 라이브러리 없이 "확인 → 실패하면 출력 → 마지막에 개수"만 한다.
// [설계] 테스트 대상이 많지 않아서 gtest 같은 라이브러리를 추가하는 것보다 이게 가볍다. (external/ 추가 없음)
namespace le::tests
{
    class TestCounter
    {
    public:
        TestCounter()
            : m_checkCount(0)
            , m_failCount(0)
        {
        }

        void Check(bool condition, const char* expression, const char* file, int line)
        {
            m_checkCount = m_checkCount + 1;
            if (!condition)
            {
                m_failCount = m_failCount + 1;
                std::printf("  [실패] %s (%s:%d)\n", expression, file, line);
            }
        }

        void BeginSection(const char* name)
        {
            std::printf("- %s\n", name);
        }

        // 프로그램 종료 코드로 쓴다: 전부 통과하면 0
        int Report() const
        {
            std::printf("\n확인 %d개 중 실패 %d개\n", m_checkCount, m_failCount);
            if (m_failCount == 0)
            {
                return 0;
            }
            return 1;
        }

    private:
        int m_checkCount;
        int m_failCount;
    };
}

// 실패했을 때 어떤 식이 몇 번째 줄에서 틀렸는지 같이 보여 주려고 매크로로 감쌌다
#define LE_CHECK(counter, expression) (counter).Check((expression), #expression, __FILE__, __LINE__)
