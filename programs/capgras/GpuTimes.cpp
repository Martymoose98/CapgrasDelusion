#include "GpuTimes.h"

#include <algorithm>
#include <cstdio>
#include <vector>

#include "capgras/Log.h"
#include "libtp/rhi/Device.h"

using tp::rhi::EventTimer;

static constexpr double kUsPerMs = 1000.0;
static constexpr double kMedian = 0.5;
static constexpr double kNearlyAll = 0.95;

/** @param Part 0 is the shortest of the times, 1 the longest. */
static double GetPercentileMs(std::vector<double> Times, double Part)
{
    if (Times.empty())
    {
        return 0.0;
    }

    const auto Place = Times.begin() + static_cast<ptrdiff_t>(Part * static_cast<double>(Times.size() - 1));
    std::nth_element(Times.begin(), Place, Times.end());

    return *Place / kUsPerMs;
}

static void WriteLine(FILE* File, const char* Kind, uint32_t Depth, const wchar_t* Name, uint32_t CallCount,
                      const std::vector<double>& Times)
{
    fprintf(File, "%s,%u,%ls,%u,%.4f,%.4f\n", Kind, Depth, Name, CallCount, GetPercentileMs(Times, kMedian),
            GetPercentileMs(Times, kNearlyAll));
}

/** @brief A range and, behind it, those that are in it. */
static void WriteRanges(FILE* File, const char* Kind, const std::vector<EventTimer::Range>& Ranges, size_t Parent)
{
    for (size_t Index = 0; Index < Ranges.size(); ++Index)
    {
        if (Ranges[Index].m_Parent == Parent)
        {
            WriteLine(File, Kind, Ranges[Index].m_Depth + 1, Ranges[Index].m_Name.c_str(), Ranges[Index].m_CallCount,
                      Ranges[Index].m_FrameTimes);
            WriteRanges(File, Kind, Ranges, Index);
        }
    }
}

static void WriteTimer(FILE* File, const char* Kind, const EventTimer& Timer)
{
    WriteLine(File, Kind, 0, L"frame", 1, Timer.GetFrameTimes());
    WriteLine(File, Kind, 0, L"replay on the CPU", 1, Timer.GetReplayTimes());
    WriteLine(File, Kind, 0, L"head start of the replay", 1, Timer.GetHeadStartTimes());
    WriteLine(File, Kind, 0, L"readbacks", 1, Timer.GetPauseTimes());
    WriteRanges(File, Kind, Timer.GetRanges(), EventTimer::kNoParent);
}

void GpuTimes::Start(tp::rhi::Device& Device, EventTimer::Kind What, std::optional<EventTimer>& Timer)
{
    Timer.emplace();
    m_bHasFailed = !Timer->Initialize(Device, What);
    m_bIsDone = m_bHasFailed;
    Device.SetEventTimer(m_bHasFailed ? nullptr : &*Timer);
}

void GpuTimes::Update(tp::rhi::Device& Device, uint64_t DrawnFrames)
{
    const uint64_t FirstOfWork = m_FrameCount / 2;
    const uint64_t FirstAsRun = m_FrameCount / 4 * 3;

    if (m_Path.empty() || m_bIsDone || DrawnFrames < FirstOfWork)
    {
        return;
    }

    if (!m_Work.has_value())
    {
        Start(Device, EventTimer::Kind::Work, m_Work);
    }
    else if (!m_AsRun.has_value() && DrawnFrames >= FirstAsRun)
    {
        Start(Device, EventTimer::Kind::AsRun, m_AsRun);
    }
    else if (DrawnFrames >= m_FrameCount)
    {
        Device.SetEventTimer(nullptr);
        m_bIsDone = true;
        m_bHasFailed = !m_AsRun.has_value() || !Write(Device);
        m_Work.reset(); // before the device is gone
        m_AsRun.reset();
    }
}

bool GpuTimes::Write(const tp::rhi::Device& Device) const
{
    FILE* File = nullptr;

    if (fopen_s(&File, m_Path.c_str(), "w") != 0 || File == nullptr)
    {
        capgras::Log("cannot write the GPU's times");
        return false;
    }

    const std::wstring Name = Device.GetAdapterName();
    fprintf(File, "# %ls\nkind,depth,name,calls,median_ms,p95_ms\n", Name.c_str());
    WriteTimer(File, "work", *m_Work);
    WriteTimer(File, "as run", *m_AsRun);
    fclose(File);
    capgras::Log("the times of %zu and %zu frames on %ls have been written", m_Work->GetFrameTimes().size(),
                 m_AsRun->GetFrameTimes().size(), Name.c_str());

    return !m_Work->GetFrameTimes().empty() && !m_AsRun->GetFrameTimes().empty();
}
