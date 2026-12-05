#include "Core/Primitives.h"

#include <cmath>

namespace le::core
{
    // 기본 크기 (docs/guide/03_Features.md F2)
    const float kDefaultCubeSize = 1.0f;
    const float kDefaultSphereRadius = 0.5f;
    const uint32_t kDefaultSphereSlices = 32;
    const uint32_t kDefaultSphereStacks = 16;
    const float kDefaultPlaneWidth = 10.0f;
    const float kDefaultPlaneDepth = 10.0f;
    const float kDefaultCylinderRadius = 0.5f;
    const float kDefaultCylinderHeight = 1.0f;
    const uint32_t kDefaultCylinderSlices = 32;
    // 평면은 넓어서 텍스처 한 장을 다 늘리면 무늬가 너무 커진다. 1 단위마다 한 번 반복한다
    const float kPlaneUvRepeatPerUnit = 1.0f;

    // 사각형 면 하나(정점 4개, 삼각형 2개)를 추가한다.
    // 네 점은 면을 "바깥에서 봤을 때" 왼쪽 아래 → 왼쪽 위 → 오른쪽 위 → 오른쪽 아래 순서로 넘긴다.
    // 그러면 (0,1,2), (0,2,3) 삼각형이 시계 방향(CW)이 되어 앞면이 바깥을 향한다.
    // UV는 왼쪽 위가 (0, 0), 오른쪽 아래가 (uvRepeat, uvRepeat)이다. (텍스처 이미지의 위쪽이 v = 0)
    // tangent(u 방향)는 왼쪽 아래 → 오른쪽 아래. 그러면 cross(normal, tangent)가 아래쪽(v가 커지는 쪽)이 된다
    static void AddQuad(MeshData& mesh, const Vec3& bottomLeft, const Vec3& topLeft,
                        const Vec3& topRight, const Vec3& bottomRight, const Vec3& normal, float uvRepeat)
    {
        uint32_t baseIndex = static_cast<uint32_t>(mesh.vertices.size());

        Vertex vertex;
        vertex.normal = normal;
        vertex.tangent = Normalize(bottomRight - bottomLeft);

        vertex.position = bottomLeft;
        vertex.uv = Vec2(0.0f, uvRepeat);
        mesh.vertices.push_back(vertex);
        vertex.position = topLeft;
        vertex.uv = Vec2(0.0f, 0.0f);
        mesh.vertices.push_back(vertex);
        vertex.position = topRight;
        vertex.uv = Vec2(uvRepeat, 0.0f);
        mesh.vertices.push_back(vertex);
        vertex.position = bottomRight;
        vertex.uv = Vec2(uvRepeat, uvRepeat);
        mesh.vertices.push_back(vertex);

        mesh.indices.push_back(baseIndex + 0);
        mesh.indices.push_back(baseIndex + 1);
        mesh.indices.push_back(baseIndex + 2);
        mesh.indices.push_back(baseIndex + 0);
        mesh.indices.push_back(baseIndex + 2);
        mesh.indices.push_back(baseIndex + 3);
    }

    MeshData CreateCube(float size)
    {
        MeshData mesh;
        float h = size * 0.5f;

        // [설계] 모서리 정점을 면끼리 공유하면 8개로 충분하지만, 그러면 법선이 하나라 모서리가 둥글게 보인다.
        //        면마다 정점 4개씩(총 24개) 따로 두어서 각 면이 평평한 법선을 갖게 한다.
        // [주의] 각 면의 네 점 순서는 손으로 정하고 계산으로 감기 순서를 확인했다. 바꿀 때는 다시 확인해야 한다.

        // -Z 면 (카메라 쪽 앞면)
        AddQuad(mesh, Vec3(-h, -h, -h), Vec3(-h, h, -h), Vec3(h, h, -h), Vec3(h, -h, -h), Vec3(0.0f, 0.0f, -1.0f), 1.0f);
        // +Z 면
        AddQuad(mesh, Vec3(h, -h, h), Vec3(h, h, h), Vec3(-h, h, h), Vec3(-h, -h, h), Vec3(0.0f, 0.0f, 1.0f), 1.0f);
        // +X 면
        AddQuad(mesh, Vec3(h, -h, -h), Vec3(h, h, -h), Vec3(h, h, h), Vec3(h, -h, h), Vec3(1.0f, 0.0f, 0.0f), 1.0f);
        // -X 면
        AddQuad(mesh, Vec3(-h, -h, h), Vec3(-h, h, h), Vec3(-h, h, -h), Vec3(-h, -h, -h), Vec3(-1.0f, 0.0f, 0.0f), 1.0f);
        // +Y 면 (윗면)
        AddQuad(mesh, Vec3(-h, h, -h), Vec3(-h, h, h), Vec3(h, h, h), Vec3(h, h, -h), Vec3(0.0f, 1.0f, 0.0f), 1.0f);
        // -Y 면 (아랫면)
        AddQuad(mesh, Vec3(h, -h, -h), Vec3(h, -h, h), Vec3(-h, -h, h), Vec3(-h, -h, -h), Vec3(0.0f, -1.0f, 0.0f), 1.0f);

        return mesh;
    }

