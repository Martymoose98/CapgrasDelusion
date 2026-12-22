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

    static constexpr size_t kNoParent = static_cast<size_t>(-1);

    bool Initialize(Device& Owner);

    /** @brief On the thread that replays: a frame, and the ranges in it. */
    void StartFrame(void);
    void Begin(const wchar_t* Name);
    void End(void);

    /** @brief How long the replay itself took on the CPU. When the GPU takes as long, it may have been waiting for commands. */
    void EndFrame(double ReplayTimeUs);

    /** @brief Once the GPU is done with the frame. A Frequency of 0 says that its clock was not steady: the frame does not count. */
    void ReadFrame(uint64_t Frequency, double FrameTimeUs);

    /** @brief In the order in which they were met first; a range comes behind the one that it is in. */
    const std::vector<Range>& GetRanges(void) const noexcept { return m_Ranges; }
    const std::vector<double>& GetFrameTimes(void) const noexcept { return m_FrameTimes; }
    const std::vector<double>& GetReplayTimes(void) const noexcept { return m_ReplayTimes; }

private:
    /** @brief One Begin with its End. */
    struct Mark
    {
        size_t m_Range = 0;
        size_t m_BeginQuery = 0;
        size_t m_EndQuery = 0;
    };

    size_t FindRange(const wchar_t* Name, size_t Parent);
    size_t AskForTime(void);
    bool ReadTime(size_t Query, uint64_t& Time) const;

    ID3D11Device* m_pDevice = nullptr;
    ID3D11DeviceContext* m_pContext = nullptr;
    std::vector<Microsoft::WRL::ComPtr<ID3D11Query>> m_Queries; // as many as a frame has needed so far
    size_t m_QueryCount = 0;                                    // of them, in this frame

    std::vector<Mark> m_Marks;
    std::vector<size_t> m_OpenMarks;
    double m_ReplayTimeUs = 0.0;
    bool m_bHasFrame = false;

    std::vector<Range> m_Ranges;
    std::vector<double> m_FrameTimes;
    std::vector<double> m_ReplayTimes;
};

} // namespace tp::rhi
