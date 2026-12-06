#include "Editor/Services/ObjectActions.h"

#include "Editor/Services/Commands/CommandHistory.h"
#include "Editor/Services/Commands/ObjectCommands.h"
#include "Editor/Services/Commands/PropertyCommands.h"
#include "Editor/Services/Selection.h"

#include "Core/Log.h"
#include "Scene/MeshLibrary.h"
#include "Scene/Scene.h"

#include <cstdlib>
#include <memory>
#include <vector>

namespace le::editor
{
    // "Cube" → "Cube (1)", "Cube (1)" → "Cube (2)"
    static std::string MakeDuplicateName(const std::string& name)
    {
        // 1. 끝이 " (숫자)" 모양인지 본다
        size_t open = name.rfind(" (");
        bool endsWithNumber = false;
        if (open != std::string::npos && name.size() >= open + 4 && name[name.size() - 1] == ')')
        {
            endsWithNumber = true;
            for (size_t i = open + 2; i < name.size() - 1; ++i)
            {
                if (name[i] < '0' || name[i] > '9')
                {
                    endsWithNumber = false;
                    break;
                }
            }
        }

        // 2. 숫자가 있으면 1 올리고, 없으면 " (1)"을 붙인다
        if (endsWithNumber)
        {
            std::string numberText = name.substr(open + 2, name.size() - 1 - (open + 2));
            int number = std::atoi(numberText.c_str());
            return name.substr(0, open) + " (" + std::to_string(number + 1) + ")";
        }
        return name + " (1)";
    }

    static bool IsSameVec3(const core::Vec3& a, const core::Vec3& b)
    {
        return a.x == b.x && a.y == b.y && a.z == b.z;
    }

    ObjectActions::ObjectActions(scene::Scene& scene, const scene::MeshLibrary& meshes, Selection& selection,
                                 CommandHistory& history)
        : m_scene(scene)
        , m_meshes(meshes)
        , m_selection(selection)
        , m_history(history)
    {
    }

    void ObjectActions::CreatePrimitive(core::PrimitiveType type)
    {
        // 1. 도형 표에서 이름을 찾는다
        const char* name = "Object";
        const std::vector<core::PrimitiveInfo>& table = core::GetPrimitiveTable();
        for (size_t i = 0; i < table.size(); ++i)
        {
            if (table[i].type == type)
            {
                name = table[i].name;
                break;
            }
        }

        // 2. 메시를 가진 오브젝트 (메시는 MeshLibrary의 것을 MeshId로 공유)
        scene::SceneObject object;
        object.name = name;
        object.hasMeshRenderer = true;
        object.meshRenderer.mesh = m_meshes.GetPrimitiveMesh(type);

        std::string commandName = std::string("Create ") + name;
        CreateAndSelect(object, commandName.c_str());
    }

    void ObjectActions::CreateEmpty()
    {
        scene::SceneObject object;
        object.name = "Empty";
        object.hasMeshRenderer = false;
        CreateAndSelect(object, "Create Empty");
    }

    void ObjectActions::CreateLight(scene::LightType type)
    {
        scene::SceneObject object;
        object.name = (type == scene::LightType::Spot) ? "Spot Light" : "Point Light";
        object.hasLight = true;
        object.light.type = type;
        object.transform.SetPosition(core::Vec3(0.0f, 2.0f, 0.0f));
        if (type == scene::LightType::Spot)
        {
            // 스포트는 +Z 방향을 비춘다. X축으로 90도 돌리면 아래(-Y)를 본다
            object.transform.SetPosition(core::Vec3(0.0f, 3.0f, 0.0f));
            object.transform.SetRotation(core::Quat::FromEulerDegrees(core::Vec3(90.0f, 0.0f, 0.0f)));
            object.light.intensity = 10.0f;
            object.light.range = 10.0f;
        }
        std::string commandName = std::string("Create ") + object.name;
        CreateAndSelect(object, commandName.c_str());
    }

