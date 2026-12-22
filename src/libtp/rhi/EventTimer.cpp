#include "libtp/rhi/EventTimer.h"

#include <algorithm>

#include "capgras/Log.h"
#include "libtp/rhi/Device.h"

namespace tp::rhi
{

static constexpr size_t kNoQuery = static_cast<size_t>(-1);

bool EventTimer::Initialize(Device& Owner)
{
    m_pDevice = &Owner.GetDirect3D();
    m_pContext = &Owner.GetImmediateContext();

    return true;
}

void EventTimer::StartFrame(void)
{
    m_QueryCount = 0;
    m_Marks.clear();
    m_OpenMarks.clear();
    m_bHasFrame = false;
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

void EventTimer::ReadFrame(uint64_t Frequency, double FrameTimeUs)
{
    static constexpr double kUsPerSecond = 1000000.0;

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

    for (const Mark& Each : m_Marks)
    {
        uint64_t Begin = 0;
        uint64_t End = 0;

        if (ReadTime(Each.m_BeginQuery, Begin) && ReadTime(Each.m_EndQuery, End) && End >= Begin)
        {
            Range& Whose = m_Ranges[Each.m_Range];
            Whose.m_FrameTimes.back() += static_cast<double>(End - Begin) * kUsPerSecond / static_cast<double>(Frequency);
            ++Whose.m_CallCount;
        }
    }

    m_FrameTimes.push_back(FrameTimeUs);
    m_ReplayTimes.push_back(m_ReplayTimeUs);
}

} // namespace tp::rhi
