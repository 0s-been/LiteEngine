#pragma once

#include "Core/ObjectId.h"
#include "Core/Primitives.h"

#include <string>

namespace le::scene
{
    class MeshLibrary;
    class Scene;
}

namespace le::editor
{
    class Selection;

    // 오브젝트를 만들고 / 지우고 / 이름을 바꾸는 에디터 동작 모음.
    // [설계] 메인 메뉴(Create, Edit)와 Objects 패널 우클릭 메뉴가 같은 동작을 한다.
    //        두 Presenter가 각자 Scene을 고치면 코드가 두 벌이 되니까 여기 한 곳에 모았다.
    // TODO(M6): 각 함수 안을 Command 실행(CommandHistory)으로 바꾼다. 부르는 쪽은 바뀌지 않는다.
    class ObjectActions
    {
    public:
        ObjectActions(scene::Scene& scene, const scene::MeshLibrary& meshes, Selection& selection);

        ObjectActions(const ObjectActions&) = delete;
        ObjectActions& operator=(const ObjectActions&) = delete;

        // 원점에 만들고 새 오브젝트를 선택한다
        core::ObjectId CreatePrimitive(core::PrimitiveType type);
        core::ObjectId CreateEmpty();

        void DeleteSelected();
        // 빈 이름은 받지 않는다. 바꿨으면 true
        bool Rename(core::ObjectId id, const std::string& newName);
        // 모든 오브젝트를 지운다 (File > New Scene)
        void NewScene();

    private:
        scene::Scene& m_scene;
        const scene::MeshLibrary& m_meshes;
        Selection& m_selection;
    };
}
