// Core + Scene만 링크하는 콘솔 테스트.
// [설계] 구조 검증 시나리오 3(01_Architecture.md 8절): DX12, Win32, ImGui 없이 빌드되는지 확인하는 것도 목적이다.
//        그래서 이 파일은 Core / Scene 헤더만 include 한다.

#include "TestHelper.h"

#include "Core/EventBus.h"
#include "Core/Frustum.h"
#include "Core/Intersect.h"
#include "Core/Math.h"
#include "Core/Primitives.h"
#include "Scene/MeshLibrary.h"
#include "Scene/Scene.h"

#include <cmath>
#include <cstdio>

using namespace le;

static scene::SceneObject MakeMeshObject(const scene::MeshLibrary& meshes, core::PrimitiveType type, const char* name,
                                         const core::Vec3& position)
{
    scene::SceneObject object;
    object.name = name;
    object.hasMeshRenderer = true;
    object.meshRenderer.mesh = meshes.GetPrimitiveMesh(type);
    object.transform.SetPosition(position);
    return object;
}

static void TestObjectId(tests::TestCounter& counter)
{
    counter.BeginSection("ObjectId: 지운 ID로 찾으면 nullptr, 칸을 다시 써도 예전 ID는 nullptr");

    core::EventBus events;
    scene::Scene scene(events);

    scene::SceneObject object;
    object.name = "A";
    core::ObjectId first = scene.CreateObject(object);
    LE_CHECK(counter, scene.FindObject(first) != nullptr);

    // 1. 지울 표시만 했을 때는 아직 찾을 수 있다 (프레임 끝까지)
    scene.DestroyObject(first);
    LE_CHECK(counter, scene.FindObject(first) != nullptr);
    LE_CHECK(counter, scene.IsPendingDestroy(first));

    // 2. FlushDestroyed 뒤에는 없다
    scene.FlushDestroyed();
    LE_CHECK(counter, scene.FindObject(first) == nullptr);

    // 3. 같은 칸을 새 오브젝트가 써도 예전 ID는 여전히 없음
    object.name = "B";
    core::ObjectId second = scene.CreateObject(object);
    LE_CHECK(counter, second.index == first.index);
    LE_CHECK(counter, second.generation != first.generation);
    LE_CHECK(counter, scene.FindObject(first) == nullptr);
    LE_CHECK(counter, scene.FindObject(second)->name == "B");
}

static void TestRestore(tests::TestCounter& counter)
{
    counter.BeginSection("RestoreObject: 같은 ID, 같은 목록 위치로 되살아난다");

    core::EventBus events;
    scene::Scene scene(events);

    scene::SceneObject object;
    object.name = "A";
    core::ObjectId a = scene.CreateObject(object);
    object.name = "B";
    core::ObjectId b = scene.CreateObject(object);
    object.name = "C";
    scene.CreateObject(object);

    // B를 지우고 되살린다
    scene::SceneObject snapshot = *scene.FindObject(b);
    int orderIndex = scene.GetOrderIndex(b);
    scene.DestroyObject(b);
    scene.FlushDestroyed();
    LE_CHECK(counter, scene.FindObject(b) == nullptr);

    bool restored = scene.RestoreObject(b, snapshot, orderIndex);
    LE_CHECK(counter, restored);
    LE_CHECK(counter, scene.FindObject(b) != nullptr);
    LE_CHECK(counter, scene.FindObject(b)->name == "B");
    LE_CHECK(counter, scene.GetOrderIndex(b) == 1);
    LE_CHECK(counter, scene.GetOrderIndex(a) == 0);

    // 살아 있는 오브젝트 자리에는 되살릴 수 없다
    LE_CHECK(counter, !scene.RestoreObject(a, snapshot, 0));
}

static void TestEventBus(tests::TestCounter& counter)
{
    counter.BeginSection("EventBus: 구독한 종류만 받고, 구독을 끊으면 안 받는다");

    core::EventBus events;
    int createdCount = 0;
    uint32_t subscription = events.Subscribe(core::EventType::ObjectCreated,
        [&createdCount](const core::Event&) { createdCount = createdCount + 1; });

    events.Publish(core::EventType::ObjectCreated);
    events.Publish(core::EventType::SelectionChanged);
    LE_CHECK(counter, createdCount == 1);

    events.Unsubscribe(subscription);
    events.Publish(core::EventType::ObjectCreated);
    LE_CHECK(counter, createdCount == 1);
}

