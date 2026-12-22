#include "wwise/CAkURenderer.h"

#include <algorithm>
#include <iterator>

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
        if (Sound->IsMusic() || !Params.Matches(&Sound->GetNode(), Sound->GetObject(), Sound->GetPlayingId()))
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

std::vector<std::unique_ptr<CAkPBI>> CAkURenderer::Render(CAkLEngine& Engine, uint32_t Tick, const CAkRTPCMgr& Values)
{
    const auto IsPlaying = [&Engine, Tick, &Values](const std::unique_ptr<CAkPBI>& Sound) { return Sound->Render(Engine, Tick, Values); };
    const auto FirstEnded = std::stable_partition(m_Sounds.begin(), m_Sounds.end(), IsPlaying);

    std::vector<std::unique_ptr<CAkPBI>> Ended(std::make_move_iterator(FirstEnded), std::make_move_iterator(m_Sounds.end()));
    m_Sounds.erase(FirstEnded, m_Sounds.end());

    return Ended;
}

bool CAkURenderer::IsPlayingIn(const CAkBus& Bus) const noexcept
{
    const auto IsInIt = [&Bus](const std::unique_ptr<CAkPBI>& Sound) { return Sound->GetNode().IsUnder({ Bus.GetId(), true }); };

    return std::any_of(m_Sounds.begin(), m_Sounds.end(), IsInIt);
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
