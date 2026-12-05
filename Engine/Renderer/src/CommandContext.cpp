#include "CommandContext.h"

#include "DX12Device.h"

namespace le::renderer
{
    CommandContext::CommandContext(DX12Device& device)
        : m_device(device)
        , m_frameFenceValues{ 0, 0 }
        , m_currentFrame(0)
    {
    }

    bool CommandContext::Init()
    {
        ID3D12Device* device = m_device.GetDevice();

        // 1. 프레임마다 Allocator 하나
        for (uint32_t i = 0; i < kFrameCount; ++i)
        {
            LE_HR(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&m_allocators[i])));
            if (i == 0)
            {
                m_allocators[i]->SetName(L"CommandAllocator0");
            }
            else
            {
                m_allocators[i]->SetName(L"CommandAllocator1");
            }
        }

        // 2. 커맨드 리스트는 하나를 돌려 쓴다
        LE_HR(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, m_allocators[0].Get(), nullptr,
                                        IID_PPV_ARGS(&m_list)));
        m_list->SetName(L"CommandList");
        // 만들자마자 열린 상태라서 닫아 둔다. Begin에서 Reset으로 연다
        LE_HR(m_list->Close());
        return true;
    }

    void CommandContext::Shutdown()
    {
        m_list.Reset();
        for (uint32_t i = 0; i < kFrameCount; ++i)
        {
            m_allocators[i].Reset();
        }
    }

    void CommandContext::Begin(uint32_t frameIndex)
    {
        m_currentFrame = frameIndex;

        // 1. 이 Allocator로 기록했던 지난 명령을 GPU가 다 실행했는지 기다린다
        m_device.WaitForFenceValue(m_frameFenceValues[frameIndex]);

        // 2. 기록 시작
        ID3D12CommandAllocator* allocator = m_allocators[frameIndex].Get();
        LE_HR(allocator->Reset());
        LE_HR(m_list->Reset(allocator, nullptr));
    }

    void CommandContext::Submit()
    {
        LE_HR(m_list->Close());
        ID3D12CommandList* lists[1] = { m_list.Get() };
        m_device.GetQueue()->ExecuteCommandLists(1, lists);
    }

    void CommandContext::SetFrameFenceValue(uint64_t fenceValue)
    {
        m_frameFenceValues[m_currentFrame] = fenceValue;
    }

    ID3D12GraphicsCommandList* CommandContext::GetList() const
    {
        return m_list.Get();
    }
}
