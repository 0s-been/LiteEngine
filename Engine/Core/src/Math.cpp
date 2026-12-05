#include "Core/Math.h"

#include <DirectXMath.h>

#include <cmath>

namespace le::core
{
    // ---- DirectXMath와 우리 타입 사이 변환 (이 파일 안에서만 쓴다) ----

    static DirectX::XMMATRIX LoadMatrix(const Mat4& matrix)
    {
        // Mat4::m[4][4]과 XMFLOAT4X4는 메모리 배치가 같다 (float 16개, 행 우선)
        DirectX::XMFLOAT4X4 stored;
        for (int row = 0; row < 4; ++row)
        {
            for (int column = 0; column < 4; ++column)
            {
                stored.m[row][column] = matrix.m[row][column];
            }
        }
        return DirectX::XMLoadFloat4x4(&stored);
    }

    static Mat4 StoreMatrix(DirectX::FXMMATRIX matrix)
    {
        DirectX::XMFLOAT4X4 stored;
        DirectX::XMStoreFloat4x4(&stored, matrix);

        Mat4 result;
        for (int row = 0; row < 4; ++row)
        {
            for (int column = 0; column < 4; ++column)
            {
                result.m[row][column] = stored.m[row][column];
            }
        }
        return result;
    }

    static DirectX::XMVECTOR LoadVector(const Vec3& v)
    {
        DirectX::XMFLOAT3 stored(v.x, v.y, v.z);
        return DirectX::XMLoadFloat3(&stored);
    }

    // ---- 각도 ----

    float ToRadians(float degrees)
    {
        return degrees * (kPi / 180.0f);
    }

    float ToDegrees(float radians)
    {
        return radians * (180.0f / kPi);
    }

    // ---- Vec3 ----

    Vec2::Vec2()
        : x(0.0f)
        , y(0.0f)
    {
    }

    Vec2::Vec2(float xValue, float yValue)
        : x(xValue)
        , y(yValue)
    {
    }

    Vec3::Vec3()
        : x(0.0f)
        , y(0.0f)
        , z(0.0f)
    {
    }

    Vec3::Vec3(float xValue, float yValue, float zValue)
        : x(xValue)
        , y(yValue)
        , z(zValue)
    {
    }

    Vec3 operator+(const Vec3& a, const Vec3& b)
    {
        return Vec3(a.x + b.x, a.y + b.y, a.z + b.z);
    }

    Vec3 operator-(const Vec3& a, const Vec3& b)
    {
        return Vec3(a.x - b.x, a.y - b.y, a.z - b.z);
    }

    Vec3 operator*(const Vec3& v, float scale)
    {
        return Vec3(v.x * scale, v.y * scale, v.z * scale);
    }

    float Dot(const Vec3& a, const Vec3& b)
    {
        return a.x * b.x + a.y * b.y + a.z * b.z;
    }

    Vec3 Cross(const Vec3& a, const Vec3& b)
    {
        float x = a.y * b.z - a.z * b.y;
        float y = a.z * b.x - a.x * b.z;
        float z = a.x * b.y - a.y * b.x;
        return Vec3(x, y, z);
    }

    float Length(const Vec3& v)
    {
        return std::sqrt(Dot(v, v));
    }

    Vec3 Normalize(const Vec3& v)
    {
        float length = Length(v);
        if (length <= 0.0f)
        {
            // 길이가 0인 벡터는 방향이 없어서 그대로 돌려준다
            return v;
        }
        return v * (1.0f / length);
    }

    // ---- Quat ----

    Quat::Quat()
        : x(0.0f)
        , y(0.0f)
        , z(0.0f)
        , w(1.0f)
    {
    }

    Quat::Quat(float xValue, float yValue, float zValue, float wValue)
        : x(xValue)
        , y(yValue)
        , z(zValue)
        , w(wValue)
    {
    }

    Quat Quat::Identity()
    {
        return Quat(0.0f, 0.0f, 0.0f, 1.0f);
    }

    Quat Quat::FromEulerDegrees(const Vec3& degrees)
    {
        DirectX::XMVECTOR q = DirectX::XMQuaternionRotationRollPitchYaw(ToRadians(degrees.x),
                                                                         ToRadians(degrees.y),
                                                                         ToRadians(degrees.z));
        DirectX::XMFLOAT4 stored;
        DirectX::XMStoreFloat4(&stored, q);
        return Quat(stored.x, stored.y, stored.z, stored.w);
    }

