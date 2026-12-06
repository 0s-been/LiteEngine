#pragma once

#include <cstdint>

namespace le::renderer
{
    // sRGB(감마 2.2) 색 바이트 4개의 평균. 밉맵을 만들 때 2 x 2 픽셀을 하나로 줄이는 데 쓴다.
    // [설계] sRGB 값은 밝기에 비례하지 않아서(0.5 ≠ 절반 밝기) 그대로 평균 내면 밝은 곳과 어두운 곳이 섞일 때
    //        결과가 실제보다 어두워진다. 그래서 linear(밝기에 비례하는 값)로 바꿔서 평균 내고 다시 sRGB로 돌린다.
    //        셰이더의 SrgbToLinear와 같은 감마 2.2를 쓴다. TextureCache(알베도)와 SkyboxPass(하늘)가 같이 쓴다
    // [주의] 알파는 색이 아니라서 이 함수를 쓰지 않고 그냥 평균 낸다
    uint8_t AverageSrgb4(uint8_t a, uint8_t b, uint8_t c, uint8_t d);
}
