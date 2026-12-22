#include "wwise/CAkMusicRenderer.h"

#include <algorithm>
#include <iterator>

bool CAkMusicRenderer::Play(const CAkMusicNode& Node, const AkPlayParams& Params)
{
    auto New = std::make_unique<Music>(Music{ { m_Host, Params }, nullptr });
    New->m_Ctx = CreateMusicContext(New->m_Sequencer, nullptr, Node.GetId());

    if (!New->m_Ctx)
    {
        return false;
    }

    New->m_Ctx->Play({ static_cast<int32_t>(Params.m_FadeTime), Params.m_FadeCurve, 0 });
    m_PlayingMgr.AddSound(Params.m_Cause.m_PlayingId);
    m_Playing.push_back(std::move(New));

    return true;
}

void CAkMusicRenderer::Execute(const AkActionParams& Params)
{
    for (const std::unique_ptr<Music>& Playing : m_Playing)
    {
        const AkPendingAction& Cause = Playing->m_Sequencer.m_Params.m_Cause;

        if (!Params.Matches(Playing->m_Ctx->GetNode(), Cause.m_pObject.get(), Cause.m_PlayingId))
        {
            continue;
        }

        switch (Params.m_Kind)
        {
        case AkActionKind::Stop:
            Playing->m_Ctx->Stop({ static_cast<int32_t>(Params.m_TransitionTime), Params.m_Curve, 0 }, CAkMusicCtx::kWholeTick);
            break;
        case AkActionKind::Pause:
            Playing->m_Ctx->Pause(Params.m_TransitionTime, Params.m_Curve);
            break;
        case AkActionKind::Resume:
            Playing->m_Ctx->Resume(Params.m_TransitionTime, Params.m_Curve, Params.m_bIsMaster);
            break;
        default:
            break;
        }
    }
}

void CAkMusicRenderer::SetGroup(bool IsState, uint32_t GroupId, uint32_t Value, AkGameObjectId ObjectId)
{
    for (const std::unique_ptr<Music>& Playing : m_Playing)
    {
        if (ObjectId == kAkInvalidGameObject || ObjectId == Playing->m_Sequencer.m_Params.m_Cause.GetObjectId())
        {
            Playing->m_Ctx->OnGroupChanged(IsState, GroupId, Value);
        }
    }
}

void CAkMusicRenderer::PerformNextFrame(void)
{
    for (const std::unique_ptr<Music>& Playing : m_Playing)
    {
        Playing->m_Ctx->BeginTick();

        if (Playing->m_Ctx->IsPlaying() && !Playing->m_Ctx->IsPaused())
        {
            Playing->m_Ctx->Process(Playing->m_Sequencer.m_Time, kAkFramesPerTick, std::nullopt);
            Playing->m_Sequencer.m_Time += kAkFramesPerTick;
        }

        Playing->m_Ctx->EndTick();
    }

    // Whoever is told that it is over can start something new.
    const auto IsThere = [](const std::unique_ptr<Music>& Playing) { return !Playing->m_Ctx->IsOver(); };
    const auto FirstEnded = std::stable_partition(m_Playing.begin(), m_Playing.end(), IsThere);
    const std::vector<std::unique_ptr<Music>> Ended(std::make_move_iterator(FirstEnded), std::make_move_iterator(m_Playing.end()));
    m_Playing.erase(FirstEnded, m_Playing.end());

    for (const std::unique_ptr<Music>& Music : Ended)
    {
        m_PlayingMgr.RemoveSound(Music->m_Sequencer.m_Params.m_Cause.m_PlayingId);
    }
}

void CAkMusicRenderer::Clear(void)
{
    const std::vector<std::unique_ptr<Music>> Playing = std::move(m_Playing);
    m_Playing.clear();

    for (const std::unique_ptr<Music>& Music : Playing)
    {
        m_PlayingMgr.RemoveSound(Music->m_Sequencer.m_Params.m_Cause.m_PlayingId);
    }
}
