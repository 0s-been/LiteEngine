// Command의 Execute → Undo → Redo 테스트 (03_Features.md F3 권장 완료 기준).
// Editor의 Services만 쓰고 UI(ImGui)는 쓰지 않는다.

#include "TestHelper.h"

#include "Editor/Services/Commands/CommandHistory.h"
#include "Editor/Services/Commands/ObjectCommands.h"
#include "Editor/Services/Commands/PropertyCommands.h"
#include "Editor/Services/ObjectActions.h"
#include "Editor/Services/Selection.h"

#include "Core/EventBus.h"
#include "Scene/MeshLibrary.h"
#include "Scene/Scene.h"

#include <memory>
#include <vector>

using namespace le;

// 테스트마다 새로 만드는 에디터 Model 묶음 (EditorApp의 조립을 작게 흉내 낸다)
struct TestWorld
{
    core::EventBus events;
    scene::MeshLibrary meshes;
    scene::Scene scene;
    editor::Selection selection;
    editor::CommandHistory history;
    editor::ObjectActions actions;

    TestWorld()
        : scene(events)
        , selection(events)
        , actions(scene, meshes, selection, history)
    {
        meshes.CreatePrimitiveMeshes();
    }

    // 프레임 끝 처리 흉내
    void EndFrame()
    {
        scene.FlushDestroyed();
    }
};

static void TestCreate(tests::TestCounter& counter)
{
    counter.BeginSection("Create: Undo하면 사라지고, Redo하면 같은 ID로 돌아온다");

    TestWorld world;
    world.actions.CreatePrimitive(core::PrimitiveType::Cube);
    core::ObjectId id = world.selection.GetSelected()[0];
    LE_CHECK(counter, world.scene.GetObjectCount() == 1);

    world.history.Undo();
    world.EndFrame();
    LE_CHECK(counter, world.scene.FindObject(id) == nullptr);
    LE_CHECK(counter, world.selection.GetCount() == 0); // 지워진 ID는 선택에서도 빠진다

    world.history.Redo();
    LE_CHECK(counter, world.scene.FindObject(id) != nullptr);
    LE_CHECK(counter, world.scene.FindObject(id)->name == "Cube");
}

static void TestDelete(tests::TestCounter& counter)
{
    counter.BeginSection("Delete: Undo하면 같은 ID, 같은 값, 같은 목록 위치");

    TestWorld world;
    world.actions.CreatePrimitive(core::PrimitiveType::Cube);
    world.actions.CreatePrimitive(core::PrimitiveType::Sphere);
    core::ObjectId sphere = world.selection.GetSelected()[0];
    world.actions.CreatePrimitive(core::PrimitiveType::Plane);

    // 구의 값을 바꿔 둔다
    scene::SceneObject* object = world.scene.FindObject(sphere);
    object->transform.SetPosition(core::Vec3(1.0f, 2.0f, 3.0f));
    object->meshRenderer.material.baseColor.r = 0.25f;
    object->meshRenderer.material.normalMap = scene::NormalMap::Bricks;

    world.selection.Select(sphere);
    world.actions.DeleteSelected();
    world.EndFrame();
    LE_CHECK(counter, world.scene.FindObject(sphere) == nullptr);

    world.history.Undo();
    const scene::SceneObject* restored = world.scene.FindObject(sphere);
    LE_CHECK(counter, restored != nullptr);
    if (restored != nullptr)
    {
        LE_CHECK(counter, restored->transform.GetPosition().y == 2.0f);
        LE_CHECK(counter, restored->meshRenderer.material.baseColor.r == 0.25f);
        LE_CHECK(counter, restored->meshRenderer.material.normalMap == scene::NormalMap::Bricks);
    }
    LE_CHECK(counter, world.scene.GetOrderIndex(sphere) == 1);

    // Redo하면 다시 지워진다
    world.history.Redo();
    world.EndFrame();
    LE_CHECK(counter, world.scene.FindObject(sphere) == nullptr);
}

