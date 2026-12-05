#pragma once

#include "Core/Math.h"

namespace le::renderer
{
    // 렌더러가 씬을 그릴 때 쓰는 카메라 데이터.
    // [설계] 카메라 "조작"(EditorCamera, M4)은 Editor가 하고, 렌더러는 이 값만 읽는다.
    //        Editor가 Renderer에서 알아도 되는 타입은 이것 하나뿐이다. (의존성 표)
    //        투영 행렬은 씬 뷰 텍스처 크기(종횡비)를 아는 렌더러가 직접 만든다.
    struct Camera
    {
        core::Mat4 view = core::Mat4::Identity();
        float verticalFovDegrees = 60.0f;
        float nearPlane = 0.1f;
        float farPlane = 1000.0f;
    };
}
