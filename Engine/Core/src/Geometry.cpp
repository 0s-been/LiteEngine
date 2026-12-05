#include "Core/Geometry.h"

namespace le::core
{
    // 두 벡터에서 축마다 작은 값 / 큰 값을 골라 만든 벡터
    static Vec3 MinPerAxis(const Vec3& a, const Vec3& b)
    {
        float x = (a.x < b.x) ? a.x : b.x;
        float y = (a.y < b.y) ? a.y : b.y;
        float z = (a.z < b.z) ? a.z : b.z;
        return Vec3(x, y, z);
    }

    static Vec3 MaxPerAxis(const Vec3& a, const Vec3& b)
    {
        float x = (a.x > b.x) ? a.x : b.x;
        float y = (a.y > b.y) ? a.y : b.y;
        float z = (a.z > b.z) ? a.z : b.z;
        return Vec3(x, y, z);
    }

    Vec3 AABB::GetCenter() const
    {
        return (min + max) * 0.5f;
    }

    Vec3 AABB::GetSize() const
    {
        return max - min;
    }

    AABB ComputeBounds(const MeshData& mesh)
    {
        AABB box;
        if (mesh.vertices.empty())
        {
            return box;
        }

        box.min = mesh.vertices[0].position;
        box.max = mesh.vertices[0].position;
        for (size_t i = 1; i < mesh.vertices.size(); ++i)
        {
            const Vec3& position = mesh.vertices[i].position;
            box.min = MinPerAxis(box.min, position);
            box.max = MaxPerAxis(box.max, position);
        }
        return box;
    }

    AABB TransformBounds(const AABB& box, const Mat4& matrix)
    {
        // 1. 모서리 8개
        Vec3 corners[8] =
        {
            Vec3(box.min.x, box.min.y, box.min.z),
            Vec3(box.max.x, box.min.y, box.min.z),
            Vec3(box.min.x, box.max.y, box.min.z),
            Vec3(box.max.x, box.max.y, box.min.z),
            Vec3(box.min.x, box.min.y, box.max.z),
            Vec3(box.max.x, box.min.y, box.max.z),
            Vec3(box.min.x, box.max.y, box.max.z),
            Vec3(box.max.x, box.max.y, box.max.z),
        };

        // 2. 변환한 모서리를 모두 감싸는 축 정렬 상자 (회전하면 원래보다 커진다)
        AABB result;
        result.min = TransformPoint(corners[0], matrix);
        result.max = result.min;
        for (int i = 1; i < 8; ++i)
        {
            Vec3 point = TransformPoint(corners[i], matrix);
            result.min = MinPerAxis(result.min, point);
            result.max = MaxPerAxis(result.max, point);
        }
        return result;
    }
}
