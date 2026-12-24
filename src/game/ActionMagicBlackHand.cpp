#include "game/ActionMagicBlackHand.h"

#include <algorithm>

#include "game/ActorMan.h"
#include "game/ActorPlayable.h"
#include "game/ActorWhiteBook.h"
#include "game/CollisionWorld.h"
#include "game/PlayableManager.h"
#include "libtp/math/VectorMath.h"

using tp::K_MATH::CVector;

namespace snow
{

static ActorWhiteBook* GetBook(void) noexcept { return PlayableManager::GetInstance().GetBook(); }

bool ActionMagicBlackHand::Begin(void)
{
    const MagicSpecPackage* const pPackage = PlayableManager::GetInstance().FindMagicSpec();

    if (pPackage == nullptr || GetBook() == nullptr)
    {
        return false;
    }

    m_pSpec = &pPackage->m_Hand;
    m_pHead = &m_pSpec->m_Head;
    m_Player.GetMagicMarker().SetSpec(&m_pSpec->m_Marker);
    SetState(State::Held);

    return true;
}

void ActionMagicBlackHand::End(void)
{
    DropHands();
    m_Player.GetMagicMarker().Hide();
    ActionMagicBase::End();
}

void ActionMagicBlackHand::AddHand(void)
{
    const int32_t Index = static_cast<int32_t>(m_Hands.size());

    if (Index >= ActorBlackHand::kMost || GetBook() == nullptr)
    {
        return;
    }

    const auto& Model = PlayableManager::GetInstance().GetHandModel(m_bIsRight);
    auto* const pHand = Model ? dynamic_cast<ActorBlackHand*>(
                                    ActorMan::GetInstance().Create(ActorMan::ClassNumber::BlackHand, GetBook()->GetMatrix()))
                              : nullptr;

    if (pHand == nullptr)
    {
        return;
    }

    if (!pHand->SetModel(Model))
    {
        ActorMan::GetInstance().Remove(*pHand);

        return;
    }

    pHand->Prepare(m_Player, Index, *m_pSpec);
    m_Hands.push_back(pHand->GetHandle());
}

void ActionMagicBlackHand::CancelHands(void)
{
    for (const CActor::Handle& Which : m_Hands)
    {
        if (ActorBlackHand* const pHand = Find(Which))
        {
            pHand->Cancel();
        }
    }
}

void ActionMagicBlackHand::DropHands(void)
{
    for (const CActor::Handle& Which : m_Hands)
    {
        if (ActorBlackHand* const pHand = Find(Which))
        {
            pHand->GetEffects().StopAll();
            ActorMan::GetInstance().Remove(*pHand);
        }
    }

    m_Hands.clear();
}

void ActionMagicBlackHand::LeaveHands(void)
{
    for (const CActor::Handle& Which : m_Hands)
    {
        if (ActorBlackHand* const pHand = Find(Which))
        {
            pHand->SetFollowsBook(false);
        }
    }

    m_Hands.clear();
}

void ActionMagicBlackHand::SetState(State Next)
{
    static constexpr float kSecondsToEnd = 1.0f;
    static constexpr auto kKind = static_cast<AttackKey::Kind>(static_cast<int32_t>(AttackKey::Kind::FirstMagic) + 2);

    const bool IsFirst = GetState() != State::Held;
    ActionMagicBase::SetState(Next);
    ActorWhiteBook* const pBook = GetBook();
    const AttackKey& Last = m_Player.GetController().m_LastAttack;

    switch (Next)
    {
    case State::Held:
        if (IsFirst)
        {
            static constexpr int32_t kMostSteps = 5; // 0x140C28730

            SetAside(kMostSteps);
        }

        if (IsFirst && pBook != nullptr)
        {
            pBook->SetMode(ActorWhiteBook::Mode::Magic, false);

            // One hand after the other comes from the other side.
            if (Last.IsValid() && Last.m_Kind == kKind && pBook->GetSide() <= ActorWhiteBook::Side::Right)
            {
                pBook->SetSide(pBook->GetSide() == ActorWhiteBook::Side::Left ? ActorWhiteBook::Side::Right : ActorWhiteBook::Side::Left);
            }

            PlaceBook();
            m_bIsRight = pBook->GetSide() == ActorWhiteBook::Side::Right;
        }

        if (!IsPausing())
        {
            AddHand();
        }

        break;

    case State::LetGo:
    {
        if (m_Hands.empty())
        {
            AddHand();
        }

        if (ActorBlackHand* const pHand = m_Hands.empty() ? nullptr : Find(m_Hands.back()))
        {
            pHand->Wait();
        }

        m_bHasStruck = false;
        m_Order = Order::None;

        if (Last.IsValid() && Last.m_Place == AttackKey::Place::Air)
        {
            const int32_t Steps = GetSteps();
            const int32_t Row = Steps == 0 && IsPausing() ? 0 : std::min(Steps + 1, BlackHandSpec::kSizes - 1);
            m_pSize = &m_pSpec->m_Sizes[Row];
        }

        break;
    }

    case State::Shoots:
        if (!m_bHasStruck)
        {
            CancelHands();
        }

        m_bHasStruck = false;
        m_Seconds = m_pSpec->m_Head.m_ShootSeconds;

        if (pBook != nullptr)
        {
            pBook->SetMode(ActorWhiteBook::Mode::Open, false);
        }

        LeaveHands();
        break;

    default:
        CancelHands();
        m_Seconds = kSecondsToEnd;

        if (pBook != nullptr)
        {
            pBook->ReturnToPlayer();
        }

        m_Rise.m_Goal = 0.0f;
        LeaveHands();
        break;
    }
}

void ActionMagicBlackHand::OnStep(bool IsLast)
{
    AddHand();

    if (ActorWhiteBook* const pBook = GetBook(); pBook != nullptr && IsLast)
    {
        pBook->SetMode(ActorWhiteBook::Mode::Magic, true);
    }

    ActionMagicBase::OnStep(IsLast);
}

void ActionMagicBlackHand::OnMessage(uint8_t Message, float Value)
{
    if (Message == Message_Drop && GetState() == State::LetGo)
    {
        DropHands();
    }

    ActionMagicBase::OnMessage(Message, Value);
}

void ActionMagicBlackHand::OnJoin(const command::JoinHands& How)
{
    if (GetState() == State::LetGo)
    {
        m_Order = Order::Join;
        m_pJoin = &How;
        m_bHasJoined = false;
    }
}

void ActionMagicBlackHand::OnStrike(const command::StrikeWithHand& How)
{
    static constexpr int32_t kStrikes = 221; // to the scripts

    if (GetState() == State::LetGo)
    {
        m_Order = Order::Strike;
        m_pStrike = &How;
        m_Player.TellScripts(kStrikes);
    }
}

void ActionMagicBlackHand::OnInterrupt(void)
{
    if (GetState() == State::LetGo && m_Order == Order::Strike)
    {
        for (const CActor::Handle& Which : m_Hands)
        {
            if (ActorBlackHand* const pHand = Find(Which))
            {
                pHand->Vanish();
            }
        }

        LeaveHands();
    }

    ActionMagicBase::OnInterrupt();
}

float ActionMagicBlackHand::GetRise(const BlackHandSpec::Size& Size, float BookHeight, float FloorHeight) noexcept
{
    return std::min(std::max(Size.m_Height - (BookHeight - FloorHeight), 0.0f), Size.m_MostRise);
}

void ActionMagicBlackHand::ChooseRise(void)
{
    static constexpr float kAbove = 5.0f; // metres
    static constexpr float kDepth = 10.0f;

    const ActorWhiteBook* const pBook = GetBook();

    if (m_pSize == nullptr || pBook == nullptr)
    {
        return;
    }

    const CVector Point = tp::K_MATH::Transform(m_Player.GetWaistMatrix(), { m_pSize->m_Ahead[0], m_pSize->m_Ahead[1], m_pSize->m_Ahead[2] });

    if (const CollisionHit Floor = CollisionWorld::GetInstance().CheckFloor(Point, kAbove, kDepth); Floor.m_bHit)
    {
        m_Rise.m_Goal = GetRise(*m_pSize, pBook->GetHeightOfPlace(), Floor.m_Point.m_Y);
        m_Rise.m_Rate = m_pSize->m_RiseRate;
    }
}

void ActionMagicBlackHand::PlaceBook(void)
{
    ActorWhiteBook* const pBook = GetBook();

    // Another magic may have the book already.
    if (pBook != nullptr && (GetState() != State::Ends || !m_Player.GetMagic().IsAnyHeld()))
    {
        pBook->SetPlaceOfMagic(m_pSpec->m_Head.m_Place.Get(), {}, {}, { 0.0f, m_Rise.m_Value, 0.0f });
    }
}

void ActionMagicBlackHand::FollowBook(void)
{
    // Let go, they stay with it only as long as the action of the player goes on.
    const bool Follows = GetState() == State::Held || (GetState() != State::Ends && m_Player.GetCurrentWish() == kWish);

    for (const CActor::Handle& Which : m_Hands)
    {
        if (ActorBlackHand* const pHand = Find(Which))
        {
            pHand->SetFollowsBook(Follows);
        }
    }
}

void ActionMagicBlackHand::Update(float Seconds)
{
    ActionMagicBase::Update(Seconds);
    m_bIsOver = m_bIsOver || GetBook() == nullptr;

    if (m_bIsOver)
    {
        return;
    }

    std::erase_if(m_Hands, [](const CActor::Handle& Which) { return Find(Which) == nullptr; });
    m_Rise.Step(Seconds * kFramesPerSecond);
    FollowBook();

    if (GetState() == State::LetGo || GetState() == State::Shoots)
    {
        ChooseRise();
        m_Player.GetMagicMarker().Hide();
    }
    else if (GetState() == State::Held)
    {
        m_Player.GetMagicMarker().Show(GetBook()->GetMatrix().GetColumn(tp::K_MATH::kForwardColumn), m_Player.GetShootingMode() != 0);
    }

    if (GetState() == State::Shoots || GetState() == State::Ends)
    {
        m_Seconds -= Seconds;
        m_bIsOver = m_Seconds <= 0.0f || GetState() == State::Ends; // it has left its hands to themselves
    }
}

void ActionMagicBlackHand::JoinNext(void)
{
    if (m_bHasJoined)
    {
        return;
    }

    ActorBlackHand* const pFirst = m_Hands.empty() ? nullptr : Find(m_Hands.front());

    if (m_Hands.size() <= 1)
    {
        if (pFirst != nullptr)
        {
            pFirst->ShowJoined(m_JoinedCount + 1);
        }

        m_bHasJoined = true;

        return;
    }

    ActorBlackHand* const pLast = Find(m_Hands.back());

    if (pLast == nullptr || pLast->GetPhase() == ActorBlackHand::Phase::Joins)
    {
        return;
    }

    ++m_JoinedCount;
    pLast->Join(*m_pJoin);
    pLast->ShowJoined(m_JoinedCount);

    if (pFirst != nullptr)
    {
        pFirst->PlayJoinSound(m_JoinedCount);
    }

    if (ActorBlackHand* const pBefore = Find(m_Hands[m_Hands.size() - 2]))
    {
        pBefore->GrowTo(m_JoinedCount + 1);
    }
}

void ActionMagicBlackHand::StrikeNow(void)
{
    // Those that have not joined by now are gone.
    for (size_t Index = 1; Index < m_Hands.size(); ++Index)
    {
        if (ActorBlackHand* const pHand = Find(m_Hands[Index]))
        {
            pHand->GetEffects().StopAll();
            ActorMan::GetInstance().Remove(*pHand);
        }
    }

    m_Hands.resize(std::min<size_t>(m_Hands.size(), 1));

    ActorBlackHand* const pHand = m_Hands.empty() ? nullptr : Find(m_Hands.front());

    if (pHand == nullptr)
    {
        return;
    }

    if (pHand->GetPhase() == ActorBlackHand::Phase::Vanishes)
    {
        m_bHasStruck = true;
    }
    else if (pHand->GetPhase() != ActorBlackHand::Phase::Strikes)
    {
        ++m_JoinedCount;
        pHand->Strike(*m_pStrike);
    }
}

void ActionMagicBlackHand::LastUpdate(void)
{
    ActionMagicBase::LastUpdate();

    if (m_bIsOver)
    {
        return;
    }

    PlaceBook();

    if (GetState() != State::LetGo)
    {
        return;
    }

    if (m_Hands.empty())
    {
        SetState(State::Shoots);

        return;
    }

    if (m_Order == Order::Join && !m_bHasJoined)
    {
        JoinNext();
    }
    else if (m_Order == Order::Strike)
    {
        StrikeNow();

        if (m_bHasStruck)
        {
            SetState(State::Shoots);
        }
    }
    else if (m_Player.GetCurrentWish() != kWish)
    {
        SetState(State::Shoots);
    }
}

} // namespace snow
