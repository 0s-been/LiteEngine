#include "Editor/Services/EditorCamera.h"

#include "Platform/Input.h"

#include <cmath>

namespace le::editor
{
    // 조작 감도. 모두 "직접 써 보고 자연스러운 값"으로 정했다
    const float kRotateDegreesPerPixel = 0.25f;  // 마우스 1픽셀당 회전 각도
    const float kFlySpeed = 5.0f;                // 비행 속도 (초당 거리)
    const float kFastFlyMultiplier = 3.0f;       // Shift를 누르면 이만큼 빠르게
    const float kPanPerPixelPerDistance = 0.0015f; // 평행 이동: 1픽셀당 (거리 * 이 값)만큼 움직인다
    const float kZoomPerWheelStep = 0.1f;        // 휠 한 칸에 거리의 10%
    const float kMinDistance = 0.5f;
    const float kMaxDistance = 500.0f;
    const float kMaxPitchDegrees = 89.0f;        // 90도가 되면 위 방향 벡터와 겹쳐서 뷰 행렬을 만들 수 없다
    const float kFocusDistanceScale = 2.5f;      // 포커스할 때 크기의 몇 배 거리에서 볼지
    const float kMinFocusDistance = 1.5f;
    // far 범위. 아래 값은 near(0.1)보다 충분히 커야 한다 (같아지면 투영 행렬을 만들 수 없다)
    const float kMinFarPlane = 2.0f;
    const float kMaxFarPlane = 1000.0f;

    // 처음 위치: (0, 3, -7)에서 원점을 본다 (M2, M3의 고정 카메라와 같은 화면)
    const float kInitialYawDegrees = 0.0f;
    const float kInitialPitchDegrees = -23.2f;   // atan(3 / 7)
    const float kInitialDistance = 7.6f;         // sqrt(3*3 + 7*7)

    static float Clamp(float value, float minValue, float maxValue)
    {
        if (value < minValue)
        {
            return minValue;
        }
        if (value > maxValue)
        {
            return maxValue;
        }
        return value;
    }

    EditorCamera::EditorCamera()
        : m_pivot(0.0f, 0.0f, 0.0f)
        , m_yawDegrees(kInitialYawDegrees)
        , m_pitchDegrees(kInitialPitchDegrees)
        , m_distance(kInitialDistance)
        , m_dragMode(DragMode::None)
        , m_lens()
    {
    }

    void EditorCamera::Update(const platform::Input& input, float deltaTime, bool viewportHovered,
                              bool keyboardBlocked)
    {
        // 1. 드래그 시작 / 끝 판단
        //    [설계] 시작은 씬 뷰 위에서 눌렀을 때만. 한번 시작하면 버튼을 뗄 때까지 패널 밖으로 나가도 계속한다
        EndDragIfReleased(input);
        StartDragIfNeeded(input, viewportHovered);

        // 2. 드래그 종류별 처리
        if (m_dragMode == DragMode::Look)
        {
            UpdateLook(input, deltaTime, keyboardBlocked);
        }
        else if (m_dragMode == DragMode::Orbit)
        {
            UpdateOrbit(input);
        }
        else if (m_dragMode == DragMode::Pan)
        {
            UpdatePan(input);
        }

        // 3. 휠 줌
        UpdateZoom(input, viewportHovered);
    }

    void EditorCamera::Focus(const core::Vec3& target, float radius)
    {
        m_pivot = target;
        float distance = radius * kFocusDistanceScale;
        if (distance < kMinFocusDistance)
        {
            distance = kMinFocusDistance;
        }
        m_distance = Clamp(distance, kMinDistance, kMaxDistance);
    }

    bool EditorCamera::IsDragging() const
    {
        return m_dragMode != DragMode::None;
    }

    core::Vec3 EditorCamera::GetPosition() const
    {
        return m_pivot - GetForward() * m_distance;
    }

    renderer::Camera EditorCamera::GetCamera() const
    {
        renderer::Camera camera = m_lens;
        camera.view = core::Mat4::LookAtLH(GetPosition(), m_pivot, core::Vec3(0.0f, 1.0f, 0.0f));
        return camera;
    }

