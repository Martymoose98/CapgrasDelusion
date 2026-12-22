#include "libtp/rhi/CommandQueue.h"

#include "capgras/Log.h"
#include "libtp/rhi/Device.h"

namespace tp::rhi
{

static constexpr uint32_t kBigFrameCommands = 2000; // 0x14079F840 compares with 0x7D0

bool CommandQueue::Initialize(Device& Owner, uint32_t Capacity)
{
    m_pContext = &Owner.GetImmediateContext();
    m_Capacity = Capacity;
    m_Cache.Initialize(Owner);

    const D3D11_QUERY_DESC Query = { D3D11_QUERY_TIMESTAMP_DISJOINT, 0 };

    if (FAILED(Owner.GetDirect3D().CreateQuery(&Query, &m_FrameQuery)))
    {
        capgras::Log("no query for the end of a frame");
        return false;
    }

    // Once around, so that the first WaitIdle finds an answer.
    m_pContext->Begin(m_FrameQuery.Get());
    m_pContext->End(m_FrameQuery.Get());
    WaitIdle();

    return m_Thread.Start(&ExecuteThreadEntry, this, "CommandExecuteThread");
}

CommandQueue::~CommandQueue(void)
{
    m_StateLock.Lock();
    m_bAlive = false;
    m_bKicked = true;
    m_StateLock.Unlock();
    m_Kicked.NotifyOne();

    m_Thread.Join();
}

bool CommandQueue::ExecuteCommandList(CommandList& List)
{
    m_CollectLock.Lock();
    const bool HasRoom = m_Collected.size() < m_Capacity;

    if (HasRoom)
    {
        List.AddRef();
        m_Collected.push_back(RefPtr<CommandList>::Adopt(&List));
    }

    m_CollectLock.Unlock();

    if (!HasRoom)
    {
        capgras::Log("the command queue is full: %u lists", m_Capacity);
    }

    return HasRoom;
}

void CommandQueue::Kick(void)
{
    m_CollectLock.Lock();
    m_Batch.swap(m_Collected);
    m_CollectLock.Unlock();

    m_StateLock.Lock();
    m_bDone = false;
    m_bKicked = true;
    m_StateLock.Unlock();
    m_Kicked.NotifyOne();
}

void CommandQueue::WaitIdle(void)
{
    m_StateLock.Lock();

    while (!m_bDone)
    {
        m_Done.Wait(m_StateLock);
    }

    m_StateLock.Unlock();

    D3D11_QUERY_DATA_TIMESTAMP_DISJOINT Answer = {};

    // Retail waits for S_OK and so for ever after a lost device; ours stops at an error.
    while (m_pContext->GetData(m_FrameQuery.Get(), &Answer, sizeof(Answer), 0) == S_FALSE)
    {
        Sleep(1);
    }
}

void CommandQueue::ExecuteThreadEntry(void* Argument)
{
    static_cast<CommandQueue*>(Argument)->ExecuteThreadMain();
}

/** @brief 0x14079F840 (read). */
void CommandQueue::ExecuteThreadMain(void)
{
    while (true)
    {
        m_StateLock.Lock();

        while (!m_bKicked)
        {
            m_Kicked.Wait(m_StateLock);
        }

        const bool IsAlive = m_bAlive;
        m_StateLock.Unlock();

        if (!IsAlive)
        {
            break;
        }

        ReplayBatch();

        m_StateLock.Lock();
        m_bKicked = false;
        m_bDone = true;
        m_StateLock.Unlock();
        m_Done.NotifyOne();
    }
}

/** @brief 0x14079F6F0 (read). */
void CommandQueue::ReplayBatch(void)
{
    uint32_t CommandCount = 0;

    for (const RefPtr<CommandList>& List : m_Batch)
    {
        CommandCount += List->GetCommandCount();
    }

    if (CommandCount >= kBigFrameCommands)
    {
        capgras::NotBuilt(0x14079F2F0, "CommandDeferredThread, which shares the replay of a frame with 2,000 commands or more");
    }

    m_pContext->Begin(m_FrameQuery.Get());

    for (const RefPtr<CommandList>& List : m_Batch)
    {
        m_Cache.Reset();
        List->Replay(m_Cache);
    }

    m_pContext->End(m_FrameQuery.Get());
    m_Batch.clear();
}

} // namespace tp::rhi
