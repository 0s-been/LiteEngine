#pragma once

#include "Core/Math.h"

namespace le::scene
{
    // 위치, 회전, 스케일과 그걸로 만든 월드 행렬.
    // [설계] 월드 행렬은 매 프레임 그릴 때마다 필요하지만 값은 편집할 때만 바뀐다.
    //        그래서 값이 바뀌면 "다시 계산해야 함(dirty)" 표시만 해 두고, 행렬이 필요할 때 한 번만 계산한다.
    class Transform
    {
    public:
        Transform();

        const core::Vec3& GetPosition() const;
        const core::Quat& GetRotation() const;
        const core::Vec3& GetScale() const;

        void SetPosition(const core::Vec3& position);
        void SetRotation(const core::Quat& rotation);
        void SetScale(const core::Vec3& scale);

        // 월드 행렬 = 스케일 * 회전 * 이동
        const core::Mat4& GetWorldMatrix() const;

    private:
        core::Vec3 m_position;
        core::Quat m_rotation;
        core::Vec3 m_scale;

        // const 함수(GetWorldMatrix)에서 캐시를 갱신해야 해서 mutable로 둔다
        mutable core::Mat4 m_worldMatrix;
        mutable bool m_worldMatrixDirty;
    };
}
