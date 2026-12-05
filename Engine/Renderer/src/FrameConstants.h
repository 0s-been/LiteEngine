#pragma once

#include "DX12Common.h"

namespace le::renderer
{
    class DX12Device;

    // 상수 버퍼 데이터를 올리는 업로드 버퍼. 프레임마다 영역을 따로 두고, 앞에서부터 잘라서 쓴다.
    // M7부터 GPU 인스턴싱의 인스턴스 배열(StructuredBuffer)도 여기에 한 번에 올린다 (256바이트 정렬이라 그대로 쓸 수 있다).
    // [설계] 오브젝트마다 상수 버퍼 리소스를 만들지 않고, 큰 버퍼 하나를 256바이트 단위로 나눠 쓴다.
    //        프레임이 바뀌면 그 프레임 영역을 처음부터 다시 쓴다.
    // [주의] 이 프레임 영역을 다시 쓰는 건 GPU가 지난번 같은 프레임을 다 끝낸 뒤여야 한다.
    //        CommandContext::Begin이 그걸 기다린 다음에 BeginFrame을 호출한다.
    class FrameConstants
    {
    public:
        explicit FrameConstants(DX12Device& device);
        ~FrameConstants();

        FrameConstants(const FrameConstants&) = delete;
        FrameConstants& operator=(const FrameConstants&) = delete;

        bool Init(uint32_t bytesPerFrame);
        void Shutdown();

        void BeginFrame(uint32_t frameIndex);

        // data를 복사하고 그 위치의 GPU 주소를 돌려준다. 이번 프레임 공간이 모자라면 0
        uint64_t Push(const void* data, uint32_t size);

    private:
        DX12Device& m_device;
        ComPtr<ID3D12Resource> m_buffer;
        uint8_t* m_mappedData;      // Map 해 둔 CPU 주소 (업로드 힙은 계속 Map 해 둬도 된다)
        uint32_t m_bytesPerFrame;
        uint32_t m_frameStart;      // 이번 프레임 영역의 시작 위치
        uint32_t m_usedBytes;       // 이번 프레임에서 쓴 양
    };
}
