#include "wwise/CAkURenderer.h"

#include <algorithm>

CAkPBI& CAkURenderer::Add(std::unique_ptr<CAkPBI> Sound)
{
    m_PlayingMgr.AddSound(Sound->GetPlayingId());
    m_Sounds.push_back(std::move(Sound));

    return *m_Sounds.back();
}

void CAkURenderer::Execute(const AkActionParams& Params, uint32_t Tick)
{
    for (const std::unique_ptr<CAkPBI>& Sound : m_Sounds)
    {
        if (!Params.Matches(&Sound->GetNode(), Sound->GetObject(), Sound->GetPlayingId()))
        {
            continue;
        }

        switch (Params.m_Kind)
        {
        case AkActionKind::Stop:
            Sound->Stop(Params.m_TransitionTime, Params.m_Curve, Tick);
            break;
        case AkActionKind::Pause:
            Sound->Pause(Params.m_TransitionTime, Params.m_Curve, Tick);
            break;
        case AkActionKind::Resume:
            Sound->Resume(Params.m_TransitionTime, Params.m_Curve, Params.m_bIsMaster, Tick);
            break;
        default:
            break;
        }
    }
}

void CAkURenderer::Render(float* Output, uint32_t Tick)
{
    std::fill_n(Output, size_t{ kAkFramesPerTick } * kAkOutputChannels, 0.0f);
    std::vector<AkPlayingId> Ended;

    const auto IsOver = [&Ended, Output, Tick](const std::unique_ptr<CAkPBI>& Sound)
    {
        if (Sound->Render(Output, Tick))
        {
            return false;
        }

        Ended.push_back(Sound->GetPlayingId());

        return true;
    };

    std::erase_if(m_Sounds, IsOver);

    // Told only now: a callback may post the next event.
    for (const AkPlayingId Id : Ended)
    {
        m_PlayingMgr.RemoveSound(Id);
    }
}

void CAkURenderer::Clear(void)
{
    const std::vector<std::unique_ptr<CAkPBI>> Sounds = std::move(m_Sounds);
    m_Sounds.clear();

    for (const std::unique_ptr<CAkPBI>& Sound : Sounds)
    {
        m_PlayingMgr.RemoveSound(Sound->GetPlayingId());
    }
}
