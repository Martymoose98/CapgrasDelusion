#include "game/ActionMagicController.h"

#include <algorithm>

#include "capgras/Log.h"
#include "game/ActionMagicBlackHand.h"
#include "game/ActorMan.h"
#include "game/ActorPlayable.h"

namespace snow
{

ActionMagicBase* ActionMagicController::Find(Wish Which) const noexcept
{
    const auto Found = std::ranges::find_if(m_Magics, [Which](const auto& Magic) { return Magic->GetWish() == Which; });

    return Found != m_Magics.end() ? Found->get() : nullptr;
}

ActionMagicBase* ActionMagicController::FindHeld(void) const noexcept
{
    const auto Found =
        std::ranges::find_if(m_Magics, [](const auto& Magic) { return Magic->GetState() == ActionMagicBase::State::Held; });

    return Found != m_Magics.end() ? Found->get() : nullptr;
}

bool ActionMagicController::IsMagicFree(void) const noexcept
{
    using State = ActionMagicBase::State;

    const ActionMagicBase* const pBlast = Find(Wish::FirstMagic);

    if (pBlast != nullptr && pBlast->GetState() == State::Held)
    {
        return true;
    }

    return !IsAnyHeld();
}

bool ActionMagicController::IsAnyHeld(void) const noexcept
{
    return std::ranges::any_of(m_Magics, [](const auto& Magic) { return Magic->GetState() <= ActionMagicBase::State::LetGo; });
}

const ActionMagicBase* ActionMagicController::FindWithSteps(void) const noexcept
{
    // The one that was begun last: in retail its numbers replace those of the others.
    const auto Found = std::find_if(m_Magics.rbegin(), m_Magics.rend(), [](const auto& Magic) { return Magic->GetMostSteps() > 0; });

    return Found != m_Magics.rend() ? Found->get() : nullptr;
}

bool ActionMagicController::Begin(Wish Which, bool InAttack)
{
    using State = ActionMagicBase::State;

    if (ActionMagicBase* const pBefore = Find(Which))
    {
        if (!pBefore->MayBeReplaced())
        {
            return false;
        }

        pBefore->OnInterrupt();
        pBefore->End();
        std::erase_if(m_Magics, [pBefore](const auto& Magic) { return Magic.get() == pBefore; });
    }

    if (m_Magics.size() >= kMost)
    {
        return false;
    }

    for (const std::unique_ptr<ActionMagicBase>& Other : m_Magics)
    {
        if (Other->GetState() <= State::Shoots)
        {
            Other->SetState(State::Ends);
        }
    }

    static constexpr Wish kLance = static_cast<Wish>(static_cast<int32_t>(Wish::FirstMagic) + 1);
    std::unique_ptr<ActionMagicBase> Made;

    if (Which == Wish::FirstMagic)
    {
        Made = std::make_unique<ActionMagicBlackBullet>(m_Player);
    }
    else if (Which == kLance)
    {
        Made = std::make_unique<ActionMagicBlackLance>(m_Player);
    }
    else if (Which == ActionMagicBlackHand::kWish)
    {
        Made = std::make_unique<ActionMagicBlackHand>(m_Player);
    }
    else
    {
        capgras::NotBuilt(0x14053D860, "the magics beside the dark blast, the dark lance and the dark hand");
    }

    if (Made == nullptr || !Made->Begin())
    {
        return false;
    }

    m_Player.SetLastMagic(Which);
    Made->SetHasty(InAttack);
    m_Magics.push_back(std::move(Made));

    return true;
}

void ActionMagicController::Update(float Seconds)
{
    for (size_t Index = 0; Index < m_Magics.size();)
    {
        m_Magics[Index]->Update(Seconds);

        if (m_Magics[Index]->IsOver())
        {
            m_Magics[Index]->End();
            m_Magics.erase(m_Magics.begin() + static_cast<ptrdiff_t>(Index));
        }
        else
        {
            ++Index;
        }
    }
}

void ActionMagicController::LastUpdate(void)
{
    for (const std::unique_ptr<ActionMagicBase>& Magic : m_Magics)
    {
        Magic->LastUpdate();
    }
}

void ActionMagicController::OnMessage(uint8_t Message, float Value)
{
    for (const std::unique_ptr<ActionMagicBase>& Magic : m_Magics)
    {
        Magic->OnMessage(Message, Value);
    }
}

void ActionMagicController::OnJoin(const command::JoinHands& How)
{
    for (const std::unique_ptr<ActionMagicBase>& Magic : m_Magics)
    {
        Magic->OnJoin(How);
    }
}

void ActionMagicController::OnStrike(const command::StrikeWithHand& How)
{
    for (const std::unique_ptr<ActionMagicBase>& Magic : m_Magics)
    {
        Magic->OnStrike(How);
    }
}

void ActionMagicController::OnAction(Wish Which, bool Begins)
{
    using State = ActionMagicBase::State;

    ActionMagicBase* const pMagic = Find(Which);

    if (pMagic != nullptr && pMagic->GetState() == (Begins ? State::Held : State::LetGo))
    {
        pMagic->SetState(Begins ? State::LetGo : State::Shoots);
    }
}

void ActionMagicController::Clear(void)
{
    for (const std::unique_ptr<ActionMagicBase>& Magic : m_Magics)
    {
        Magic->End();
    }

    m_Magics.clear();

    // And the hands that were left to themselves; retail has a list of them (+0xD8).
    ActorMan& Actors = ActorMan::GetInstance();
    std::vector<ActorBlackHand*> Hands;

    for (const std::unique_ptr<CActor>& Actor : Actors.GetActors())
    {
        if (auto* const pHand = dynamic_cast<ActorBlackHand*>(Actor.get()))
        {
            Hands.push_back(pHand);
        }
    }

    for (ActorBlackHand* const pHand : Hands)
    {
        pHand->GetEffects().StopAll();
        Actors.Remove(*pHand);
    }
}

} // namespace snow
