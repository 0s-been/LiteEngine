#pragma once

#include "DX12Common.h"
#include "GpuResource.h"

#include "Core/Math.h"

#include <string>

namespace le::renderer
{
    class DX12Device;
    class DeferredReleaseQueue;

    // 타일 크기(픽셀)와 타일 하나가 쓰는 칸 수. LightCulling.hlsl, Mesh.hlsl과 같아야 한다
    const uint32_t kLightTileSize = 16;
    const uint32_t kLightTileStride = 128; // 빛 수 1칸 + 빛 번호 127칸

    // 포워드+ 빛 컬링 패스 (M19): 프리패스 깊이와 빛 목록으로 타일마다 닿는 빛 목록을 컴퓨트 셰이더로 만든다.
    // 메인 패스의 픽셀 셰이더는 모든 빛 대신 자기 타일의 빛만 계산한다 (Mesh.hlsl ComputeLocalLights).
    // [설계] GpuCullingPass처럼 자기 루트 시그니처와 PSO를 가진다. 결과 버퍼는 메인 패스가 루트 SRV(t13)로 읽는다.
    class LightCullingPass
    {
    public:
        LightCullingPass(DX12Device& device, DeferredReleaseQueue& deferredRelease);

        LightCullingPass(const LightCullingPass&) = delete;
        LightCullingPass& operator=(const LightCullingPass&) = delete;

        // shaderDirectory: LightCulling.hlsl이 있는 폴더 (끝에 \ 포함)
        bool Init(const std::wstring& shaderDirectory);
        // [주의] GPU를 기다린(WaitIdle) 뒤에 호출한다
        void Shutdown();
        bool IsReady() const;

        // 화면 크기에 맞는 타일 수 (가로)
        static uint32_t GetTileCountX(uint32_t screenWidth);

        // depthSrv: 프리패스 깊이 (셰이더가 읽을 수 있는 상태), lightsAddress: 빛 목록(t8과 같은 버퍼)
        // 끝나면 결과 버퍼는 셰이더가 읽을 수 있는 상태다
        bool Cull(ID3D12GraphicsCommandList* commandList, D3D12_GPU_DESCRIPTOR_HANDLE depthSrv, uint64_t lightsAddress,
                  uint32_t lightCount, const core::Mat4& view, const core::Mat4& projection, float nearPlane,
                  float farPlane, uint32_t screenWidth, uint32_t screenHeight);

        // 메인 패스가 t13으로 읽는 결과 버퍼의 GPU 주소 (Init 뒤에는 항상 있다)
        uint64_t GetTileLightsAddress() const;

    private:
        bool CreateRootSignature();
        // 타일 수가 버퍼보다 많아지면 더 크게 다시 만든다 (이전 버퍼는 GPU가 다 쓴 뒤에 해제)
        bool EnsureCapacity(uint32_t tileCount);

        DX12Device& m_device;
        DeferredReleaseQueue& m_deferredRelease;
        ComPtr<ID3D12RootSignature> m_rootSignature;
        ComPtr<ID3D12PipelineState> m_cullPso;
        GpuResource m_tileLights;    // 타일마다 [빛 수, 빛 번호...] (uint)
        uint32_t m_tileCapacity;
        bool m_ready;
    };
}