    void ObjectActions::CreateLightTest(int gridSize)
    {
        // 0. 격자 크기는 1 ~ 16 (16 x 16 = 256개 = 렌더러가 한 프레임에 계산하는 빛의 최대 개수)
        int lightGridSize = gridSize;
        if (lightGridSize < 1)
        {
            lightGridSize = 1;
        }
        if (lightGridSize > 16)
        {
            lightGridSize = 16;
        }
        const float kSpacing = 3.5f;

        // 1. 넓은 바닥 (Plane 기본 크기 10 x 10). 빛 격자보다 한 칸씩 더 크게
        std::vector<scene::SceneObject> objects;
        scene::SceneObject floor;
        floor.name = "Light Test Floor";
        floor.hasMeshRenderer = true;
        floor.meshRenderer.mesh = m_meshes.GetPrimitiveMesh(core::PrimitiveType::Plane);
        float floorScale = kSpacing * static_cast<float>(lightGridSize + 1) / 10.0f;
        floor.transform.SetScale(core::Vec3(floorScale, 1.0f, floorScale));
        floor.meshRenderer.material.baseColor = scene::Color{ 0.7f, 0.7f, 0.7f, 1.0f };
        floor.meshRenderer.material.roughness = 0.6f;
        objects.push_back(floor);

        // 2. 점광원 격자 (lightGridSize x lightGridSize). 색은 무지개 6가지를 돌려 쓴다
        //    빛이 많을 때의 비용을 보려고 일부러 많이 놓는다 (디퍼드 / 포워드+ 비교에도 쓴다)
        float start = -kSpacing * static_cast<float>(lightGridSize - 1) * 0.5f;
        scene::Color colors[6] = { scene::Color{ 1.0f, 0.3f, 0.3f, 1.0f }, scene::Color{ 1.0f, 0.7f, 0.2f, 1.0f },
                                   scene::Color{ 0.9f, 1.0f, 0.3f, 1.0f }, scene::Color{ 0.3f, 1.0f, 0.4f, 1.0f },
                                   scene::Color{ 0.3f, 0.6f, 1.0f, 1.0f }, scene::Color{ 0.8f, 0.4f, 1.0f, 1.0f } };
        int colorIndex = 0;
        for (int row = 0; row < lightGridSize; ++row)
        {
            for (int column = 0; column < lightGridSize; ++column)
            {
                scene::SceneObject lightObject;
                lightObject.name = "Light " + std::to_string(row * lightGridSize + column);
                lightObject.hasLight = true;
                lightObject.light.color = colors[colorIndex % 6];
                lightObject.light.intensity = 3.0f;
                lightObject.light.range = 4.0f;
                lightObject.transform.SetPosition(core::Vec3(start + kSpacing * static_cast<float>(column), 1.0f,
                                                             start + kSpacing * static_cast<float>(row)));
                objects.push_back(lightObject);
                colorIndex = colorIndex + 1;
            }
        }

        m_history.Execute(std::make_unique<CreateObjectCommand>(m_scene, objects, "Create Light Test"));
        core::Log::Info("Light Test: 점광원 %d개", lightGridSize * lightGridSize);
    }

    void ObjectActions::CreateMaterialTest()
    {
        // 1. 크기와 간격. 원점을 가운데로 두고 바닥 위에 놓는다
        const int kCount = 5;
        const float kSpacing = 1.25f;
        float start = -kSpacing * static_cast<float>(kCount - 1) * 0.5f;

        // 2. x(열)가 커질수록 metallic 0 → 1, z(행)가 커질수록 roughness 0.1 → 1
        //    색은 하나로 고정해서 metallic / roughness 차이만 보이게 한다
        std::vector<scene::SceneObject> objects;
        for (int row = 0; row < kCount; ++row)
        {
            for (int column = 0; column < kCount; ++column)
            {
                scene::SceneObject object;
                object.name = "Material Sphere";
                object.hasMeshRenderer = true;
                object.meshRenderer.mesh = m_meshes.GetPrimitiveMesh(core::PrimitiveType::Sphere);
                object.transform.SetPosition(core::Vec3(start + kSpacing * static_cast<float>(column), 0.5f,
                                                        start + kSpacing * static_cast<float>(row)));

                scene::Material& material = object.meshRenderer.material;
                material.baseColor = scene::Color{ 0.9f, 0.25f, 0.2f, 1.0f };
                material.metallic = static_cast<float>(column) / static_cast<float>(kCount - 1);
                material.roughness = 0.1f + 0.9f * static_cast<float>(row) / static_cast<float>(kCount - 1);
                objects.push_back(object);
            }
        }

        // 3. Test Grid처럼 한 번에 만들고 한 번에 되돌린다
        m_history.Execute(std::make_unique<CreateObjectCommand>(m_scene, objects, "Create Material Test"));
    }

