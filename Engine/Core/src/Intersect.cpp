#include "Core/Intersect.h"

#include <cmath>

namespace le::core
{
    // 이보다 작으면 0으로 본다 (레이가 면과 평행한 경우)
    const float kParallelEpsilon = 1e-8f;

    // 공식은 scratchpad에서 무작위 레이 / 상자 / 삼각형 수천 개로 확인한 뒤 옮겼다

    bool IntersectRayAABB(const Ray& ray, const AABB& box, float& outT)
    {
        float origin[3] = { ray.origin.x, ray.origin.y, ray.origin.z };
        float direction[3] = { ray.direction.x, ray.direction.y, ray.direction.z };
        float boxMin[3] = { box.min.x, box.min.y, box.min.z };
        float boxMax[3] = { box.max.x, box.max.y, box.max.z };

        float tEnter = 0.0f;     // 모든 축의 "들어감" 중 가장 늦은 것
        float tExit = 1e30f;     // 모든 축의 "나감" 중 가장 이른 것

        for (int axis = 0; axis < 3; ++axis)
        {
            if (std::fabs(direction[axis]) < kParallelEpsilon)
            {
                // 1. 이 축과 평행하면, 시작점이 두 판 사이에 있어야만 만날 수 있다
                if (origin[axis] < boxMin[axis] || origin[axis] > boxMax[axis])
                {
                    return false;
                }
                continue;
            }

            // 2. 두 판을 지나는 t. 방향이 음수면 순서가 바뀌므로 작은 쪽을 들어감으로 한다
            float t1 = (boxMin[axis] - origin[axis]) / direction[axis];
            float t2 = (boxMax[axis] - origin[axis]) / direction[axis];
            if (t1 > t2)
            {
                float temp = t1;
                t1 = t2;
                t2 = temp;
            }

            if (t1 > tEnter)
            {
                tEnter = t1;
            }
            if (t2 < tExit)
            {
                tExit = t2;
            }

            // 3. 들어가기 전에 나가 버리면 안 만난다
            if (tEnter > tExit)
            {
                return false;
            }
        }

        outT = tEnter;
        return true;
    }

    bool IntersectRaySphere(const Ray& ray, const Vec3& center, float radius, float& outT)
    {
        // a t² + b t + c = 0 (방향이 정규화되어 있지 않아도 되게 a도 계산한다)
        Vec3 offset = ray.origin - center;
        float a = Dot(ray.direction, ray.direction);
        float b = 2.0f * Dot(offset, ray.direction);
        float c = Dot(offset, offset) - radius * radius;
        if (a < kParallelEpsilon)
        {
            return false;
        }

        // 1. 판별식이 음수면 안 만난다
        float discriminant = b * b - 4.0f * a * c;
        if (discriminant < 0.0f)
        {
            return false;
        }

        // 2. 두 근 중 작은 것이 들어가는 t, 큰 것이 나오는 t
        float root = std::sqrt(discriminant);
        float tEnter = (-b - root) / (2.0f * a);
        float tExit = (-b + root) / (2.0f * a);

        // 3. 구가 통째로 레이 뒤에 있으면 안 만난다. 시작점이 구 안이면 0
        if (tExit < 0.0f)
        {
            return false;
        }
        if (tEnter < 0.0f)
        {
            tEnter = 0.0f;
        }
        outT = tEnter;
        return true;
    }

    bool IntersectRayTriangle(const Ray& ray, const Vec3& a, const Vec3& b, const Vec3& c, bool frontFaceOnly,
                              float& outT)
    {
        // 삼각형 위의 점 = a + u * (b - a) + v * (c - a) 와 레이를 같다고 놓고 t, u, v를 푼다
        Vec3 edge1 = b - a;
        Vec3 edge2 = c - a;

        // 1. 레이가 삼각형 면과 평행하면 안 만난다
        Vec3 p = Cross(ray.direction, edge2);
        float determinant = Dot(edge1, p);
        if (std::fabs(determinant) < kParallelEpsilon)
        {
            return false;
        }

        // 1-1. 앞면 판정: 앞면 법선 = cross(b - a, c - a)이고, determinant = -dot(레이 방향, 앞면 법선)이다.
        //      레이가 법선과 반대로(= 앞면 쪽에서) 들어오면 determinant가 양수다
        if (frontFaceOnly && determinant < 0.0f)
        {
            return false;
        }
        float inverseDeterminant = 1.0f / determinant;

        // 2. u: 0 ~ 1 밖이면 삼각형 밖
        Vec3 s = ray.origin - a;
        float u = Dot(s, p) * inverseDeterminant;
        if (u < 0.0f || u > 1.0f)
        {
            return false;
        }

        // 3. v: u + v가 1을 넘으면 삼각형 밖
        Vec3 q = Cross(s, edge1);
        float v = Dot(ray.direction, q) * inverseDeterminant;
        if (v < 0.0f || u + v > 1.0f)
        {
            return false;
        }

        // 4. t가 음수면 레이 뒤쪽이다
        float t = Dot(edge2, q) * inverseDeterminant;
        if (t < 0.0f)
        {
            return false;
        }

        outT = t;
        return true;
    }
}
