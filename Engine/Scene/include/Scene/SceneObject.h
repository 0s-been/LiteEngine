#pragma once

#include "Scene/MeshLibrary.h"
#include "Scene/Transform.h"

#include <string>

namespace le::scene
{
    struct Color
    {
        float r = 0.8f;
        float g = 0.8f;
        float b = 0.8f;
        float a = 1.0f;
    };

    // 메시를 어떤 색으로 그릴지. 단순한 데이터 묶음이다
    struct MeshRenderer
    {
        MeshId mesh;
        Color color;
        bool visible = true;
    };

    // 씬에 놓이는 오브젝트 하나.
    // [설계] 범용 컴포넌트 시스템은 만들지 않는다. 지금 필요한 데이터는 Transform과 MeshRenderer뿐이라서
    //        멤버로 바로 들고 있는 게 가장 읽기 쉽다. (01_Architecture.md 2절)
    //        Empty 오브젝트는 hasMeshRenderer가 false다.
    struct SceneObject
    {
        std::string name;
        bool active = true;
        Transform transform;
        bool hasMeshRenderer = false;
        MeshRenderer meshRenderer;
    };
}