    void ObjectActions::CreateTextureTest()
    {
        // 1. 무늬 세 가지를 x 방향으로 3칸 간격. 큐브는 뒤쪽(z = 3.5), 바닥 조각은 그 앞(z = 1.5)
        //    알베도와 노멀맵을 같은 무늬로 붙여서 줄눈 위치가 맞게 한다. 색은 흰색(텍스처 색 그대로)
        const float kSpacing = 3.0f;
        const char* names[3] = { "Tiles", "Bricks", "Bumps" };
        scene::AlbedoMap albedoMaps[3] = { scene::AlbedoMap::Tiles, scene::AlbedoMap::Bricks, scene::AlbedoMap::Bumps };
        scene::NormalMap normalMaps[3] = { scene::NormalMap::Tiles, scene::NormalMap::Bricks, scene::NormalMap::Bumps };

        std::vector<scene::SceneObject> objects;
        for (int i = 0; i < 3; ++i)
        {
            float x = kSpacing * static_cast<float>(i - 1);

            scene::SceneObject cube;
            cube.name = std::string(names[i]) + " Cube";
            cube.hasMeshRenderer = true;
            cube.meshRenderer.mesh = m_meshes.GetPrimitiveMesh(core::PrimitiveType::Cube);
            cube.transform.SetPosition(core::Vec3(x, 0.75f, 3.5f));
            cube.transform.SetScale(core::Vec3(1.5f, 1.5f, 1.5f));
            cube.meshRenderer.material.baseColor = scene::Color{ 1.0f, 1.0f, 1.0f, 1.0f };
            cube.meshRenderer.material.roughness = 0.6f;
            cube.meshRenderer.material.albedoMap = albedoMaps[i];
            cube.meshRenderer.material.normalMap = normalMaps[i];
            objects.push_back(cube);

            // 평면은 10 x 10에 UV가 1 단위마다 반복된다. 0.25배면 2.5 x 2.5에 무늬 10번
            // 바닥(y = 0)과 겹쳐서 깜빡이지 않게 조금 띄운다
            scene::SceneObject floor;
            floor.name = std::string(names[i]) + " Floor";
            floor.hasMeshRenderer = true;
            floor.meshRenderer.mesh = m_meshes.GetPrimitiveMesh(core::PrimitiveType::Plane);
            floor.transform.SetPosition(core::Vec3(x, 0.02f, 1.5f));
            floor.transform.SetScale(core::Vec3(0.25f, 1.0f, 0.25f));
            floor.meshRenderer.material = cube.meshRenderer.material;
            objects.push_back(floor);
        }

        m_history.Execute(std::make_unique<CreateObjectCommand>(m_scene, objects, "Create Texture Test"));
    }