    MeshData CreateSphere(float radius, uint32_t slices, uint32_t stacks)
    {
        MeshData mesh;

        // 1. 정점: 위(북극)에서 아래(남극)로 stacks + 1줄, 한 줄에 slices + 1개
        //    한 줄의 처음과 끝 정점은 위치가 같지만, 인덱스 계산을 단순하게 하려고 따로 둔다
        for (uint32_t stack = 0; stack <= stacks; ++stack)
        {
            float phi = kPi * static_cast<float>(stack) / static_cast<float>(stacks); // 0(위) ~ π(아래)
            float sinPhi = std::sin(phi);
            float cosPhi = std::cos(phi);

            for (uint32_t slice = 0; slice <= slices; ++slice)
            {
                float theta = 2.0f * kPi * static_cast<float>(slice) / static_cast<float>(slices); // 0 ~ 2π
                float sinTheta = std::sin(theta);
                float cosTheta = std::cos(theta);

                // 원점이 중심인 구는 "위치 / 반지름"이 곧 바깥 방향 법선이다
                Vec3 normal(sinPhi * cosTheta, cosPhi, sinPhi * sinTheta);

                Vertex vertex;
                vertex.position = normal * radius;
                vertex.normal = normal;
                // u는 한 바퀴(theta)를 따라 0 ~ 1, v는 위에서 아래로 0 ~ 1
                vertex.uv = Vec2(static_cast<float>(slice) / static_cast<float>(slices),
                                 static_cast<float>(stack) / static_cast<float>(stacks));
                // tangent: theta가 커지는 방향 (위치를 theta로 미분한 방향). 극점에서도 길이가 1이다
                vertex.tangent = Vec3(-sinTheta, 0.0f, cosTheta);
                mesh.vertices.push_back(vertex);
            }
        }

        // 2. 인덱스: 위아래 두 줄 사이의 사각형 하나를 삼각형 두 개로
        //    a ---- c       (윗줄)
        //    |      |
        //    b ---- d       (아랫줄)
        //    [주의] (a, b, c) 순서로 하면 전부 뒤집힌다(안쪽이 앞면). 계산으로 확인해서 (a, c, b)로 정했다.
        //           극점 근처는 넓이가 0인 삼각형이 생기지만 그려지지 않을 뿐 문제는 없다.
        uint32_t verticesPerRow = slices + 1;
        for (uint32_t stack = 0; stack < stacks; ++stack)
        {
            for (uint32_t slice = 0; slice < slices; ++slice)
            {
                uint32_t a = stack * verticesPerRow + slice;
                uint32_t b = a + verticesPerRow;
                uint32_t c = a + 1;
                uint32_t d = b + 1;

                mesh.indices.push_back(a);
                mesh.indices.push_back(c);
                mesh.indices.push_back(b);

                mesh.indices.push_back(c);
                mesh.indices.push_back(d);
                mesh.indices.push_back(b);
            }
        }

        return mesh;
    }

    MeshData CreatePlane(float width, float depth)
    {
        MeshData mesh;
        float halfWidth = width * 0.5f;
        float halfDepth = depth * 0.5f;

        // 위에서 내려다본 순서 (큐브의 +Y 면과 같은 규칙)
        AddQuad(mesh,
                Vec3(-halfWidth, 0.0f, -halfDepth),
                Vec3(-halfWidth, 0.0f, halfDepth),
                Vec3(halfWidth, 0.0f, halfDepth),
                Vec3(halfWidth, 0.0f, -halfDepth),
                Vec3(0.0f, 1.0f, 0.0f),
                width * kPlaneUvRepeatPerUnit);

        return mesh;
    }