    void EditorCamera::SetFarPlane(float farPlane)
    {
        if (farPlane < kMinFarPlane)
        {
            farPlane = kMinFarPlane;
        }
        if (farPlane > kMaxFarPlane)
        {
            farPlane = kMaxFarPlane;
        }
        m_lens.farPlane = farPlane;
    }

    float EditorCamera::GetFarPlane() const
    {
        return m_lens.farPlane;
    }

    float EditorCamera::GetDefaultFarPlane()
    {
        // renderer::Camera의 기본값을 그대로 쓴다
        renderer::Camera defaultCamera;
        return defaultCamera.farPlane;
    }

    float EditorCamera::GetMinFarPlane()
    {
        return kMinFarPlane;
    }

    float EditorCamera::GetMaxFarPlane()
    {
        return kMaxFarPlane;
    }

    core::Ray EditorCamera::ScreenPointToRay(float x, float y, float viewportWidth, float viewportHeight) const
    {
        // 1. 픽셀 → -1 ~ 1 (NDC). 화면 y는 아래로 커지고 NDC y는 위로 커져서 뒤집는다
        float ndcX = (x / viewportWidth) * 2.0f - 1.0f;
        float ndcY = 1.0f - (y / viewportHeight) * 2.0f;

        // 2. 카메라 앞 거리 1인 평면에서 그 점의 위치. 화각 절반의 tan이 평면의 반 높이다
        //    투영 행렬의 역행렬을 쓰지 않고, 카메라 축(앞 / 오른쪽 / 위)으로 직접 만든다
        //    (렌더러의 LookAtLH와 같은 축이라서 화면과 정확히 맞는다)
        float halfHeight = std::tan(core::ToRadians(m_lens.verticalFovDegrees) * 0.5f);
        float aspectRatio = viewportWidth / viewportHeight;
        float halfWidth = halfHeight * aspectRatio;

        core::Vec3 direction = GetForward();
        direction = direction + GetRight() * (ndcX * halfWidth);
        direction = direction + GetUp() * (ndcY * halfHeight);

        core::Ray ray;
        ray.origin = GetPosition();
        ray.direction = core::Normalize(direction);
        return ray;
    }

    void EditorCamera::StartDragIfNeeded(const platform::Input& input, bool viewportHovered)
    {
        if (m_dragMode != DragMode::None || !viewportHovered)
        {
            return;
        }

        if (input.IsPressed(platform::MouseButton::Right))
        {
            m_dragMode = DragMode::Look;
        }
        else if (input.IsPressed(platform::MouseButton::Left) && input.IsDown(platform::KeyCode::Alt))
        {
            m_dragMode = DragMode::Orbit;
        }
        else if (input.IsPressed(platform::MouseButton::Middle))
        {
            m_dragMode = DragMode::Pan;
        }
        // Alt 없는 좌클릭은 픽킹용이다 (TODO(M5))
    }

    void EditorCamera::EndDragIfReleased(const platform::Input& input)
    {
        if (m_dragMode == DragMode::Look && !input.IsDown(platform::MouseButton::Right))
        {
            m_dragMode = DragMode::None;
        }
        else if (m_dragMode == DragMode::Orbit && !input.IsDown(platform::MouseButton::Left))
        {
            m_dragMode = DragMode::None;
        }
        else if (m_dragMode == DragMode::Pan && !input.IsDown(platform::MouseButton::Middle))
        {
            m_dragMode = DragMode::None;
        }
    }

    void EditorCamera::UpdateLook(const platform::Input& input, float deltaTime, bool keyboardBlocked)
    {
        // 1. 제자리에서 돌기: 위치를 기억해 두고, 방향을 바꾼 뒤 피벗을 새 방향 앞쪽으로 옮긴다
        core::Vec3 position = GetPosition();
        RotateByMouse(input);
        m_pivot = position + GetForward() * m_distance;

        // 2. WASDQE 비행 (글자 입력 중이면 하지 않는다)
        if (keyboardBlocked)
        {
            return;
        }

        core::Vec3 move(0.0f, 0.0f, 0.0f);
        if (input.IsDown(platform::KeyCode::W))
        {
            move = move + GetForward();
        }
        if (input.IsDown(platform::KeyCode::S))
        {
            move = move - GetForward();
        }
        if (input.IsDown(platform::KeyCode::D))
        {
            move = move + GetRight();
        }
        if (input.IsDown(platform::KeyCode::A))
        {
            move = move - GetRight();
        }
        if (input.IsDown(platform::KeyCode::E))
        {
            move = move + core::Vec3(0.0f, 1.0f, 0.0f);
        }
        if (input.IsDown(platform::KeyCode::Q))
        {
            move = move - core::Vec3(0.0f, 1.0f, 0.0f);
        }

        if (core::Length(move) <= 0.0f)
        {
            return;
        }

        float speed = kFlySpeed;
        if (input.IsDown(platform::KeyCode::Shift))
        {
            speed = speed * kFastFlyMultiplier;
        }

        // 대각선으로 갈 때 더 빨라지지 않게 정규화한다. 피벗을 옮기면 위치도 같이 옮겨진다
        m_pivot = m_pivot + core::Normalize(move) * (speed * deltaTime);
    }

