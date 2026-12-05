#pragma once

#include "DX12Common.h"
#include "GpuResource.h"

namespace le::renderer
{
    class DX12Device;
    class DescriptorAllocator;
    class DeferredReleaseQueue;

    // 텍스처 하나가 컬러 타깃(RTV)으로 쓰이는지, 깊이 타깃(DSV)으로 쓰이는지
    enum class RenderTextureKind
    {
        Color,
        Depth
    };

    // 씬 뷰 크기를 따라가는 오프스크린 텍스처 하나와 그 RTV(또는 DSV), SRV.
    // 프리패스의 노멀 / 깊이, SSAO 결과처럼 "그린 다음 다른 패스가 읽는" 텍스처에 쓴다.
    // [설계] M9에서 같은 생성 / 리사이즈 코드가 네 번 필요해져서 만들었다. 기존 SceneViewTarget은 MSAA와 ImGui 연결이
    //        섞여 있어서 이 클래스로 바꾸지 않았다.
    // 평소 상태는 PIXEL_SHADER_RESOURCE이고, BeginWrite ~ EndWrite 사이에만 타깃 상태가 된다.
    class RenderTexture
    {
    public:
        // targetAllocator: Color면 RTV 힙, Depth면 DSV 힙
        RenderTexture(DX12Device& device, DescriptorAllocator& targetAllocator, DescriptorAllocator& srvAllocator,
                      DeferredReleaseQueue& deferredRelease);

        RenderTexture(const RenderTexture&) = delete;
        RenderTexture& operator=(const RenderTexture&) = delete;

        // kind가 Depth면 format은 무시하고 씬 깊이와 같은 포맷(TYPELESS + D32 / R32)을 쓴다
        // clearValue: Color는 RGBA 4개 모두, Depth는 [0]만 쓴다
        bool Init(RenderTextureKind kind, DXGI_FORMAT format, const float clearValue[4], const wchar_t* debugName);
        // [주의] GPU를 기다린 뒤에 부른다. 바로 해제한다
        void Shutdown();

        // 크기가 같으면 아무것도 하지 않는다. 이전 텍스처와 SRV는 GPU가 다 쓴 뒤에 해제한다
        bool Resize(uint32_t width, uint32_t height);
        bool IsReady() const;

        // 타깃 상태로 바꾸고 지운다. 렌더 타깃 지정은 부르는 쪽이 한다 (여러 장을 같이 묶을 수 있게)
        void BeginWrite(ID3D12GraphicsCommandList* commandList);
        // 다시 PIXEL_SHADER_RESOURCE로
        void EndWrite(ID3D12GraphicsCommandList* commandList);

        D3D12_CPU_DESCRIPTOR_HANDLE GetTargetView() const; // RTV 또는 DSV
        D3D12_GPU_DESCRIPTOR_HANDLE GetSrv() const;
        uint32_t GetWidth() const;
        uint32_t GetHeight() const;

    private:
        bool CreateTexture(uint32_t width, uint32_t height);
        void ReleaseTextureLater();

        DX12Device& m_device;
        DescriptorAllocator& m_targetAllocator;
        DescriptorAllocator& m_srvAllocator;
        DeferredReleaseQueue& m_deferredRelease;

        RenderTextureKind m_kind;
        DXGI_FORMAT m_format;
        float m_clearValue[4];
        const wchar_t* m_debugName;

        GpuResource m_texture;
        uint32_t m_targetIndex;
        bool m_hasTarget;
        uint32_t m_srvIndex;
        bool m_hasSrv;
        uint32_t m_width;
        uint32_t m_height;
    };
}
