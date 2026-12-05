#pragma once

namespace le::renderer
{
    // 에디터가 아는 렌더러의 모습. DX12 타입은 하나도 나오지 않는다.
    // [설계] 그래픽스 API가 DX12 하나뿐이라서 RHI 같은 작은 단위 추상화 대신 큰 단위 인터페이스 하나로 감춘다.
    // TODO(M2): RenderScene, ResizeSceneView, GetSceneViewTextureId를 추가한다.
    class IRenderer
    {
    public:
        virtual ~IRenderer() = default;

        // 프레임 시작: 백버퍼를 지우고 그릴 준비를 한다
        virtual void BeginFrame() = 0;

        // 프레임 끝: UI까지 그린 뒤 화면에 내보낸다(Present)
        virtual void EndFrame() = 0;
    };
}