    void ObjectActions::CreateTransparencyTest()
    {
        // 얇은 판(납작한 큐브) 3장을 카메라 쪽(z < 0)에 앞뒤로 조금씩 겹쳐 놓는다.
        // 뒤에서 앞 순서로 그려야 앞 판을 통해 뒤 판과 예제 오브젝트가 비친다
        const char* names[3] = { "Red Glass", "Green Glass", "Blue Glass" };
        scene::Color colors[3] = { scene::Color{ 0.95f, 0.25f, 0.20f, 0.45f },
                                   scene::Color{ 0.25f, 0.90f, 0.30f, 0.45f },
                                   scene::Color{ 0.20f, 0.45f, 0.95f, 0.45f } };

        std::vector<scene::SceneObject> objects;
        for (int i = 0; i < 3; ++i)
        {
            scene::SceneObject pane;
            pane.name = names[i];
            pane.hasMeshRenderer = true;
            pane.meshRenderer.mesh = m_meshes.GetPrimitiveMesh(core::PrimitiveType::Cube);
            pane.transform.SetPosition(core::Vec3(-1.2f + 1.2f * static_cast<float>(i), 1.0f,
                                                  -1.2f - 0.8f * static_cast<float>(i)));
            pane.transform.SetScale(core::Vec3(2.0f, 2.0f, 0.1f));
            pane.meshRenderer.material.baseColor = colors[i];
            pane.meshRenderer.material.roughness = 0.2f;
            objects.push_back(pane);
        }

        m_history.Execute(std::make_unique<CreateObjectCommand>(m_scene, objects, "Create Transparency Test"));
    }

    void ObjectActions::CreateTestGrid()
    {
        // 격자 크기와 간격. 원점을 가운데로 두고 바닥(y = 0) 위에 놓는다
        const int kGridSize = 10;
        const float kSpacing = 2.0f;
        float start = -kSpacing * static_cast<float>(kGridSize - 1) * 0.5f;

        std::vector<scene::SceneObject> objects;
        for (int row = 0; row < kGridSize; ++row)
        {
            for (int column = 0; column < kGridSize; ++column)
            {
                // 체크무늬로 큐브와 구를 번갈아 놓는다 (같은 도형이 50개씩 → 인스턴싱 묶음 2개)
                bool isCube = ((row + column) % 2 == 0);
                core::PrimitiveType type = isCube ? core::PrimitiveType::Cube : core::PrimitiveType::Sphere;

                scene::SceneObject object;
                object.name = isCube ? "Grid Cube" : "Grid Sphere";
                object.hasMeshRenderer = true;
                object.meshRenderer.mesh = m_meshes.GetPrimitiveMesh(type);
                object.transform.SetPosition(core::Vec3(start + kSpacing * static_cast<float>(column), 0.5f,
                                                        start + kSpacing * static_cast<float>(row)));

                // 위치에 따라 색을 조금씩 바꿔서 인스턴스마다 색이 다르게 들어가는지 볼 수 있게 한다
                scene::Color& color = object.meshRenderer.material.baseColor;
                color.r = 0.3f + 0.6f * static_cast<float>(column) / static_cast<float>(kGridSize - 1);
                color.g = 0.5f;
                color.b = 0.3f + 0.6f * static_cast<float>(row) / static_cast<float>(kGridSize - 1);
                objects.push_back(object);
            }
        }

        // 100개를 다 선택하면 하이라이트도 100번 그려서 결과를 보기 어렵다. 그래서 선택은 비운다
        m_history.Execute(std::make_unique<CreateObjectCommand>(m_scene, objects, "Create Test Grid"));
        m_selection.Clear();
        core::Log::Info("테스트 격자 생성: 오브젝트 %zu개", objects.size());
    }

    void ObjectActions::DuplicateSelected()
    {
        // 1. 선택된 오브젝트를 복사하고 이름을 바꾼다
        const std::vector<core::ObjectId>& selected = m_selection.GetSelected();
        std::vector<scene::SceneObject> copies;
        for (size_t i = 0; i < selected.size(); ++i)
        {
            const scene::SceneObject* source = m_scene.FindObject(selected[i]);
            if (source == nullptr)
            {
                continue;
            }

            scene::SceneObject copy = *source;
            copy.name = MakeDuplicateName(source->name);
            copies.push_back(copy);
        }
        if (copies.empty())
        {
            return;
        }

        // 2. Command로 만들고, 복제본들을 선택한다
        std::unique_ptr<CreateObjectCommand> command = std::make_unique<CreateObjectCommand>(m_scene, copies, "Duplicate");
        CreateObjectCommand* rawCommand = command.get(); // Execute 뒤에 ID를 읽으려고 잠깐 들고 있는다
        m_history.Execute(std::move(command));

        const std::vector<core::ObjectId>& createdIds = rawCommand->GetCreatedIds();
        m_selection.Clear();
        for (size_t i = 0; i < createdIds.size(); ++i)
        {
            m_selection.Toggle(createdIds[i]);
        }
        core::Log::Info("오브젝트 %zu개 복제", createdIds.size());
    }