static void TestRaycast(tests::TestCounter& counter)
{
    counter.BeginSection("Raycast: 가장 앞의 것, 구의 AABB 모서리, 회전 + 비균일 스케일");

    core::EventBus events;
    scene::MeshLibrary meshes;
    meshes.CreatePrimitiveMeshes();
    scene::Scene scene(events);

    // 1. z = 0 큐브와 z = 3 큐브. -z에서 +z로 쏘면 앞(z = 0)이 맞아야 한다
    core::ObjectId front = scene.CreateObject(MakeMeshObject(meshes, core::PrimitiveType::Cube, "Front", core::Vec3(0.0f, 0.0f, 0.0f)));
    core::ObjectId back = scene.CreateObject(MakeMeshObject(meshes, core::PrimitiveType::Cube, "Back", core::Vec3(0.0f, 0.0f, 3.0f)));

    core::Ray ray;
    ray.origin = core::Vec3(0.0f, 0.0f, -10.0f);
    ray.direction = core::Vec3(0.0f, 0.0f, 1.0f);
    scene::RaycastHit hit;
    LE_CHECK(counter, scene.Raycast(ray, meshes, hit));
    LE_CHECK(counter, hit.id == front);
    LE_CHECK(counter, std::fabs(hit.t - 9.5f) < 0.001f); // 큐브 앞면은 z = -0.5

    // 앞 큐브를 끄면 뒤 큐브가 맞는다
    scene.FindObject(front)->active = false;
    LE_CHECK(counter, scene.Raycast(ray, meshes, hit));
    LE_CHECK(counter, hit.id == back);
    scene.DestroyObject(front);
    scene.DestroyObject(back);
    scene.FlushDestroyed();

    // 2. 반지름 0.5 구의 AABB 모서리 근처 (구 바깥, 상자 안)는 안 맞아야 한다
    scene.CreateObject(MakeMeshObject(meshes, core::PrimitiveType::Sphere, "Sphere", core::Vec3(0.0f, 0.0f, 0.0f)));
    ray.origin = core::Vec3(0.45f, 0.45f, -10.0f);
    LE_CHECK(counter, !scene.Raycast(ray, meshes, hit));
    ray.origin = core::Vec3(0.0f, 0.0f, -10.0f);
    LE_CHECK(counter, scene.Raycast(ray, meshes, hit));
    LE_CHECK(counter, std::fabs(hit.t - 9.5f) < 0.01f);
    scene.DestroyAllObjects();
    scene.FlushDestroyed();

    // 3. Y축 45도 회전 + 스케일 (3, 1, 1) 큐브. 긴 축이 월드 (0.707, 0, -0.707) 방향으로 눕는다
    //    위에서 아래로 쏜다. 월드 AABB(x, z 모두 -1.414 ~ 1.414) 안이지만 실제 상자 밖인 점은 안 맞아야 한다
    scene::SceneObject rotated = MakeMeshObject(meshes, core::PrimitiveType::Cube, "Rotated", core::Vec3(0.0f, 0.0f, 0.0f));
    rotated.transform.SetRotation(core::Quat::FromEulerDegrees(core::Vec3(0.0f, 45.0f, 0.0f)));
    rotated.transform.SetScale(core::Vec3(3.0f, 1.0f, 1.0f));
    scene.CreateObject(rotated);

    ray.direction = core::Vec3(0.0f, -1.0f, 0.0f);
    ray.origin = core::Vec3(1.0f, 10.0f, -1.0f);    // 긴 축 위, 끝에서 조금 안쪽 -> 맞음
    LE_CHECK(counter, scene.Raycast(ray, meshes, hit));
    LE_CHECK(counter, std::fabs(hit.t - 9.5f) < 0.001f); // 윗면 y = 0.5
    ray.origin = core::Vec3(1.2f, 10.0f, 1.2f);     // AABB 안이지만 짧은 축 방향으로 1.7만큼 떨어짐 -> 안 맞음
    LE_CHECK(counter, !scene.Raycast(ray, meshes, hit));
    scene.DestroyAllObjects();
    scene.FlushDestroyed();

    // 4. Plane은 위쪽만 앞면이다. 위에서 쏘면 맞고, 아래에서 쏘면(뒷면, 화면에 안 그려짐) 안 맞아야 한다
    scene.CreateObject(MakeMeshObject(meshes, core::PrimitiveType::Plane, "Plane", core::Vec3(0.0f, 0.0f, 0.0f)));
    ray.origin = core::Vec3(0.1f, 5.0f, 0.1f);
    ray.direction = core::Vec3(0.0f, -1.0f, 0.0f);
    LE_CHECK(counter, scene.Raycast(ray, meshes, hit));
    ray.origin = core::Vec3(0.1f, -5.0f, 0.1f);
    ray.direction = core::Vec3(0.0f, 1.0f, 0.0f);
    LE_CHECK(counter, !scene.Raycast(ray, meshes, hit));
}

