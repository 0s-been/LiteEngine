#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace le::renderer
{
    // 이미지 파일(PNG 등)을 읽어서 RGBA 8비트 픽셀로 바꾼다. Windows의 WIC를 쓴다.
    // [설계] 외부 이미지 라이브러리를 넣지 않으려고 OS에 있는 WIC를 썼다. 렌더러 안에서만 쓰는 도우미라 src/에 둔다
    // outPixels: 왼쪽 위부터 한 줄씩, 픽셀마다 R, G, B, A
    bool LoadImageRgba8(const std::wstring& filePath, uint32_t& outWidth, uint32_t& outHeight,
                        std::vector<uint8_t>& outPixels);
}
