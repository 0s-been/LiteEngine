#pragma once

#include "Core/Geometry.h"
#include "Core/Math.h"
#include "Renderer/Camera.h"

namespace le::platform
{
    class Input;
}

namespace le::editor
{
    // 씬 뷰 카메라와 그 조작 (03_Features.md F5 표).
    // [설계] 카메라를 "피벗(바라보는 점) + 방향(yaw, pitch) + 거리"로 표현한다.
    //        카메라 위치 = 피벗 - 앞방향 * 거리.
    //        궤도 회전은 피벗을 고정하고 방향만, 둘러보기는 위치를 고정하고 방향을 바꾼 뒤 피벗을 다시 계산한다.
    //        한 가지 표현으로 조작 다섯 개를 다 처리할 수 있어서 이렇게 골랐다.
    // [설계] 결과는 renderer::Camera(뷰 행렬 + 투영 값)로 내보낸다. Editor가 Renderer에서 아는 유일한 타입이다.
    class EditorCamera
    {
    public:
        EditorCamera();

        EditorCamera(const EditorCamera&) = delete;
        EditorCamera& operator=(const EditorCamera&) = delete;

        // viewportHovered: 마우스가 씬 뷰 이미지 위에 있나 (드래그를 시작할 때만 본다)
        // keyboardBlocked: UI가 글자 입력 중이라 키보드를 쓰면 안 되나
        void Update(const platform::Input& input, float deltaTime, bool viewportHovered, bool keyboardBlocked);

        // target을 바라보고, 크기(radius)가 화면에 알맞게 들어오는 거리로 간다 (F 키)
        void Focus(const core::Vec3& target, float radius);

        // 지금 마우스로 조작하는 중인가
        bool IsDragging() const;

        // 씬 뷰 이미지 위의 점(왼쪽 위 기준 픽셀)을 지나는 월드 레이. 방향은 정규화되어 있다
        core::Ray ScreenPointToRay(float x, float y, float viewportWidth, float viewportHeight) const;

        core::Vec3 GetPosition() const;
        renderer::Camera GetCamera() const;

        // 절두체 길이 = 먼 평면(far)까지의 거리. 이보다 먼 것은 그려지지 않고 컬링 수에 들어간다.
        // kMinFarPlane ~ kMaxFarPlane으로 자른다 (Render Settings > Camera)
        void SetFarPlane(float farPlane);
        float GetFarPlane() const;
        static float GetDefaultFarPlane();
        static float GetMinFarPlane();
        static float GetMaxFarPlane();

    private:
        enum class DragMode
        {
            None,
            Look,   // 우클릭: 제자리에서 둘러보기 (+ WASDQE 비행)
            Orbit,  // Alt + 좌클릭: 피벗을 중심으로 돌기
            Pan     // 휠 클릭: 평행 이동
        };

        void StartDragIfNeeded(const platform::Input& input, bool viewportHovered);
        void EndDragIfReleased(const platform::Input& input);
        void UpdateLook(const platform::Input& input, float deltaTime, bool keyboardBlocked);
        void UpdateOrbit(const platform::Input& input);
        void UpdatePan(const platform::Input& input);
        void UpdateZoom(const platform::Input& input, bool viewportHovered);
        void RotateByMouse(const platform::Input& input);

        core::Vec3 GetForward() const;
        core::Vec3 GetRight() const;
        core::Vec3 GetUp() const;

        core::Vec3 m_pivot;
        float m_yawDegrees;    // 0이면 +Z를 본다. 늘어나면 오른쪽으로 돈다
        float m_pitchDegrees;  // 0이면 수평. +면 위를 본다
        float m_distance;      // 피벗까지 거리
        DragMode m_dragMode;
        renderer::Camera m_lens; // 화각 / near / far (뷰 행렬은 GetCamera에서 채운다)
    };
}