static void TestDeleteUndoSameFrame(tests::TestCounter& counter)
{
    counter.BeginSection("Delete 후 같은 프레임에 Undo: 지울 표시만 취소된다");

    TestWorld world;
    world.actions.CreatePrimitive(core::PrimitiveType::Cube);
    core::ObjectId id = world.selection.GetSelected()[0];
    world.actions.DeleteSelected();
    world.history.Undo(); // FlushDestroyed 전에 되돌림
    world.EndFrame();
    LE_CHECK(counter, world.scene.FindObject(id) != nullptr);
    LE_CHECK(counter, world.scene.GetObjectCount() == 1);
}

static void TestDuplicate(tests::TestCounter& counter)
{
    counter.BeginSection("Duplicate: 이름에 (1), (2)가 붙고 Undo하면 복제본만 사라진다");

    TestWorld world;
    world.actions.CreatePrimitive(core::PrimitiveType::Cube);
    core::ObjectId original = world.selection.GetSelected()[0];

    world.actions.DuplicateSelected();
    core::ObjectId copy1 = world.selection.GetSelected()[0];
    LE_CHECK(counter, world.scene.FindObject(copy1)->name == "Cube (1)");

    world.actions.DuplicateSelected();
    core::ObjectId copy2 = world.selection.GetSelected()[0];
    LE_CHECK(counter, world.scene.FindObject(copy2)->name == "Cube (2)");

    world.history.Undo();
    world.EndFrame();
    LE_CHECK(counter, world.scene.FindObject(copy2) == nullptr);
    LE_CHECK(counter, world.scene.FindObject(copy1) != nullptr);
    LE_CHECK(counter, world.scene.FindObject(original) != nullptr);
}

static void TestPropertyCommands(tests::TestCounter& counter)
{
    counter.BeginSection("Rename / Transform / Color / Active: Execute -> Undo -> Redo");

    TestWorld world;
    world.actions.CreatePrimitive(core::PrimitiveType::Cube);
    core::ObjectId id = world.selection.GetSelected()[0];
    scene::SceneObject* object = world.scene.FindObject(id);

    // 1. 이름
    world.actions.Rename(id, "Box");
    LE_CHECK(counter, object->name == "Box");
    world.history.Undo();
    LE_CHECK(counter, object->name == "Cube");
    world.history.Redo();
    LE_CHECK(counter, object->name == "Box");

    // 2. 트랜스폼: Inspector처럼 "편집 전 값"을 들고 있다가 끝날 때 한 번 기록
    scene::Transform before = object->transform;
    object->transform.SetPosition(core::Vec3(0.0f, 1.0f, 0.0f)); // 드래그 중간 값
    object->transform.SetPosition(core::Vec3(0.0f, 2.0f, 0.0f)); // 드래그 마지막 값
    world.actions.CommitTransform(id, before, object->transform);
    world.history.Undo();
    LE_CHECK(counter, object->transform.GetPosition().y == 0.0f);
    world.history.Redo();
    LE_CHECK(counter, object->transform.GetPosition().y == 2.0f);

    // 값이 같으면 기록하지 않는다 (클릭만 하고 놓은 경우)
    world.actions.CommitTransform(id, object->transform, object->transform);
    world.history.Undo(); // 위의 Transform이 되돌려져야 한다
    LE_CHECK(counter, object->transform.GetPosition().y == 0.0f);
    world.history.Redo();

    // 3. 머티리얼 (색, Metallic, Roughness, 노멀맵을 한 번에 바꾸고 한 번에 되돌린다)
    scene::Material oldMaterial = object->meshRenderer.material;
    scene::Material newMaterial = oldMaterial;
    newMaterial.baseColor.g = 0.1f;
    newMaterial.metallic = 1.0f;
    newMaterial.roughness = 0.2f;
    newMaterial.normalMap = scene::NormalMap::Tiles;
    object->meshRenderer.material = newMaterial;
    world.actions.CommitMaterial(id, oldMaterial, newMaterial);
    world.history.Undo();
    LE_CHECK(counter, scene::IsSameMaterial(object->meshRenderer.material, oldMaterial));
    world.history.Redo();
    LE_CHECK(counter, scene::IsSameMaterial(object->meshRenderer.material, newMaterial));
    world.history.Undo();
    // 값이 같으면 기록하지 않는다 (기록했다면 새 실행이라 Redo가 비워진다)
    world.actions.CommitMaterial(id, oldMaterial, oldMaterial);
    LE_CHECK(counter, world.history.CanRedo());
    world.history.Redo();

    // 4. 활성
    world.actions.SetActive(id, false);
    LE_CHECK(counter, !object->active);
    world.history.Undo();
    LE_CHECK(counter, object->active);
}

