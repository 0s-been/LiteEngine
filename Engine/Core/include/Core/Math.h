#pragma once

namespace le::core
{
    const float kPi = 3.14159265358979f;

    float ToRadians(float degrees);
    float ToDegrees(float radians);

    // 3차원 벡터. 위치, 방향, 스케일에 쓴다.
    // [설계] DirectXMath의 XMVECTOR는 SIMD 정렬 규칙 때문에 멤버로 들고 다니기 불편하다.
    //        그래서 평범한 float 3개짜리 구조체를 쓰고, 계산할 때만 Math.cpp 안에서 DirectXMath로 바꾼다.
    //        덕분에 이 헤더를 include 하는 쪽은 DirectXMath를 몰라도 된다.
    struct Vec3
    {
        float x;
        float y;
        float z;

        Vec3();
        Vec3(float xValue, float yValue, float zValue);
    };

    Vec3 operator+(const Vec3& a, const Vec3& b);
    Vec3 operator-(const Vec3& a, const Vec3& b);
    Vec3 operator*(const Vec3& v, float scale);

    float Dot(const Vec3& a, const Vec3& b);
    Vec3 Cross(const Vec3& a, const Vec3& b);
    float Length(const Vec3& v);
    Vec3 Normalize(const Vec3& v);

    // 4x4 행렬. DirectXMath 규칙(행 벡터, v * M)을 따른다. 월드 행렬은 S * R * T 순서로 곱한다.
    // [주의] 셰이더로 넘길 때는 Transpose 해서 넘긴다. (docs/guide/02_CodingRules.md 7절)
    struct Mat4
    {
        float m[4][4];

        static Mat4 Identity();
        static Mat4 Translation(const Vec3& position);
        static Mat4 Scale(const Vec3& scale);

        // 왼손 좌표계 카메라 행렬
        static Mat4 LookAtLH(const Vec3& eye, const Vec3& target, const Vec3& up);
        static Mat4 PerspectiveFovLH(float verticalFovRadians, float aspectRatio, float nearPlane, float farPlane);

        static Mat4 Transpose(const Mat4& matrix);
        static Mat4 Inverse(const Mat4& matrix);
    };

    Mat4 operator*(const Mat4& a, const Mat4& b);
}
