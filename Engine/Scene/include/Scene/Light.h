#pragma once

#include "Scene/Material.h"

namespace le::scene
{
    // 오브젝트에 붙는 빛의 종류 (M17). 해 같은 방향광은 씬에 하나라서 Render Settings에서 정하고,
    // 여기 있는 빛은 위치가 있는 빛만이다
    enum class LightType
    {
        Point,  // 한 점에서 모든 방향으로 (전구)
        Spot,   // 한 점에서 원뿔 방향으로 (손전등). 방향은 오브젝트의 앞쪽(+Z)
        Count
    };

    // UI에 보여 줄 이름 ("Point", "Spot")
    const char* GetLightTypeName(LightType type);

    // 빛 하나의 값. 위치와 방향은 오브젝트의 Transform을 쓴다
    // [설계] MeshRenderer처럼 SceneObject의 멤버로 둔다. 범용 컴포넌트 시스템은 만들지 않는다
    struct Light
    {
        LightType type = LightType::Point;
        Color color = Color{ 1.0f, 1.0f, 1.0f, 1.0f };
        float intensity = 4.0f;         // 밝기 배율 (방향광의 1과 비슷한 밝기가 되는 거리: 약 2)
        float range = 8.0f;             // 이 거리에서 빛이 0이 된다 (멀리 있는 픽셀은 계산하지 않아도 되게)
        float spotInnerDegrees = 15.0f; // 원뿔 중심에서 이 각도까지는 100%
        float spotOuterDegrees = 30.0f; // 이 각도에서 0%. 사이는 부드럽게 줄어든다
    };

    // 모든 값이 같은지 (Undo 기록을 할지 정할 때 쓴다)
    bool IsSameLight(const Light& a, const Light& b);
}