    void EditorCamera::UpdateOrbit(const platform::Input& input)
    {
        // 피벗은 그대로 두고 방향만 바꾸면 피벗을 중심으로 돈다
        RotateByMouse(input);
    }

    void EditorCamera::UpdatePan(const platform::Input& input)
    {
        // 화면이 마우스를 따라오도록 카메라는 반대로 움직인다. 멀리 있을수록 많이 움직인다
        float scale = m_distance * kPanPerPixelPerDistance;
        float deltaX = static_cast<float>(input.GetMouseDeltaX());
        float deltaY = static_cast<float>(input.GetMouseDeltaY());

        m_pivot = m_pivot - GetRight() * (deltaX * scale);
        m_pivot = m_pivot + GetUp() * (deltaY * scale);
    }

    void EditorCamera::UpdateZoom(const platform::Input& input, bool viewportHovered)
    {
        float wheel = input.GetWheelDelta();
        if (wheel == 0.0f)
        {
            return;
        }
        // 다른 패널(Console 등)을 스크롤할 때 카메라가 움직이면 안 된다
        if (!viewportHovered && m_dragMode == DragMode::None)
        {
            return;
        }

        // 거리에 비례해서 줄이면 가까울 때는 조금, 멀 때는 많이 움직여서 자연스럽다
        float distance = m_distance * (1.0f - wheel * kZoomPerWheelStep);
        m_distance = Clamp(distance, kMinDistance, kMaxDistance);
    }

    void EditorCamera::RotateByMouse(const platform::Input& input)
    {
        float deltaX = static_cast<float>(input.GetMouseDeltaX());
        float deltaY = static_cast<float>(input.GetMouseDeltaY());

        // 마우스를 오른쪽으로 → 오른쪽을 본다. 마우스를 위로(deltaY < 0) → 위를 본다
        m_yawDegrees = m_yawDegrees + deltaX * kRotateDegreesPerPixel;
        m_pitchDegrees = m_pitchDegrees - deltaY * kRotateDegreesPerPixel;
        m_pitchDegrees = Clamp(m_pitchDegrees, -kMaxPitchDegrees, kMaxPitchDegrees);

        // yaw가 끝없이 커지지 않게 -180 ~ 180으로 맞춘다
        if (m_yawDegrees > 180.0f)
        {
            m_yawDegrees = m_yawDegrees - 360.0f;
        }
        if (m_yawDegrees < -180.0f)
        {
            m_yawDegrees = m_yawDegrees + 360.0f;
        }
    }

    core::Vec3 EditorCamera::GetForward() const
    {
        // 왼손 좌표계, Y가 위: yaw 0 = +Z, yaw 90 = +X
        float yaw = core::ToRadians(m_yawDegrees);
        float pitch = core::ToRadians(m_pitchDegrees);
        float x = std::cos(pitch) * std::sin(yaw);
        float y = std::sin(pitch);
        float z = std::cos(pitch) * std::cos(yaw);
        return core::Vec3(x, y, z);
    }

    core::Vec3 EditorCamera::GetRight() const
    {
        // 왼손 좌표계에서 (위 x 앞) = 오른쪽
        return core::Normalize(core::Cross(core::Vec3(0.0f, 1.0f, 0.0f), GetForward()));
    }

    core::Vec3 EditorCamera::GetUp() const
    {
        return core::Cross(GetForward(), GetRight());
    }
}
