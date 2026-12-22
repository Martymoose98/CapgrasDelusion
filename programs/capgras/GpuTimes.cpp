#include "GpuTimes.h"

#include <algorithm>
#include <cstdio>

#include "capgras/Log.h"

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

static void WriteLine(FILE* File, uint32_t Depth, const wchar_t* Name, uint32_t CallCount, const std::vector<double>& Times)
{
    fprintf(File, "%u,%ls,%u,%.4f,%.4f\n", Depth, Name, CallCount, GetPercentileMs(Times, kMedian), GetPercentileMs(Times, kNearlyAll));
}

/** @brief A range and, behind it, those that are in it. */
static void WriteRanges(FILE* File, const std::vector<tp::rhi::EventTimer::Range>& Ranges, size_t Parent)
{
    for (size_t Index = 0; Index < Ranges.size(); ++Index)
    {
        if (Ranges[Index].m_Parent == Parent)
        {
            WriteLine(File, Ranges[Index].m_Depth + 1, Ranges[Index].m_Name.c_str(), Ranges[Index].m_CallCount, Ranges[Index].m_FrameTimes);
            WriteRanges(File, Ranges, Index);
        }
    }
}

bool WriteGpuTimes(const tp::rhi::EventTimer& Timer, const std::vector<double>& UsualFrameTimes, const char* Path)
{
    FILE* File = nullptr;

    if (fopen_s(&File, Path, "w") != 0 || File == nullptr)
    {
        capgras::Log("cannot write the GPU's times");
        return false;
    }

    fprintf(File, "depth,name,calls,median_ms,p95_ms\n");
    WriteLine(File, 0, L"frame", 1, Timer.GetFrameTimes());
    WriteLine(File, 0, L"replay on the CPU", 1, Timer.GetReplayTimes());
    WriteLine(File, 0, L"head start of the replay", 1, Timer.GetHeadStartTimes());
    WriteLine(File, 0, L"readbacks and what follows them", 1, Timer.GetPauseTimes());
    WriteLine(File, 0, L"frame as it runs without a timer", 1, UsualFrameTimes);
    WriteRanges(File, Timer.GetRanges(), tp::rhi::EventTimer::kNoParent);
    fclose(File);
    capgras::Log("the GPU's times of %zu frames have been written", Timer.GetFrameTimes().size());

    return !Timer.GetFrameTimes().empty();
}
