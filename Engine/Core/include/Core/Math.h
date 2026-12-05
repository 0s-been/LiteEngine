#pragma once

namespace le::core
{
    const float kPi = 3.14159265358979f;

    float ToRadians(float degrees);
    float ToDegrees(float radians);

    // 2차원 벡터. 텍스처 좌표(UV)에 쓴다. 계산할 일이 없어서 연산자는 만들지 않았다
    struct Vec2
    {
        float x;
        float y;

        Vec2();
        Vec2(float xValue, float yValue);
    };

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

    // 회전을 나타내는 쿼터니언 (x, y, z, w). 단위 길이를 유지한다.
    // [설계] 오일러 각은 짐벌락이 있고 보간이 어려워서 저장은 쿼터니언으로 한다.
    //        사람이 읽고 편집하는 UI에서만 오일러 각(도)으로 바꿔 보여 준다. (02_CodingRules.md)
    struct Quat
    {
        float x;
        float y;
        float z;
        float w;

        Quat(); // 회전 없음 (0, 0, 0, 1)
        Quat(float xValue, float yValue, float zValue, float wValue);

        static Quat Identity();

        // 오일러 각(도) → 쿼터니언. x = pitch, y = yaw, z = roll
        // 회전 순서는 DirectXMath(XMQuaternionRotationRollPitchYaw)와 같다: Z → X → Y
        static Quat FromEulerDegrees(const Vec3& degrees);
    };

    // 쿼터니언 → 오일러 각(도). x(pitch)는 -90 ~ 90 범위로 나온다
    Vec3 ToEulerDegrees(const Quat& rotation);

    // 두 회전이 (거의) 같은지. q와 -q는 같은 회전이다
    bool IsSameRotation(const Quat& a, const Quat& b);

    // 4x4 행렬. DirectXMath 규칙(행 벡터, v * M)을 따른다. 월드 행렬은 S * R * T 순서로 곱한다.
    // [주의] 셰이더로 넘길 때는 Transpose 해서 넘긴다. (docs/guide/02_CodingRules.md 7절)
    struct Mat4
    {
        float m[4][4];

        static Mat4 Identity();
        static Mat4 Translation(const Vec3& position);
        static Mat4 Scale(const Vec3& scale);
        static Mat4 Rotation(const Quat& rotation);

        // 왼손 좌표계 카메라 행렬
        static Mat4 LookAtLH(const Vec3& eye, const Vec3& target, const Vec3& up);
        static Mat4 PerspectiveFovLH(float verticalFovRadians, float aspectRatio, float nearPlane, float farPlane);
        // 직교 투영 (방향광 섀도우맵용). 뷰 공간의 상자 [left, right] x [bottom, top] x [near, far]를 clip 공간으로
        static Mat4 OrthographicOffCenterLH(float left, float right, float bottom, float top, float nearPlane, float farPlane);

        static Mat4 Transpose(const Mat4& matrix);
        static Mat4 Inverse(const Mat4& matrix);
    };

    Mat4 operator*(const Mat4& a, const Mat4& b);

    // 점을 변환한다 (w = 1, 이동이 적용된다)
    Vec3 TransformPoint(const Vec3& point, const Mat4& matrix);
    // 방향을 변환한다 (w = 0, 이동이 적용되지 않는다). 길이는 정규화하지 않는다
    Vec3 TransformDirection(const Vec3& direction, const Mat4& matrix);
}
