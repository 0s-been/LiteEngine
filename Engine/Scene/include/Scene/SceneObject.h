#pragma once

#include "Scene/Light.h"
#include "Scene/Material.h"
#include "Scene/MeshLibrary.h"
#include "Scene/Transform.h"

#include <string>

namespace le::scene
{
    // 메시를 어떤 재질로 그릴지. 단순한 데이터 묶음이다
    // (M10에서 색 하나였던 color를 Material로 바꿨다)
    struct MeshRenderer
    {
        MeshId mesh;
        Material material;
        bool visible = true;
    };

    // 씬에 놓이는 오브젝트 하나.
    // [설계] 범용 컴포넌트 시스템은 만들지 않는다. 지금 필요한 데이터는 Transform과 MeshRenderer뿐이라서
    //        멤버로 바로 들고 있는 게 가장 읽기 쉽다. (01_Architecture.md 2절)
    //        Empty 오브젝트는 hasMeshRenderer가 false다.
    //        M17에서 빛(Light)을 같은 방식으로 추가했다. 빛 오브젝트는 메시 없이 hasLight만 true다
    struct SceneObject
    {
        std::string name;
        bool active = true;
        Transform transform;
        bool hasMeshRenderer = false;
        MeshRenderer meshRenderer;
        bool hasLight = false;
        Light light;
    };

    // 씬 뷰에서 빛 오브젝트를 클릭으로 고를 때 쓰는 구의 반지름 (렌더러가 그리는 빛 아이콘과 같은 크기)
    const float kLightIconRadius = 0.15f;
}
