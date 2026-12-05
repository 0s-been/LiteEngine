#pragma once

namespace le::platform
{
    class Window;
}

namespace le::renderer
{
    class DX12Renderer;
}

namespace le::app
{
    // ImGui 컨텍스트를 만들고 Win32 / DX12 백엔드를 연결한다. 프레임 시작과 그리기를 맡는다.
    // [설계] 백엔드는 HWND, ID3D12Device 같은 구체 타입이 필요해서, 모든 것을 아는 App에만 둔다.
    //        Editor의 View들은 ImGui 함수만 쓰고 백엔드는 모른다.
    class ImGuiLayer
    {
    public:
        ImGuiLayer(platform::Window& window, renderer::DX12Renderer& renderer);
        ~ImGuiLayer();

        ImGuiLayer(const ImGuiLayer&) = delete;
        ImGuiLayer& operator=(const ImGuiLayer&) = delete;

        bool Init();
        void Shutdown();

        // 패널을 그리기 전에 호출
        void BeginFrame();
        // renderer.BeginFrame() 다음, renderer.EndFrame() 전에 호출 (커맨드 리스트가 열려 있어야 한다)
        void Render();

        // UI가 글자 입력 칸을 잡고 있나. 이때는 단축키와 카메라 키를 막는다 (입력 분배)
        bool IsTextInputActive() const;

    private:
        platform::Window& m_window;
        renderer::DX12Renderer& m_renderer;
        bool m_initialized;
    };
}