    MeshData CreateCylinder(float radius, float height, uint32_t slices)
    {
        MeshData mesh;
        float halfHeight = height * 0.5f;

        // 1. 옆면: 위아래 정점 한 쌍을 slices + 1번 (처음과 끝은 위치가 같지만 구처럼 따로 둔다)
        //    법선은 원의 바깥 방향이라서 옆면은 둥글게 보인다
        for (uint32_t slice = 0; slice <= slices; ++slice)
        {
            float theta = 2.0f * kPi * static_cast<float>(slice) / static_cast<float>(slices);
            float cosTheta = std::cos(theta);
            float sinTheta = std::sin(theta);
            Vec3 normal(cosTheta, 0.0f, sinTheta);
            Vec3 tangent(-sinTheta, 0.0f, cosTheta); // 구와 같이 theta가 커지는 방향
            float u = static_cast<float>(slice) / static_cast<float>(slices);

            Vertex bottom;
            bottom.position = Vec3(radius * cosTheta, -halfHeight, radius * sinTheta);
            bottom.normal = normal;
            bottom.uv = Vec2(u, 1.0f);
            bottom.tangent = tangent;
            mesh.vertices.push_back(bottom);

            Vertex top;
            top.position = Vec3(radius * cosTheta, halfHeight, radius * sinTheta);
            top.normal = normal;
            top.uv = Vec2(u, 0.0f);
            top.tangent = tangent;
            mesh.vertices.push_back(top);
        }

        // 바깥에서 보면 theta가 커지는 쪽이 오른쪽이다. 그래서 AddQuad와 같은 순서
        // (왼쪽 아래 → 왼쪽 위 → 오른쪽 위 → 오른쪽 아래)로 넣으면 시계 방향(CW)이 된다. 계산으로 확인했다
        for (uint32_t slice = 0; slice < slices; ++slice)
        {
            uint32_t bottomLeft = slice * 2;
            uint32_t topLeft = bottomLeft + 1;
            uint32_t bottomRight = bottomLeft + 2;
            uint32_t topRight = bottomLeft + 3;

            mesh.indices.push_back(bottomLeft);
            mesh.indices.push_back(topLeft);
            mesh.indices.push_back(topRight);

            mesh.indices.push_back(bottomLeft);
            mesh.indices.push_back(topRight);
            mesh.indices.push_back(bottomRight);
        }

        // 2. 위 뚜껑과 아래 뚜껑: 가운데 점 하나와 테두리 점들로 부채꼴 삼각형
        //    뚜껑은 평평해야 해서 옆면 정점과 따로 둔다 (법선이 위 / 아래)
        //    [주의] 위 뚜껑은 (가운데, 다음, 현재), 아래 뚜껑은 (가운데, 현재, 다음)이라야 바깥이 앞면이다
        for (int cap = 0; cap < 2; ++cap)
        {
            bool isTop = (cap == 0);
            float y = isTop ? halfHeight : -halfHeight;
            Vec3 normal(0.0f, isTop ? 1.0f : -1.0f, 0.0f);
            // 뚜껑 UV: 위에서 본 x, z를 0 ~ 1로 옮긴다. tangent는 +X로 고정
            // cross(normal, +X)가 위 뚜껑은 -Z, 아래 뚜껑은 +Z라서 v가 커지는 방향을 거기에 맞춘다
            Vec3 tangent(1.0f, 0.0f, 0.0f);
            float vSign = isTop ? -1.0f : 1.0f;

            uint32_t centerIndex = static_cast<uint32_t>(mesh.vertices.size());
            Vertex center;
            center.position = Vec3(0.0f, y, 0.0f);
            center.normal = normal;
            center.uv = Vec2(0.5f, 0.5f);
            center.tangent = tangent;
            mesh.vertices.push_back(center);

            for (uint32_t slice = 0; slice <= slices; ++slice)
            {
                float theta = 2.0f * kPi * static_cast<float>(slice) / static_cast<float>(slices);
                float x = std::cos(theta);
                float z = std::sin(theta);
                Vertex rim;
                rim.position = Vec3(radius * x, y, radius * z);
                rim.normal = normal;
                rim.uv = Vec2(0.5f + 0.5f * x, 0.5f + 0.5f * vSign * z);
                rim.tangent = tangent;
                mesh.vertices.push_back(rim);
            }

            for (uint32_t slice = 0; slice < slices; ++slice)
            {
                uint32_t current = centerIndex + 1 + slice;
                uint32_t next = current + 1;

                mesh.indices.push_back(centerIndex);
                if (isTop)
                {
                    mesh.indices.push_back(next);
                    mesh.indices.push_back(current);
                }
                else
                {
                    mesh.indices.push_back(current);
                    mesh.indices.push_back(next);
                }
            }
        }

        return mesh;
    }

    // ---- 기본 도형 표 ----

    static MeshData CreateDefaultCube()
    {
        return CreateCube(kDefaultCubeSize);
    }

    static MeshData CreateDefaultSphere()
    {
        return CreateSphere(kDefaultSphereRadius, kDefaultSphereSlices, kDefaultSphereStacks);
    }

    static MeshData CreateDefaultPlane()
    {
        return CreatePlane(kDefaultPlaneWidth, kDefaultPlaneDepth);
    }

    static MeshData CreateDefaultCylinder()
    {
        return CreateCylinder(kDefaultCylinderRadius, kDefaultCylinderHeight, kDefaultCylinderSlices);
    }

    const std::vector<PrimitiveInfo>& GetPrimitiveTable()
    {
        static std::vector<PrimitiveInfo> s_table;
        if (s_table.empty())
        {
            s_table.push_back({ PrimitiveType::Cube, "Cube", CreateDefaultCube });
            s_table.push_back({ PrimitiveType::Sphere, "Sphere", CreateDefaultSphere });
            s_table.push_back({ PrimitiveType::Plane, "Plane", CreateDefaultPlane });
            s_table.push_back({ PrimitiveType::Cylinder, "Cylinder", CreateDefaultCylinder });
        }
        return s_table;
    }
}
