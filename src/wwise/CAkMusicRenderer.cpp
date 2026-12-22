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
    const auto IsClipReady = [](const AkMusicClip& Clip) { return Clip.m_Media->IsReady(); };

    const auto IsPartReady = [&IsClipReady](const AkMusicPart& Part)
    { return std::all_of(Part.m_Clips.begin(), Part.m_Clips.end(), IsClipReady); };

    return std::all_of(m_Parts.begin(), m_Parts.end(), IsPartReady);
}

uint32_t CAkMusicRenderer::Read(float* Output, uint32_t FrameCount)
{
    const int64_t End = m_Clock + FrameCount;
    std::fill_n(Output, size_t{ FrameCount } * kAkOutputChannels, 0.0f);

    while (!m_bIsOver && m_NextStart < End)
    {
        const AkMusicPart* Next = TakeNext();

        if (Next == nullptr || Next->m_Duration <= 0)
        {
            m_bIsOver = true;
            break;
        }

        Instance Playing;
        Playing.m_pPart = Next;
        Playing.m_Start = m_NextStart;
        Playing.m_Readers.resize(Next->m_Clips.size());
        m_Playing.push_back(std::move(Playing));
        m_NextStart += Next->m_Duration;
    }

    for (Instance& Playing : m_Playing)
    {
        for (size_t Index = 0; Index < Playing.m_Readers.size(); ++Index)
        {
            const AkMusicClip& Clip = Playing.m_pPart->m_Clips[Index];
            const int64_t ClipStart = Playing.m_Start + Clip.m_Start;
            const int64_t From = std::max({ m_Clock, ClipStart, Playing.m_Start });
            const int64_t To = std::min(End, ClipStart + Clip.m_Length);

            if (From >= To)
            {
                continue;
            }

            std::unique_ptr<AkSampleReader>& Reader = Playing.m_Readers[Index];

            if (!Reader)
            {
                Reader = Clip.m_Media->Open();

                if (!Reader)
                {
                    continue;
                }

                Reader->Seek(static_cast<uint64_t>(Clip.m_SourceStart + From - ClipStart));
            }

            const uint32_t ChannelCount = Reader->GetFormat().m_ChannelCount;
            const auto Wanted = static_cast<uint32_t>(To - From);
            m_Samples.resize(size_t{ Wanted } * ChannelCount);
            const uint32_t Count = Reader->Read(m_Samples.data(), Wanted);
            AkMixInto(Output + (From - m_Clock) * kAkOutputChannels, m_Samples.data(), ChannelCount, Count, Clip.m_Gain, 0.0f);
        }
    }

    m_Clock = End;

    std::erase_if(m_Playing,
                  [this](const Instance& Playing)
                  {
                      const auto IsClipOver = [this, &Playing](const AkMusicClip& Clip)
                      { return Playing.m_Start + Clip.m_Start + Clip.m_Length <= m_Clock; };

                      return std::all_of(Playing.m_pPart->m_Clips.begin(), Playing.m_pPart->m_Clips.end(), IsClipOver);
                  });

    return FrameCount;
}
