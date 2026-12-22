#include "libtp/rhi/EventTimer.h"

#include <algorithm>

#include "capgras/Log.h"
#include "libtp/rhi/Device.h"

namespace tp::rhi
{

static constexpr size_t kNoQuery = static_cast<size_t>(-1);

bool EventTimer::Initialize(Device& Owner, Kind What)
{
    m_Kind = What;
    m_pDevice = &Owner.GetDirect3D();
    m_pContext = &Owner.GetImmediateContext();

    static constexpr UINT kCopySize = 64 * 1024 * 1024;
    static constexpr D3D11_BUFFER_DESC kDesc = { kCopySize, D3D11_USAGE_DEFAULT, D3D11_BIND_VERTEX_BUFFER, 0, 0, 0 };

    for (Microsoft::WRL::ComPtr<ID3D11Buffer>& Each : m_CopyBuffers)
    {
        if (FAILED(m_pDevice->CreateBuffer(&kDesc, nullptr, &Each)))
        {
            capgras::Log("no buffers for the head start of the replay");
            return false;
        }
    }

    return true;
}

void EventTimer::StartFrame(void)
{
    m_QueryCount = 0;
    m_Marks.clear();
    m_OpenMarks.clear();
    m_Pauses.clear();
    m_bHasFrame = false;

    m_HeadStart.m_BeginQuery = AskForTime();
    KeepBusy();
    m_HeadStart.m_EndQuery = AskForTime();
}

/** @brief Each copy reads what the one before has written, so they cannot run side by side. */
void EventTimer::KeepBusy(void)
{
    static constexpr uint32_t kCopyCount = 40;

    if (m_Kind == Kind::AsRun)
    {
        return;
    }

    for (uint32_t Copy = 0; Copy < kCopyCount; ++Copy)
    {
        m_pContext->CopyResource(m_CopyBuffers[(Copy + 1) % 2].Get(), m_CopyBuffers[Copy % 2].Get());
    }

    // The time that is asked for next does not wait for the last copy. One of a few bytes that needs its result does.
    static constexpr D3D11_BOX kFewBytes = { 0, 0, 0, sizeof(uint32_t), 1, 1 };
    ID3D11Buffer* Written = m_CopyBuffers[kCopyCount % 2].Get();
    ID3D11Buffer* Other = m_CopyBuffers[(kCopyCount + 1) % 2].Get();
    m_pContext->CopySubresourceRegion(Other, 0, 0, 0, 0, Written, 0, &kFewBytes);
}

void EventTimer::BeginPause(void)
{
    Pause New;
    New.m_Span.m_BeginQuery = AskForTime();
    New.m_Span.m_EndQuery = kNoQuery;
    New.m_OpenMarks = m_OpenMarks;
    m_Pauses.push_back(std::move(New));
}

void EventTimer::EndPause(void)
{
    KeepBusy();
    m_Pauses.back().m_Span.m_EndQuery = AskForTime();
}

size_t EventTimer::AskForTime(void)
{
    if (m_QueryCount == m_Queries.size())
    {
        static constexpr D3D11_QUERY_DESC kDesc = { D3D11_QUERY_TIMESTAMP, 0 };
        Microsoft::WRL::ComPtr<ID3D11Query> Query;

        if (FAILED(m_pDevice->CreateQuery(&kDesc, &Query)))
        {
            capgras::Log("no query for the time of an event");
            return kNoQuery;
        }

        m_Queries.push_back(std::move(Query));
    }

    m_pContext->End(m_Queries[m_QueryCount].Get());

    return m_QueryCount++;
}

size_t EventTimer::FindRange(const wchar_t* Name, size_t Parent)
{
    const auto Found = std::find_if(m_Ranges.begin(), m_Ranges.end(),
                                    [&](const Range& Known) { return Known.m_Parent == Parent && Known.m_Name == Name; });

    if (Found != m_Ranges.end())
    {
        return static_cast<size_t>(Found - m_Ranges.begin());
    }

    Range New;
    New.m_Name = Name;
    New.m_Parent = Parent;
    New.m_Depth = Parent == kNoParent ? 0 : m_Ranges[Parent].m_Depth + 1;
    New.m_FrameTimes.resize(m_FrameTimes.size()); // it took no time in the frames before
    m_Ranges.push_back(std::move(New));

    return m_Ranges.size() - 1;
}

void EventTimer::Begin(const wchar_t* Name)
{
    const size_t Parent = m_OpenMarks.empty() ? kNoParent : m_Marks[m_OpenMarks.back()].m_Range;

    Mark New;
    New.m_Range = FindRange(Name, Parent);
    New.m_BeginQuery = AskForTime();
    New.m_EndQuery = kNoQuery;

    m_OpenMarks.push_back(m_Marks.size());
    m_Marks.push_back(New);
}

void EventTimer::End(void)
{
    if (!m_OpenMarks.empty())
    {
        m_Marks[m_OpenMarks.back()].m_EndQuery = AskForTime();
        m_OpenMarks.pop_back();
    }
}

void EventTimer::EndFrame(double ReplayTimeUs)
{
    m_ReplayTimeUs = ReplayTimeUs;
    m_bHasFrame = true;
}

bool EventTimer::ReadTime(size_t Query, uint64_t& Time) const
{
    if (Query == kNoQuery)
    {
        return false;
    }

    HRESULT Result = S_FALSE;

    while ((Result = m_pContext->GetData(m_Queries[Query].Get(), &Time, sizeof(Time), 0)) == S_FALSE)
    {
        Sleep(1);
    }

    return SUCCEEDED(Result);
}

/** @brief In microseconds; below 0 when there is none. */
double EventTimer::ReadSpan(const Mark& Span, uint64_t Frequency) const
{
    static constexpr double kUsPerSecond = 1000000.0;

    uint64_t Begin = 0;
    uint64_t End = 0;
    const bool HasTimes = ReadTime(Span.m_BeginQuery, Begin) && ReadTime(Span.m_EndQuery, End) && End >= Begin;

    return HasTimes ? static_cast<double>(End - Begin) * kUsPerSecond / static_cast<double>(Frequency) : -1.0;
}

void EventTimer::ReadFrame(uint64_t Frequency, double FrameTimeUs)
{
    if (!m_bHasFrame)
    {
        return; // somebody waits twice for the same frame
    }

    m_bHasFrame = false;

    if (Frequency == 0)
    {
        return;
    }

    for (Range& Each : m_Ranges)
    {
        Each.m_FrameTimes.push_back(0.0);
        Each.m_CallCount = 0;
    }

    std::vector<double> Interruptions(m_Marks.size());
    double PauseTime = 0.0;

    for (const Pause& Each : m_Pauses)
    {
        const double Time = std::max(ReadSpan(Each.m_Span, Frequency), 0.0);
        PauseTime += Time;

        for (const size_t Interrupted : Each.m_OpenMarks)
        {
            Interruptions[Interrupted] += m_Kind == Kind::Work ? Time : 0.0;
        }
    }

    for (size_t Index = 0; Index < m_Marks.size(); ++Index)
    {
        const double Time = ReadSpan(m_Marks[Index], Frequency);

        if (Time >= 0.0)
        {
            Range& Whose = m_Ranges[m_Marks[Index].m_Range];
            Whose.m_FrameTimes.back() += Time - Interruptions[Index];
            ++Whose.m_CallCount;
        }
    }

    m_PauseTimes.push_back(PauseTime);
    m_HeadStartTimes.push_back(std::max(ReadSpan(m_HeadStart, Frequency), 0.0));
    m_FrameTimes.push_back(m_Kind == Kind::Work ? FrameTimeUs - PauseTime : FrameTimeUs);
    m_ReplayTimes.push_back(m_ReplayTimeUs);
}

} // namespace tp::rhi