static void TestHistoryRules(tests::TestCounter& counter)
{
    counter.BeginSection("CommandHistory: 새 실행은 Redo를 비우고, 100개까지만 남긴다");

    TestWorld world;
    world.actions.CreatePrimitive(core::PrimitiveType::Cube);
    world.history.Undo();
    LE_CHECK(counter, world.history.CanRedo());
    world.actions.CreateEmpty();
    LE_CHECK(counter, !world.history.CanRedo());

    for (int i = 0; i < 150; ++i)
    {
        world.actions.CreateEmpty();
    }
    int undoCount = 0;
    while (world.history.CanUndo())
    {
        world.history.Undo();
        undoCount = undoCount + 1;
    }
    LE_CHECK(counter, undoCount == 100);

    // New Scene은 이력을 비운다
    world.history.Redo();
    world.actions.NewScene();
    LE_CHECK(counter, !world.history.CanUndo());
    LE_CHECK(counter, !world.history.CanRedo());
}

// 빛 오브젝트: 만들기 / 편집 / Undo / 복제 (M17)
static void TestLightCommands(tests::TestCounter& counter)
{
    counter.BeginSection("빛: 만들기, 편집 Undo / Redo, 복제");

    TestWorld world;
    world.actions.CreateLight(scene::LightType::Spot);
    core::ObjectId id = world.selection.GetSelected()[0];
    scene::SceneObject* object = world.scene.FindObject(id);
    LE_CHECK(counter, object != nullptr);
    if (object == nullptr)
    {
        return;
    }
    LE_CHECK(counter, object->hasLight && !object->hasMeshRenderer);
    LE_CHECK(counter, object->light.type == scene::LightType::Spot);

    // 1. 편집 → Undo → Redo
    scene::Light oldLight = object->light;
    scene::Light newLight = oldLight;
    newLight.type = scene::LightType::Point;
    newLight.intensity = 7.5f;
    newLight.color.g = 0.2f;
    object->light = newLight;
    world.actions.CommitLight(id, oldLight, newLight);
    world.history.Undo();
    LE_CHECK(counter, scene::IsSameLight(object->light, oldLight));
    world.history.Redo();
    LE_CHECK(counter, scene::IsSameLight(object->light, newLight));

    // 2. 복제하면 빛 값도 같이 복사된다
    world.actions.DuplicateSelected();
    core::ObjectId copyId = world.selection.GetSelected()[0];
    const scene::SceneObject* copy = world.scene.FindObject(copyId);
    LE_CHECK(counter, copy != nullptr && copyId != id);
    LE_CHECK(counter, copy != nullptr && copy->hasLight && scene::IsSameLight(copy->light, newLight));
}

int main()
{
    tests::TestCounter counter;
    TestCreate(counter);
    TestDelete(counter);
    TestDeleteUndoSameFrame(counter);
    TestDuplicate(counter);
    TestPropertyCommands(counter);
    TestHistoryRules(counter);
    TestLightCommands(counter);
    return counter.Report();
}
