#pragma once

#include "Core/Log.h"

#include <cstdlib>

// 있을 수 없는 상태를 검사한다. 실패하면 조건, 파일, 줄, 메시지를 로그로 남기고 멈춘다.
// - Debug 빌드: 디버거에서 그 줄에 멈춘다 (__debugbreak)
// - Release 빌드: 프로그램을 끝낸다 (std::abort)
// [설계] 예외(throw)를 쓰지 않기로 해서(02_CodingRules 4절) 잘못된 상태는 여기서 바로 멈춘다.
// [주의] do { } while (0)으로 감싸야 if 문 뒤에 세미콜론을 붙여도 문법이 깨지지 않는다.
#ifdef _DEBUG
#define LE_ASSERT(condition, message)                                                       \
    do                                                                                      \
    {                                                                                       \
        if (!(condition))                                                                   \
        {                                                                                   \
            ::le::core::Log::Error("Assert 실패: %s (%s:%d) - %s",                           \
                                   #condition, __FILE__, __LINE__, message);                \
            __debugbreak();                                                                 \
        }                                                                                   \
    } while (0)
#else
#define LE_ASSERT(condition, message)                                                       \
    do                                                                                      \
    {                                                                                       \
        if (!(condition))                                                                   \
        {                                                                                   \
            ::le::core::Log::Error("Assert 실패: %s (%s:%d) - %s",                           \
                                   #condition, __FILE__, __LINE__, message);                \
            std::abort();                                                                   \
        }                                                                                   \
    } while (0)
#endif