    void ObjectActions::DeleteSelected()
    {
        // 선택 목록은 실제 삭제(FlushDestroyed) 때 Selection이 알아서 비운다
        const std::vector<core::ObjectId>& selected = m_selection.GetSelected();
        if (selected.empty())
        {
            return;
        }

        size_t count = selected.size();
        m_history.Execute(std::make_unique<DeleteObjectCommand>(m_scene, selected));
        core::Log::Info("오브젝트 %zu개 삭제", count);
    }

    void ObjectActions::Rename(core::ObjectId id, const std::string& newName)
    {
        if (newName.empty())
        {
            core::Log::Warn("이름은 비워 둘 수 없습니다");
            return;
        }

        const scene::SceneObject* object = m_scene.FindObject(id);
        if (object == nullptr || object->name == newName)
        {
            return;
        }
        m_history.Execute(std::make_unique<RenameCommand>(m_scene, id, object->name, newName));
    }

    void ObjectActions::SetActive(core::ObjectId id, bool active)
    {
        const scene::SceneObject* object = m_scene.FindObject(id);
        if (object == nullptr || object->active == active)
        {
            return;
        }
        m_history.Execute(std::make_unique<SetActiveCommand>(m_scene, id, object->active, active));
    }

    void ObjectActions::CommitTransform(core::ObjectId id, const scene::Transform& before, const scene::Transform& after)
    {
        // 클릭만 하고 값을 안 바꾼 경우는 기록하지 않는다
        bool samePosition = IsSameVec3(before.GetPosition(), after.GetPosition());
        bool sameRotation = core::IsSameRotation(before.GetRotation(), after.GetRotation());
        bool sameScale = IsSameVec3(before.GetScale(), after.GetScale());
        if (samePosition && sameRotation && sameScale)
        {
            return;
        }
        m_history.Execute(std::make_unique<SetTransformCommand>(m_scene, id, before, after));
    }

    void ObjectActions::CommitMaterial(core::ObjectId id, const scene::Material& before, const scene::Material& after)
    {
        if (scene::IsSameMaterial(before, after))
        {
            return;
        }
        m_history.Execute(std::make_unique<SetMaterialCommand>(m_scene, id, before, after));
    }

    void ObjectActions::CommitLight(core::ObjectId id, const scene::Light& before, const scene::Light& after)
    {
        if (scene::IsSameLight(before, after))
        {
            return;
        }
        m_history.Execute(std::make_unique<SetLightCommand>(m_scene, id, before, after));
    }

    void ObjectActions::NewScene()
    {
        m_scene.DestroyAllObjects();
        m_history.Clear();
        core::Log::Info("새 씬 (Undo 기록도 비웠습니다)");
    }

    void ObjectActions::CreateAndSelect(const scene::SceneObject& object, const char* commandName)
    {
        std::vector<scene::SceneObject> objects;
        objects.push_back(object);

        std::unique_ptr<CreateObjectCommand> command = std::make_unique<CreateObjectCommand>(m_scene, objects, commandName);
        CreateObjectCommand* rawCommand = command.get(); // Execute 뒤에 ID를 읽으려고 잠깐 들고 있는다
        m_history.Execute(std::move(command));

        m_selection.Select(rawCommand->GetCreatedIds()[0]);
        core::Log::Info("오브젝트 생성: %s", object.name.c_str());
    }
}
