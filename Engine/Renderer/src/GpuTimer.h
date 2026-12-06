#pragma once

#include "DX12Common.h"
#include "GpuResource.h"

namespace le::renderer
{
    class DX12Device;

    // 한 프레임에 찍을 수 있는 시각(타임스탬프)의 최대 개수
    const uint32_t kMaxGpuTimestamps = 8;

    // GPU 시간 측정 (M18): 커맨드 리스트 중간중간에 "GPU가 여기까지 왔을 때의 시각"을 찍고,
    // 이웃한 두 시각의 차이로 패스마다 걸린 시간을 구한다. 렌더링 경로(포워드 / 디퍼드 / 포워드+)를 비교하려고 만들었다.
    //   1. Mark: 타임스탬프 쿼리 하나 (EndQuery)
    //   2. Resolve: 이번 프레임에 찍은 시각들을 읽기용(readback) 버퍼로 복사하라고 기록
    //   3. ReadMilliseconds: 같은 프레임 번호가 다시 돌아왔을 때(GPU가 끝낸 뒤) 버퍼를 읽는다
    // [설계] GPU 컬링 통계와 같은 방식이라 결과는 2프레임 전 값이다.
    // [주의] CPU 시간이 아니라 GPU가 명령을 실행한 시간이다. 창이 작으면 GPU가 놀아서 거의 0에 가깝게 나올 수 있다.
    class GpuTimer
    {
    public:
        explicit GpuTimer(DX12Device& device);

        GpuTimer(const GpuTimer&) = delete;
        GpuTimer& operator=(const GpuTimer&) = delete;

        bool Init();
        // [주의] GPU를 기다린(WaitIdle) 뒤에 호출한다
        void Shutdown();

        // 이 프레임의 markIndex번째 시각을 찍는다 (0부터 차례대로)
        void Mark(ID3D12GraphicsCommandList* commandList, uint32_t frameIndex, uint32_t markIndex);
        // 이 프레임에 찍은 시각 markCount개를 읽기용 버퍼로 복사하는 명령을 기록한다
        void Resolve(ID3D12GraphicsCommandList* commandList, uint32_t frameIndex, uint32_t markCount);
        // 같은 frameIndex로 지난번에 기록한 결과를 읽는다. outMilliseconds[i] = 시각 i+1 - 시각 i (밀리초)
        // [주의] CommandContext::Begin으로 그 프레임을 기다린 뒤에 부른다. 결과가 없으면 false
        bool ReadMilliseconds(uint32_t frameIndex, float* outMilliseconds, uint32_t intervalCount);

    private:
        DX12Device& m_device;
        ComPtr<ID3D12QueryHeap> m_queryHeap;
        GpuResource m_readback;                 // 프레임마다 kMaxGpuTimestamps개씩 (uint64_t)
        uint32_t m_markCount[kFrameCount];      // 0이면 아직 결과 없음
        uint64_t m_frequency;                   // 1초에 몇 틱인지 (큐마다 다르다)
    };
}
