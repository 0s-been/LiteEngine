#include "SrgbAverage.h"

#include <cmath>

namespace le::renderer
{
    const float kGamma = 2.2f;

    // 바이트(0 ~ 255) → linear(0 ~ 1). pow를 픽셀마다 부르면 큰 하늘 텍스처에서 느려서 256칸 표를 한 번만 만든다
    static float SrgbByteToLinear(uint8_t value)
    {
        static float s_table[256];
        static bool s_tableReady = false;
        if (!s_tableReady)
        {
            for (int i = 0; i < 256; ++i)
            {
                s_table[i] = std::pow(static_cast<float>(i) / 255.0f, kGamma);
            }
            s_tableReady = true;
        }
        return s_table[value];
    }

    // linear(0 ~ 1) → 바이트(0 ~ 255), 반올림
    static uint8_t LinearToSrgbByte(float value)
    {
        if (value <= 0.0f)
        {
            return 0;
        }
        if (value >= 1.0f)
        {
            return 255;
        }
        float srgb = std::pow(value, 1.0f / kGamma);
        return static_cast<uint8_t>(srgb * 255.0f + 0.5f);
    }

    uint8_t AverageSrgb4(uint8_t a, uint8_t b, uint8_t c, uint8_t d)
    {
        // 1. linear로 바꿔서 더한다
        float sum = SrgbByteToLinear(a) + SrgbByteToLinear(b) + SrgbByteToLinear(c) + SrgbByteToLinear(d);
        // 2. 평균을 다시 sRGB로
        return LinearToSrgbByte(sum * 0.25f);
    }
}
