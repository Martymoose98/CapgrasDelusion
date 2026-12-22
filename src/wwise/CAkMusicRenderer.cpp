#include "wwise/CAkMusicRenderer.h"

#include <algorithm>

#include "wwise/CAkLEngine.h"

CAkMusicRenderer::CAkMusicRenderer(std::vector<AkMusicPart> Parts, AkMusicStep Order) : m_Parts(std::move(Parts)), m_Order(std::move(Order))
{
    m_Cursors.push_back({ &m_Order });
}

const AkMusicPart* CAkMusicRenderer::TakeNext(void)
{
    // A group without anything to play in it would be gone round forever.
    static constexpr uint32_t kMaxSteps = 1000;

    for (uint32_t Step = 0; !m_Cursors.empty() && Step < kMaxSteps; ++Step)
    {
        Cursor& Top = m_Cursors.back();
        const AkMusicStep& Current = *Top.m_pStep;

        if (Current.m_LoopCount != 0 && Top.m_Played >= Current.m_LoopCount)
        {
            m_Cursors.pop_back();
            continue;
        }

        if (Current.m_Children.empty())
        {
            Top.m_Played += Current.m_LoopCount != 0 ? 1 : 0;

            return Current.m_Part < m_Parts.size() ? &m_Parts[Current.m_Part] : nullptr;
        }

        const AkMusicStep& Child = Current.m_Children[Top.m_Child];
        ++Top.m_Child;

        if (Top.m_Child == Current.m_Children.size())
        {
            Top.m_Child = 0;
            Top.m_Played += Current.m_LoopCount != 0 ? 1 : 0;
        }

        m_Cursors.push_back({ &Child });
    }

    return nullptr;
}

bool CAkMusicRenderer::IsReady(void) const
{
    const auto IsClipReady = [](const AkMusicClip& Clip) { return Clip.m_Media->m_bIsReady.load(); };

    const auto IsPartReady = [&IsClipReady](const AkMusicPart& Part)
    { return std::all_of(Part.m_Clips.begin(), Part.m_Clips.end(), IsClipReady); };

    return std::all_of(m_Parts.begin(), m_Parts.end(), IsPartReady);
}

bool CAkMusicRenderer::Mix(float* Output, uint32_t FrameCount, float FromGain, float ToGain)
{
    const int64_t End = m_Clock + FrameCount;

    while (!m_bIsOver && m_NextStart < End)
    {
        const AkMusicPart* Next = TakeNext();

        if (Next == nullptr || Next->m_Duration <= 0)
        {
            m_bIsOver = true;
            break;
        }

        m_Playing.push_back({ Next, m_NextStart });
        m_NextStart += Next->m_Duration;
    }

    const float GainStep = (ToGain - FromGain) / static_cast<float>(FrameCount);

    for (const Instance& Playing : m_Playing)
    {
        for (const AkMusicClip& Clip : Playing.m_pPart->m_Clips)
        {
            const int64_t ClipStart = Playing.m_Start + Clip.m_Start;
            const int64_t From = std::max({ m_Clock, ClipStart, Playing.m_Start });
            const int64_t To = std::min(End, ClipStart + Clip.m_Length);

            if (From < To)
            {
                const int64_t Offset = From - m_Clock;
                AkMixInto(Output + Offset * kAkOutputChannels, Clip.m_Media->m_Pcm, Clip.m_SourceStart + From - ClipStart, To - From,
                          Clip.m_Gain * (FromGain + GainStep * static_cast<float>(Offset)), Clip.m_Gain * GainStep);
            }
        }
    }

    m_Clock = End;

    std::erase_if(m_Playing,
                  [this](const Instance& Playing)
                  {
                      const auto IsOver = [this, &Playing](const AkMusicClip& Clip)
                      { return Playing.m_Start + Clip.m_Start + Clip.m_Length <= m_Clock; };

                      return std::all_of(Playing.m_pPart->m_Clips.begin(), Playing.m_pPart->m_Clips.end(), IsOver);
                  });

    return !m_bIsOver || !m_Playing.empty();
}