// 삼각형 하나: frontFaceOnly를 끄면 양쪽 다 맞고, 켜면 앞면 쪽에서만 맞는다
static void TestRayTriangleFace(tests::TestCounter& counter)
{
    counter.BeginSection("레이-삼각형: 앞면 / 뒷면 구분");

    // cross(b - a, c - a) = (0, 0, -1) 방향이 앞면 법선 (-z 쪽에서 보면 시계 방향)
    core::Vec3 a(0.0f, 0.0f, 0.0f);
    core::Vec3 b(0.0f, 1.0f, 0.0f);
    core::Vec3 c(1.0f, 0.0f, 0.0f);
    LE_CHECK(counter, core::Dot(core::Cross(b - a, c - a), core::Vec3(0.0f, 0.0f, -1.0f)) > 0.0f);

    core::Ray fromFront;
    fromFront.origin = core::Vec3(0.2f, 0.2f, -5.0f);
    fromFront.direction = core::Vec3(0.0f, 0.0f, 1.0f);
    core::Ray fromBack;
    fromBack.origin = core::Vec3(0.2f, 0.2f, 5.0f);
    fromBack.direction = core::Vec3(0.0f, 0.0f, -1.0f);

    float t = 0.0f;
    LE_CHECK(counter, core::IntersectRayTriangle(fromFront, a, b, c, false, t));
    LE_CHECK(counter, core::IntersectRayTriangle(fromBack, a, b, c, false, t));
    LE_CHECK(counter, core::IntersectRayTriangle(fromFront, a, b, c, true, t));
    LE_CHECK(counter, std::fabs(t - 5.0f) < 0.001f);
    LE_CHECK(counter, !core::IntersectRayTriangle(fromBack, a, b, c, true, t));
}

// 모든 기본 도형의 삼각형이 바깥을 앞면으로 하는지 (CW 앞면 = cross(b - a, c - a)가 바깥 방향)
// 원점이 중심인 볼록한 도형이라서 "삼각형 중심에서 바깥 방향"을 중심 위치로 판단할 수 있다 (Plane은 위쪽)
static void TestPrimitiveWinding(tests::TestCounter& counter)
{
    counter.BeginSection("기본 도형: 모든 삼각형의 앞면이 바깥을 본다");

    const std::vector<core::PrimitiveInfo>& table = core::GetPrimitiveTable();
    for (size_t t = 0; t < table.size(); ++t)
    {
        core::MeshData mesh = table[t].create();
        int wrongCount = 0;
        for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3)
        {
            core::Vec3 a = mesh.vertices[mesh.indices[i + 0]].position;
            core::Vec3 b = mesh.vertices[mesh.indices[i + 1]].position;
            core::Vec3 c = mesh.vertices[mesh.indices[i + 2]].position;
            core::Vec3 normal = core::Cross(b - a, c - a);
            if (core::Length(normal) < 0.000001f)
            {
                continue; // 구의 극점처럼 넓이가 0인 삼각형
            }

            core::Vec3 center = (a + b + c) * (1.0f / 3.0f);
            if (table[t].type == core::PrimitiveType::Plane)
            {
                center = core::Vec3(0.0f, 1.0f, 0.0f);
            }
            if (core::Dot(normal, center) <= 0.0f)
            {
                wrongCount = wrongCount + 1;
            }
        }
        if (wrongCount != 0)
        {
            std::printf("  %s: 뒤집힌 삼각형 %d개\n", table[t].name, wrongCount);
        }
        LE_CHECK(counter, wrongCount == 0);
    }
}

