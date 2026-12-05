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
}
