#include "game/EventPast.h"

#include <algorithm>
#include <vector>

static constexpr float kFramesPerSecond = 60.0f;

/** @brief Goes through the blocks in the order in which they have been. */
class PastReader
{
public:
    explicit PastReader(float Now) noexcept : m_Now(Now) {}

    /** @param Length of the block, in seconds: what stands behind its end has never been */
    void Read(const EventBlock& Block, float Beginning, float Length);

    EventPast m_Result;

private:
    void ReadMotions(const EventBlock& Block, float Beginning, float Length);

    float m_Now;              // the moment, in seconds of the scene
    float m_AreaStart = 0.0f; // when the last ones began
    float m_FadeStart = 0.0f;
};

/** @brief The last of those about the same thing counts, and stands where the first of them did. */
template <typename T, typename Same>
static void Keep(std::vector<T>& Known, const T& New, const Same& IsSame)
{
    const auto Found = std::ranges::find_if(Known, IsSame);

    if (Found != Known.end())
    {
        *Found = New;
    }
    else
    {
        Known.push_back(New);
    }
}

void PastReader::ReadMotions(const EventBlock& Block, float Beginning, float Length)
{
    for (const EventModel& Model : Block.m_Models)
    {
        m_Result.m_Motions.push_back({ { Model.m_Name, Model.m_Number }, nullptr, Model.m_Motion, m_Now - Beginning });
    }

    std::vector<const EventMotion*> Lines;

    for (const EventMotion& Line : Block.m_Motions)
    {
        if (!Line.m_bIsAdded && Line.m_Start <= Length)
        {
            Lines.push_back(&Line);
        }
    }

    std::ranges::stable_sort(Lines, {}, &EventMotion::m_Start);

    for (const EventMotion* const pLine : Lines)
    {
        m_Result.m_Motions.push_back({ { pLine->m_Model, pLine->m_Number }, pLine, pLine->m_Motion, m_Now - Beginning - pLine->m_Start });
    }
}

void PastReader::Read(const EventBlock& Block, float Beginning, float Length)
{
    for (const EventShow& Line : Block.m_Shows)
    {
        if (Line.m_Parts != EventShow::kWhole && Line.m_Frame / kFramesPerSecond <= Length)
        {
            Keep(m_Result.m_Parts, Line,
                 [&Line](const EventShow& Other) { return Other.m_Parts == Line.m_Parts && Other.IsFor(Line.m_Model, Line.m_Number); });
        }
    }

    for (const EventSwitch& Switch : Block.m_Switches)
    {
        if (Switch.m_Kind == EventSwitch::Kind::MapParts && Switch.m_Frame / kFramesPerSecond <= Length)
        {
            Keep(m_Result.m_MapParts, Switch, [&Switch](const EventSwitch& Other) { return Other.m_Number == Switch.m_Number; });
        }
    }

    for (const EventAreaChange& Change : Block.m_Areas)
    {
        if (const float Start = Beginning + Change.m_Start; Change.m_Start <= Length && (!m_Result.m_Area || Start >= m_AreaStart))
        {
            m_Result.m_Area = Change;
            m_AreaStart = Start;
        }
    }

    for (const EventFade& Fade : Block.m_Fades)
    {
        if (const float Start = Beginning + Fade.m_Start; Fade.m_Start <= Length && (!m_Result.m_Fade || Start >= m_FadeStart))
        {
            m_Result.m_Fade = Fade;
            m_Result.m_FadeSecondsLeft = std::max(Beginning + Fade.m_End - m_Now, 0.0f);
            m_FadeStart = Start;
        }
    }

    ReadMotions(Block, Beginning, Length);
}

EventPast FindEventPast(const EventSceneText& Text, int32_t Cut)
{
    const int32_t Count = std::clamp(Cut, 0, static_cast<int32_t>(Text.m_Cuts.size()));

    if (Count == 0)
    {
        return {};
    }

    const EventBlock& Last = Text.m_Cuts[static_cast<size_t>(Count) - 1];
    const auto Now = static_cast<float>(Last.m_Beginning + Last.m_Camera.m_Length);
    PastReader Reader(Now);
    Reader.Read(Text.m_Scene, 0.0f, Now);

    for (int32_t Index = 0; Index < Count; ++Index)
    {
        const EventBlock& Block = Text.m_Cuts[static_cast<size_t>(Index)];
        Reader.Read(Block, static_cast<float>(Block.m_Beginning), static_cast<float>(Block.m_Camera.m_Length));
    }

    return Reader.m_Result;
}