// 모든 기본 도형의 tangent가 길이 1이고 노멀과 수직인지,
// cross(normal, tangent)가 삼각형에서 v가 커지는 방향과 같은 쪽인지 (노멀맵의 초록이 뒤집히지 않는지)
static void TestPrimitiveTangents(tests::TestCounter& counter)
{
    counter.BeginSection("기본 도형: tangent가 노멀과 수직이고 UV 방향과 맞는다");

    const std::vector<core::PrimitiveInfo>& table = core::GetPrimitiveTable();
    for (size_t t = 0; t < table.size(); ++t)
    {
        core::MeshData mesh = table[t].create();

        // 1. 정점마다: 길이 1, 노멀과 수직
        int badVertexCount = 0;
        for (size_t i = 0; i < mesh.vertices.size(); ++i)
        {
            const core::Vertex& vertex = mesh.vertices[i];
            float length = core::Length(vertex.tangent);
            float dot = core::Dot(vertex.normal, vertex.tangent);
            if (length < 0.999f || length > 1.001f || dot > 0.001f || dot < -0.001f)
            {
                badVertexCount = badVertexCount + 1;
            }
        }

        // 2. 삼각형마다: UV로 구한 "v가 커지는 방향"과 cross(normal, tangent)가 같은 쪽인지
        //    e1 = du1 * dPdu + dv1 * dPdv, e2 = du2 * dPdu + dv2 * dPdv 를 dPdv에 대해 푼다
        int badTriangleCount = 0;
        for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3)
        {
            const core::Vertex& a = mesh.vertices[mesh.indices[i + 0]];
            const core::Vertex& b = mesh.vertices[mesh.indices[i + 1]];
            const core::Vertex& c = mesh.vertices[mesh.indices[i + 2]];
            core::Vec3 e1 = b.position - a.position;
            core::Vec3 e2 = c.position - a.position;
            float du1 = b.uv.x - a.uv.x;
            float dv1 = b.uv.y - a.uv.y;
            float du2 = c.uv.x - a.uv.x;
            float dv2 = c.uv.y - a.uv.y;
            float determinant = du1 * dv2 - du2 * dv1;
            if (determinant < 0.000001f && determinant > -0.000001f)
            {
                continue; // 구의 극점처럼 UV 넓이가 0인 삼각형
            }
            core::Vec3 dPdv = (e2 * du1 - e1 * du2) * (1.0f / determinant);
            core::Vec3 bitangent = core::Cross(a.normal, a.tangent);
            if (core::Dot(dPdv, bitangent) <= 0.0f)
            {
                badTriangleCount = badTriangleCount + 1;
            }
        }

        if (badVertexCount != 0 || badTriangleCount != 0)
        {
            std::printf("  %s: 잘못된 정점 %d개, 방향이 뒤집힌 삼각형 %d개\n", table[t].name, badVertexCount,
                        badTriangleCount);
        }
        LE_CHECK(counter, badVertexCount == 0);
        LE_CHECK(counter, badTriangleCount == 0);
    }
}

static core::AABB MakeBox(const core::Vec3& center, float halfSize)
{
    core::AABB box;
    box.min = core::Vec3(center.x - halfSize, center.y - halfSize, center.z - halfSize);
    box.max = core::Vec3(center.x + halfSize, center.y + halfSize, center.z + halfSize);
    return box;
}

static void TestFrustum(tests::TestCounter& counter)
{
    counter.BeginSection("Frustum: 앞 / 뒤 / 옆 / 너무 먼 상자, 경계에 걸친 상자");

    // 원점에서 +z를 보는 카메라, 세로 시야 60도, 종횡비 1, near 0.1, far 100
    core::Mat4 view = core::Mat4::LookAtLH(core::Vec3(0.0f, 0.0f, 0.0f), core::Vec3(0.0f, 0.0f, 1.0f),
                                           core::Vec3(0.0f, 1.0f, 0.0f));
    core::Mat4 projection = core::Mat4::PerspectiveFovLH(core::ToRadians(60.0f), 1.0f, 0.1f, 100.0f);
    core::Frustum frustum = core::Frustum::FromViewProjection(view * projection);

    LE_CHECK(counter, core::IsAABBInFrustum(frustum, MakeBox(core::Vec3(0.0f, 0.0f, 10.0f), 0.5f)));    // 앞
    LE_CHECK(counter, !core::IsAABBInFrustum(frustum, MakeBox(core::Vec3(0.0f, 0.0f, -10.0f), 0.5f)));  // 뒤
    LE_CHECK(counter, !core::IsAABBInFrustum(frustum, MakeBox(core::Vec3(20.0f, 0.0f, 10.0f), 0.5f)));  // 오른쪽 밖
    LE_CHECK(counter, !core::IsAABBInFrustum(frustum, MakeBox(core::Vec3(-20.0f, 0.0f, 10.0f), 0.5f))); // 왼쪽 밖
    LE_CHECK(counter, !core::IsAABBInFrustum(frustum, MakeBox(core::Vec3(0.0f, 20.0f, 10.0f), 0.5f)));  // 위 밖
    LE_CHECK(counter, !core::IsAABBInFrustum(frustum, MakeBox(core::Vec3(0.0f, 0.0f, 150.0f), 0.5f)));  // far 밖

    // 시야 60도면 z = 10에서 화면 가장자리는 x = 10 * tan(30도) ≈ 5.77. 가장자리에 걸친 상자는 보여야 한다
    LE_CHECK(counter, core::IsAABBInFrustum(frustum, MakeBox(core::Vec3(6.0f, 0.0f, 10.0f), 0.5f)));
    LE_CHECK(counter, !core::IsAABBInFrustum(frustum, MakeBox(core::Vec3(7.0f, 0.0f, 10.0f), 0.5f)));
    // 카메라를 감싸는 큰 상자(바닥 평면 같은 것)는 보여야 한다
    LE_CHECK(counter, core::IsAABBInFrustum(frustum, MakeBox(core::Vec3(0.0f, 0.0f, 0.0f), 5.0f)));
}

