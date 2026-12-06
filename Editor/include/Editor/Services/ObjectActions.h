#pragma once

#include "Core/ObjectId.h"
#include "Core/Primitives.h"
#include "Scene/SceneObject.h"
#include "Scene/Transform.h"

#include <string>

namespace le::scene
{
    class MeshLibrary;
    class Scene;
}

namespace le::editor
{
    class CommandHistory;
    class Selection;

    // 씬을 바꾸는 에디터 동작 모음. 모든 동작을 Command로 만들어 CommandHistory로 실행한다.
    // [설계] 메인 메뉴, Objects 우클릭 메뉴, 단축키, Inspector가 모두 이 클래스를 거친다.
    //        그래서 "씬을 바꾸는 조작은 Command로" 규칙을 지키는 곳이 여기 한 곳뿐이다.
    //        (M3에서는 Scene을 직접 고쳤고, M6에서 안쪽만 Command로 바꿨다. 부르는 쪽은 그대로다)
    class ObjectActions
    {
    public:
        ObjectActions(scene::Scene& scene, const scene::MeshLibrary& meshes, Selection& selection,
                      CommandHistory& history);

        ObjectActions(const ObjectActions&) = delete;
        ObjectActions& operator=(const ObjectActions&) = delete;

        // 원점에 만들고 새 오브젝트를 선택한다
        void CreatePrimitive(core::PrimitiveType type);
        void CreateEmpty();
        // 빛 오브젝트 (메시 없음). 위치는 바닥 조금 위, 스포트는 아래를 비춘다 (M17)
        void CreateLight(scene::LightType type);
        // 확인용: 바닥 위에 색이 다른 점광원을 gridSize x gridSize 격자로 놓는다 (다중 광원, M17)
        // 16이면 256개라서 렌더링 경로(포워드 / 디퍼드 / 포워드+) 비교용 스트레스 테스트로 쓴다 (M20)
        void CreateLightTest(int gridSize);
        // 컬링 / 인스턴싱 확인용: 큐브와 구를 10 x 10 격자로 100개 만든다. Command 하나라서 Undo 한 번에 사라진다
        void CreateTestGrid();
        // 확인용: 구 5x5. 가로로 metallic, 세로로 roughness가 커진다
        void CreateMaterialTest();
        // 확인용: 표면 텍스처 세 가지(타일, 벽돌, 돌기)를 큐브와 바닥 조각에 붙인다 (알베도 + 노멀맵, M14)
        void CreateTextureTest();
        // 확인용: 색이 다른 반투명 판 3장을 앞뒤로 겹쳐 놓는다 (알파 블렌딩, M15)
        void CreateTransparencyTest();
        // 선택된 오브젝트를 복제하고 복제본을 선택한다. 이름 뒤에 " (1)"이 붙는다
        void DuplicateSelected();
        void DeleteSelected();

        // 빈 이름은 받지 않는다
        void Rename(core::ObjectId id, const std::string& newName);
        void SetActive(core::ObjectId id, bool active);
        // Inspector 편집이 끝났을 때 한 번 부른다 (드래그 한 번 = Undo 한 번). 값이 같으면 기록하지 않는다
        void CommitTransform(core::ObjectId id, const scene::Transform& before, const scene::Transform& after);
        void CommitMaterial(core::ObjectId id, const scene::Material& before, const scene::Material& after);
        void CommitLight(core::ObjectId id, const scene::Light& before, const scene::Light& after);

        // 모든 오브젝트를 지운다. 되돌릴 수 없어서 Undo 이력도 비운다 (File > New Scene)
        void NewScene();

    private:
        void CreateAndSelect(const scene::SceneObject& object, const char* commandName);

        scene::Scene& m_scene;
        const scene::MeshLibrary& m_meshes;
        Selection& m_selection;
        CommandHistory& m_history;
    };
}
