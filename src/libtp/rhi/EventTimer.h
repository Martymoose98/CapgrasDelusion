#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include <d3d11_1.h>
#include <wrl/client.h>

namespace tp::rhi
{

class Device;

/**
 * @brief How long the GPU works on each named range of a frame (CommandList::BeginEvent), by two timestamps each. Ours: that retail
 * measures nothing but whole frames is inferred. Ranges of the same name in the same place count as one; a range lasts from the end of
 * the work before it to the end of its own, so that what runs side by side counts for the one that ends later.
 *
 * A GPU that is faster than the replay waits for its commands, and the wait would count for the range that is open. So each frame begins
 * with copies that nobody needs: while they run, the replay gets ahead. The same after a readback, for which the replay waits until the GPU
 * is done. Neither is in the frame's time or in a range's. The numbers hold when the copies took longer than the replay.
 */
class EventTimer
{
public:
    /** @brief One range, over all frames that were measured. */
    struct Range
    {
        std::wstring m_Name;
        size_t m_Parent = kNoParent;
        uint32_t m_Depth = 0;
        uint32_t m_CallCount = 0;         // in the last frame
        std::vector<double> m_FrameTimes; // microseconds, one per frame
    };

    /** @brief What the times are of. */
    enum class Kind
    {
        Work, // with the copies, and without what the GPU waits for
        AsRun // no copies, and everything counts
    };

    static constexpr size_t kNoParent = static_cast<size_t>(-1);

    bool Initialize(Device& Owner, Kind What);

    /** @brief On the thread that replays: the copies in front of a frame, and the ranges in it. */
    void StartFrame(void);
    void Begin(const wchar_t* Name);
    void End(void);

    /** @brief A readback, and the copies that follow it. It is no part of the work. */
    void BeginPause(void);
    void EndPause(void);

    /** @param ReplayTimeUs how long the replay itself took on the CPU. */
    void EndFrame(double ReplayTimeUs);

    /** @brief Once the GPU is done with the frame. A Frequency of 0 says that its clock was not steady: the frame does not count. */
    void ReadFrame(uint64_t Frequency, double FrameTimeUs);

    /** @brief In the order in which they were met first; a range comes behind the one that it is in. */
    const std::vector<Range>& GetRanges(void) const noexcept { return m_Ranges; }
    const std::vector<double>& GetFrameTimes(void) const noexcept { return m_FrameTimes; }
    const std::vector<double>& GetReplayTimes(void) const noexcept { return m_ReplayTimes; }
    const std::vector<double>& GetHeadStartTimes(void) const noexcept { return m_HeadStartTimes; }
    const std::vector<double>& GetPauseTimes(void) const noexcept { return m_PauseTimes; }

private:
    /** @brief One Begin with its End. */
    struct Mark
    {
        size_t m_Range = 0;
        size_t m_BeginQuery = 0;
        size_t m_EndQuery = 0;
    };

    struct Pause
    {
        Mark m_Span;
        std::vector<size_t> m_OpenMarks; // those that it interrupts
    };

    size_t FindRange(const wchar_t* Name, size_t Parent);
    void KeepBusy(void);
    size_t AskForTime(void);
    bool ReadTime(size_t Query, uint64_t& Time) const;
    double ReadSpan(const Mark& Span, uint64_t Frequency) const;

    Kind m_Kind = Kind::Work;
    ID3D11Device* m_pDevice = nullptr;
    ID3D11DeviceContext* m_pContext = nullptr;
    std::vector<Microsoft::WRL::ComPtr<ID3D11Query>> m_Queries; // as many as a frame has needed so far
    size_t m_QueryCount = 0;                                    // of them, in this frame

    Microsoft::WRL::ComPtr<ID3D11Buffer> m_CopyBuffers[2];
    Mark m_HeadStart;
    std::vector<Mark> m_Marks;
    std::vector<size_t> m_OpenMarks;
    std::vector<Pause> m_Pauses;
    double m_ReplayTimeUs = 0.0;
    bool m_bHasFrame = false;

    std::vector<Range> m_Ranges;
    std::vector<double> m_FrameTimes;
    std::vector<double> m_ReplayTimes;
    std::vector<double> m_HeadStartTimes;
    std::vector<double> m_PauseTimes;
};

} // namespace tp::rhi
