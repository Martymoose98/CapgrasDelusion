#pragma once

#include <atomic>
#include <cstdint>
#include <vector>

#include <d3d11_1.h>
#include <wrl/client.h>

#include "libtp/rhi/ReferenceObject.h"
#include "libtp/rhi/StateCache.h"
#include "libtp/thread/Thread.h"

namespace tp::rhi
{

class CommandList;
class Device;
class EventTimer;

/**
 * @brief Collects command lists while the last batch is replayed on the thread "CommandExecuteThread". Class name from RTTI. There
 * is one queue for graphics and compute (read).
 */
class CommandQueue
{
public:
    CommandQueue(void) = default;
    ~CommandQueue(void);

    CommandQueue(const CommandQueue&) = delete;
    CommandQueue& operator=(const CommandQueue&) = delete;

    /** @brief 0x14079FD60 (read). */
    bool Initialize(Device& Owner, uint32_t Capacity);

    /** @brief Adds a list to the batch being collected; false when it is full. 0x1407A0490 (read). */
    bool ExecuteCommandList(CommandList& List);

    /** @brief Hands the batch to the thread. The one before must be done: call WaitIdle between two kicks. 0x14079F4E0 (read). */
    void Kick(void);

    /** @brief Waits until the batch is replayed and the GPU has finished it. 0x1407A0650 (read). */
    void WaitIdle(void);

    /**
     * @brief How long the GPU has worked on the last batch that was waited for, in microseconds; 0 before the first, and when its clock was
     * not steady. Retail has the two times apart, slots 29 and 30 of the device (+0x768 and +0x770, read), and works it out where it is
     * needed.
     */
    int64_t GetGpuTimeUs(void) const noexcept { return m_GpuTimeUs; }

    /** @brief Measures the named ranges of the next batches as well, until it is null again. Only while the queue is idle. Ours. */
    void SetEventTimer(EventTimer* Timer) noexcept;

    /** @brief Checks what is bound for each draw of the next batches, until it is null again. Only while the queue is idle. Ours. */
    void SetBindingAudit(BindingAudit* Audit) noexcept { m_Cache.SetAudit(Audit); }

private:
    static void ExecuteThreadEntry(void* Argument);
    void ExecuteThreadMain(void);
    void ReplayBatch(void);
    bool ReadTime(ID3D11Query& Query, uint64_t& Time) const;

    ID3D11DeviceContext* m_pContext = nullptr;
    Microsoft::WRL::ComPtr<ID3D11Query> m_FrameQuery;
    Microsoft::WRL::ComPtr<ID3D11Query> m_BeginQuery; // +0x80
    Microsoft::WRL::ComPtr<ID3D11Query> m_EndQuery;   // +0x88
    int64_t m_GpuTimeUs = 0;
    EventTimer* m_pTimer = nullptr;
    StateCache m_Cache;
    uint32_t m_Capacity = 0;

    // Retail keeps both halves in one ring of 24-byte items {execute, signal or wait; object}. With one immediate context the
    // signals and waits do nothing (read), so ours has only lists.
    thread::Mutex m_CollectLock;
    std::vector<RefPtr<CommandList>> m_Collected;
    std::vector<RefPtr<CommandList>> m_Batch;

    thread::Mutex m_StateLock;
    thread::ConditionVariable m_Kicked;
    thread::ConditionVariable m_Done;
    bool m_bKicked = false;
    bool m_bDone = true;
    bool m_bAlive = true;
    thread::Thread m_Thread;
};

} // namespace tp::rhi