    Vec3 ToEulerDegrees(const Quat& rotation)
    {
        // 1. 회전 행렬로 바꾼다. DirectXMath 행렬은 Rz * Rx * Ry 순서다
        Mat4 matrix = Mat4::Rotation(rotation);
        const float (&m)[4][4] = matrix.m;

        // 2. m[2][1] = -sin(pitch) 에서 pitch를 구한다 (오차로 1을 살짝 넘을 수 있어서 자른다)
        float sinPitch = -m[2][1];
        if (sinPitch > 1.0f)
        {
            sinPitch = 1.0f;
        }
        if (sinPitch < -1.0f)
        {
            sinPitch = -1.0f;
        }
        float pitch = std::asin(sinPitch);

        // 3. 나머지 두 각. pitch가 ±90도(짐벌락)이면 yaw와 roll을 구분할 수 없어서 roll을 0으로 둔다
        //    (scratchpad에서 무작위 회전 1만 개로 되돌렸을 때 같은 행렬이 나오는지 확인한 식이다)
        float yaw = 0.0f;
        float roll = 0.0f;
        if (std::cos(pitch) > 0.0001f)
        {
            yaw = std::atan2(m[2][0], m[2][2]);
            roll = std::atan2(m[0][1], m[1][1]);
        }
        else
        {
            yaw = std::atan2(-m[0][2], m[0][0]);
            roll = 0.0f;
        }

        // 4. -0.0이 UI에 "-0.0"으로 보이지 않게 0을 더한다 (-0.0 + 0.0 = +0.0)
        return Vec3(ToDegrees(pitch) + 0.0f, ToDegrees(yaw) + 0.0f, ToDegrees(roll) + 0.0f);
    }

    bool IsSameRotation(const Quat& a, const Quat& b)
    {
        // 두 단위 쿼터니언의 내적이 ±1에 가까우면 같은 회전이다
        float dot = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
        return std::fabs(dot) > 0.99999f;
    }

    // ---- Mat4 ----

    Mat4 Mat4::Identity()
    {
        return StoreMatrix(DirectX::XMMatrixIdentity());
    }

    Mat4 Mat4::Translation(const Vec3& position)
    {
        return StoreMatrix(DirectX::XMMatrixTranslation(position.x, position.y, position.z));
    }

    Mat4 Mat4::Scale(const Vec3& scale)
    {
        return StoreMatrix(DirectX::XMMatrixScaling(scale.x, scale.y, scale.z));
    }

    Mat4 Mat4::Rotation(const Quat& rotation)
    {
        DirectX::XMFLOAT4 stored(rotation.x, rotation.y, rotation.z, rotation.w);
        DirectX::XMVECTOR q = DirectX::XMLoadFloat4(&stored);
        return StoreMatrix(DirectX::XMMatrixRotationQuaternion(q));
    }

    Mat4 Mat4::LookAtLH(const Vec3& eye, const Vec3& target, const Vec3& up)
    {
        DirectX::XMVECTOR eyeVector = LoadVector(eye);
        DirectX::XMVECTOR targetVector = LoadVector(target);
        DirectX::XMVECTOR upVector = LoadVector(up);
        return StoreMatrix(DirectX::XMMatrixLookAtLH(eyeVector, targetVector, upVector));
    }

    Mat4 Mat4::PerspectiveFovLH(float verticalFovRadians, float aspectRatio, float nearPlane, float farPlane)
    {
        return StoreMatrix(DirectX::XMMatrixPerspectiveFovLH(verticalFovRadians, aspectRatio, nearPlane, farPlane));
    }

    Mat4 Mat4::OrthographicOffCenterLH(float left, float right, float bottom, float top, float nearPlane, float farPlane)
    {
        return StoreMatrix(DirectX::XMMatrixOrthographicOffCenterLH(left, right, bottom, top, nearPlane, farPlane));
    }

    Mat4 Mat4::Transpose(const Mat4& matrix)
    {
        return StoreMatrix(DirectX::XMMatrixTranspose(LoadMatrix(matrix)));
    }

    Mat4 Mat4::Inverse(const Mat4& matrix)
    {
        return StoreMatrix(DirectX::XMMatrixInverse(nullptr, LoadMatrix(matrix)));
    }

    Mat4 operator*(const Mat4& a, const Mat4& b)
    {
        return StoreMatrix(DirectX::XMMatrixMultiply(LoadMatrix(a), LoadMatrix(b)));
    }

    Vec3 TransformPoint(const Vec3& point, const Mat4& matrix)
    {
        // 행 벡터 규칙: (x, y, z, 1) * M
        const float (&m)[4][4] = matrix.m;
        float x = point.x * m[0][0] + point.y * m[1][0] + point.z * m[2][0] + m[3][0];
        float y = point.x * m[0][1] + point.y * m[1][1] + point.z * m[2][1] + m[3][1];
        float z = point.x * m[0][2] + point.y * m[1][2] + point.z * m[2][2] + m[3][2];
        return Vec3(x, y, z);
    }

    Vec3 TransformDirection(const Vec3& direction, const Mat4& matrix)
    {
        // 행 벡터 규칙: (x, y, z, 0) * M. 마지막 행(이동)을 더하지 않는다
        const float (&m)[4][4] = matrix.m;
        float x = direction.x * m[0][0] + direction.y * m[1][0] + direction.z * m[2][0];
        float y = direction.x * m[0][1] + direction.y * m[1][1] + direction.z * m[2][1];
        float z = direction.x * m[0][2] + direction.y * m[1][2] + direction.z * m[2][2];
        return Vec3(x, y, z);
    }
}