static void TestOrthographic(tests::TestCounter& counter)
{
    counter.BeginSection("OrthographicOffCenterLH: 상자 모서리가 clip 공간 끝(-1 ~ 1, 0 ~ 1)으로 간다");

    core::Mat4 ortho = core::Mat4::OrthographicOffCenterLH(-2.0f, 4.0f, -1.0f, 3.0f, 1.0f, 11.0f);
    core::Vec3 minCorner = core::TransformPoint(core::Vec3(-2.0f, -1.0f, 1.0f), ortho);
    core::Vec3 maxCorner = core::TransformPoint(core::Vec3(4.0f, 3.0f, 11.0f), ortho);
    LE_CHECK(counter, std::fabs(minCorner.x + 1.0f) < 0.0001f && std::fabs(minCorner.y + 1.0f) < 0.0001f);
    LE_CHECK(counter, std::fabs(minCorner.z) < 0.0001f);
    LE_CHECK(counter, std::fabs(maxCorner.x - 1.0f) < 0.0001f && std::fabs(maxCorner.y - 1.0f) < 0.0001f);
    LE_CHECK(counter, std::fabs(maxCorner.z - 1.0f) < 0.0001f);
}

static void TestTransformCache(tests::TestCounter& counter)
{
    counter.BeginSection("Transform: 값을 바꾸면 월드 행렬도 다시 계산된다");

    scene::Transform transform;
    LE_CHECK(counter, transform.GetWorldMatrix().m[3][0] == 0.0f);
    transform.SetPosition(core::Vec3(5.0f, 0.0f, 0.0f));
    LE_CHECK(counter, transform.GetWorldMatrix().m[3][0] == 5.0f);
}

// 빛 오브젝트(메시 없음)도 아이콘 크기의 구로 클릭할 수 있다 (M17)
static void TestLightPicking(tests::TestCounter& counter)
{
    counter.BeginSection("Raycast: 빛 아이콘 구");

    core::EventBus events;
    scene::MeshLibrary meshes;
    meshes.CreatePrimitiveMeshes();
    scene::Scene scene(events);

    scene::SceneObject lightObject;
    lightObject.name = "Point Light";
    lightObject.hasLight = true;
    lightObject.transform.SetPosition(core::Vec3(0.0f, 2.0f, 0.0f));
    core::ObjectId lightId = scene.CreateObject(lightObject);

    core::Ray ray;
    ray.origin = core::Vec3(0.0f, 2.0f, -10.0f);
    ray.direction = core::Vec3(0.0f, 0.0f, 1.0f);
    scene::RaycastHit hit;
    LE_CHECK(counter, scene.Raycast(ray, meshes, hit));
    LE_CHECK(counter, hit.id == lightId);
    LE_CHECK(counter, std::fabs(hit.t - (10.0f - scene::kLightIconRadius)) < 0.001f);

    // 아이콘 반지름 밖은 안 맞는다
    ray.origin = core::Vec3(0.0f, 2.0f + scene::kLightIconRadius * 2.0f, -10.0f);
    LE_CHECK(counter, !scene.Raycast(ray, meshes, hit));

    // 빛 뒤에 큐브가 있으면 앞의 빛이 맞는다
    scene.CreateObject(MakeMeshObject(meshes, core::PrimitiveType::Cube, "Cube", core::Vec3(0.0f, 2.0f, 3.0f)));
    ray.origin = core::Vec3(0.0f, 2.0f, -10.0f);
    LE_CHECK(counter, scene.Raycast(ray, meshes, hit));
    LE_CHECK(counter, hit.id == lightId);
}

int main()
{
    tests::TestCounter counter;
    TestObjectId(counter);
    TestRestore(counter);
    TestEventBus(counter);
    TestRaycast(counter);
    TestRayTriangleFace(counter);
    TestLightPicking(counter);
    TestPrimitiveWinding(counter);
    TestPrimitiveTangents(counter);
    TestFrustum(counter);
    TestOrthographic(counter);
    TestTransformCache(counter);
    return counter.Report();
}
