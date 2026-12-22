#include "wwise/CAkURenderer.h"

#include <algorithm>
#include <iterator>

CAkPBI& CAkURenderer::Add(std::unique_ptr<CAkPBI> Sound)
{
    m_PlayingMgr.AddSound(Sound->GetPlayingId());
    m_Sounds.push_back(std::move(Sound));

    return *m_Sounds.back();
}

CAkPBI* CAkURenderer::Find(uint64_t Number) const noexcept
{
    const auto IsIt = [Number](const std::unique_ptr<CAkPBI>& Sound) { return Sound->GetNumber() == Number; };
    const auto Found = std::find_if(m_Sounds.begin(), m_Sounds.end(), IsIt);

    return Found != m_Sounds.end() ? Found->get() : nullptr;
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

void CAkURenderer::Seek(AkPlayingId PlayingId, uint32_t Milliseconds)
{
    for (const std::unique_ptr<CAkPBI>& Sound : m_Sounds)
    {
        if (!Sound->IsMusic() && Sound->GetPlayingId() == PlayingId)
        {
            Sound->Seek(Milliseconds);
        }
    }
}

void CAkURenderer::UpdatePriorities(uint32_t Tick, const CAkRTPCMgr& Values, const CAkListener& Listener) noexcept
{
    for (const std::unique_ptr<CAkPBI>& Sound : m_Sounds)
    {
        if (const float RadiusShare = Sound->GetRadiusShare(Listener); RadiusShare > 0.0f)
        {
            const AkGameObjectId ObjectId = Sound->GetObject()->GetId();
            Sound->SetPriority(Sound->GetNode().GetPriority({ Values, ObjectId, Tick }, RadiusShare));
        }
    }
}

std::vector<std::unique_ptr<CAkPBI>> CAkURenderer::Render(CAkLEngine& Engine, uint32_t Tick, const CAkRTPCMgr& Values,
                                                          const CAkListener& Listener)
{
    const auto IsPlaying = [&](const std::unique_ptr<CAkPBI>& Sound) { return Sound->Render(Engine, Tick, Values, Listener); };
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

// ---- Limits ----------------------------------------------------------------------------------------------------------------------

std::vector<CAkURenderer::Limit> CAkURenderer::FindLimits(const CAkParameterNodeBase& Node, const CAkRegisteredObj* Object)
{
    // What the bank "init" allows altogether.
    static constexpr AkInstanceLimit kGlobal = { 256, true, true, true, false };

    std::vector<Limit> Limits = { { kGlobal, {}, nullptr } };
    bool HasBus = false;
    bool IsIgnored = false;

    const auto Add = [&Limits, Object](const AkInstanceLimit& Rule, const AkNodeRef& Ref)
    {
        if (Rule.m_MaxInstances != 0)
        {
            Limits.push_back({ Rule, Ref, Rule.m_bIsGlobal ? nullptr : Object });
        }
    };

    for (const CAkParameterNodeBase* Current = &Node; Current != nullptr; Current = Current->GetParent())
    {
        if (!IsIgnored)
        {
            Add(Current->GetLimit(), { Current->GetId(), false });
            IsIgnored = Current->GetLimit().m_bIgnoresParent;
        }

        // The buses are asked where the way to them begins.
        for (const CAkBus* Bus = !HasBus ? Current->GetOverrideBus() : nullptr; Bus != nullptr; Bus = Bus->GetParent())
        {
            HasBus = true;
            Add(Bus->GetLimit(), { Bus->GetId(), true });

            if (Bus->GetLimit().m_bIgnoresParent)
            {
                break;
            }
        }
    }

    return Limits;
}

bool CAkURenderer::Counts(const CAkPBI& Sound, const Limit& Rule) noexcept
{
    const bool IsHeard = !Sound.WasStopped() && !Sound.IsVirtual() && !Sound.IsMusic();

    return IsHeard && (Rule.m_pObject == nullptr || Rule.m_pObject == Sound.GetObject()) &&
           (Rule.m_Ref.m_Id == 0 || Sound.GetNode().IsUnder(Rule.m_Ref));
}

CAkURenderer::Admission CAkURenderer::Admit(const Limit& Rule, float Priority, uint32_t Tick)
{
    uint32_t Count = 0;
    bool HasUntouchable = false;
    CAkPBI* Victim = nullptr;

    for (const std::unique_ptr<CAkPBI>& Sound : m_Sounds) // the oldest first
    {
        if (!Counts(*Sound, Rule))
        {
            continue;
        }

        ++Count;

        // One that plays on even when it is not heard cannot be made virtual.
        const AkBelowThresholdBehavior Behavior = Sound->GetNode().GetVirtualSettings().m_BelowThresholdBehavior;

        if (Sound->GetPriority() > Priority)
        {
            continue;
        }

        if (Rule.m_Limit.m_bUsesVirtual && Behavior == AkBelowThresholdBehavior::ContinueToPlay)
        {
            HasUntouchable |= Count <= Rule.m_Limit.m_MaxInstances;
        }
        else if (Victim == nullptr || Sound->GetPriority() < Victim->GetPriority())
        {
            Victim = Sound.get();
        }
    }

    if (Count < Rule.m_Limit.m_MaxInstances)
    {
        return Admission::Play;
    }

    if (Victim != nullptr && (Priority > Victim->GetPriority() || !Rule.m_Limit.m_bKillsNewest))
    {
        const AkBelowThresholdBehavior Behavior = Victim->GetNode().GetVirtualSettings().m_BelowThresholdBehavior;

        if (Rule.m_Limit.m_bUsesVirtual && Behavior != AkBelowThresholdBehavior::KillVoice)
        {
            Victim->SetVirtual(true);
        }
        else
        {
            Victim->Stop(0, AkCurveInterpolation::Linear, Tick);
        }

        return Admission::Play;
    }

    if (HasUntouchable)
    {
        return Admission::Play;
    }

    return Rule.m_Limit.m_bUsesVirtual ? Admission::PlayVirtual : Admission::Reject;
}

CAkURenderer::Admission CAkURenderer::Admit(const CAkParameterNodeBase& Node, const CAkRegisteredObj* Object, float Priority, uint32_t Tick)
{
    Admission Result = Admission::Play;

    for (const Limit& Rule : FindLimits(Node, Object))
    {
        const Admission Answer = Admit(Rule, Priority, Tick);

        if (Answer == Admission::Reject)
        {
            return Answer;
        }

        Result = Answer == Admission::PlayVirtual ? Answer : Result;
    }

    return Result;
}

void CAkURenderer::UpdateVirtual(void)
{
    for (const std::unique_ptr<CAkPBI>& Sound : m_Sounds)
    {
        if (!Sound->IsVirtual() || Sound->WasStopped())
        {
            continue;
        }

        const std::vector<Limit> Limits = FindLimits(Sound->GetNode(), Sound->GetObject());

        const auto HasRoom = [this](const Limit& Rule)
        {
            const auto IsCounted = [&Rule](const std::unique_ptr<CAkPBI>& Other) { return Counts(*Other, Rule); };

            return std::count_if(m_Sounds.begin(), m_Sounds.end(), IsCounted) < Rule.m_Limit.m_MaxInstances;
        };

        if (std::all_of(Limits.begin(), Limits.end(), HasRoom))
        {
            Sound->SetVirtual(false);
        }
    }
}
