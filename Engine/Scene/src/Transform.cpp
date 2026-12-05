#include "Scene/Transform.h"

namespace le::scene
{
    Transform::Transform()
        : m_position(0.0f, 0.0f, 0.0f)
        , m_rotation(core::Quat::Identity())
        , m_scale(1.0f, 1.0f, 1.0f)
        , m_worldMatrix(core::Mat4::Identity())
        , m_worldMatrixDirty(true)
    {
    }

    const core::Vec3& Transform::GetPosition() const
    {
        return m_position;
    }

    const core::Quat& Transform::GetRotation() const
    {
        return m_rotation;
    }

    const core::Vec3& Transform::GetScale() const
    {
        return m_scale;
    }

    void Transform::SetPosition(const core::Vec3& position)
    {
        m_position = position;
        m_worldMatrixDirty = true;
    }

    void Transform::SetRotation(const core::Quat& rotation)
    {
        m_rotation = rotation;
        m_worldMatrixDirty = true;
    }

    void Transform::SetScale(const core::Vec3& scale)
    {
        m_scale = scale;
        m_worldMatrixDirty = true;
    }

    const core::Mat4& Transform::GetWorldMatrix() const
    {
        if (m_worldMatrixDirty)
        {
            core::Mat4 scale = core::Mat4::Scale(m_scale);
            core::Mat4 rotation = core::Mat4::Rotation(m_rotation);
            core::Mat4 translation = core::Mat4::Translation(m_position);
            m_worldMatrix = scale * rotation * translation;
            m_worldMatrixDirty = false;
        }
        return m_worldMatrix;
    }
}
