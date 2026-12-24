#include "game/CActorHumanNpc.h"

#include <algorithm>
#include <cctype>
#include <iterator>
#include <memory>
#include <utility>

#include "game/ActionTargets.h"
#include "game/ActorMan.h"
#include "game/CCamera.h"
#include "game/CStateDamage.h"
#include "game/CStateEventTalk.h"
#include "game/CSteeringState.h"
#include "game/CollisionWorld.h"
#include "game/DamageInfo.h"
#include "game/HitBlood.h"
#include "game/ScriptCallbacks.h"

void CActorHumanNpc::OnRemove(void)
{
    ActionTargets::GetInstance().RemoveOf(GetHandle());
    CActorHuman::OnRemove();
}

/** @brief The place where the button works goes with them. A part of 0x14019C600 and 0x14019C3E0 (read). */
void CActorHumanNpc::HangTarget(float ShowDistance)
{
    static constexpr float kLeastPlayerFacing = 0.35f; // 0x140ACD6E0: the player has to look at them, more or less
    static constexpr float kReachUp = 1.0f;            // 0x140D4F090

    ActionTarget New;
    New.m_Id = ActionTarget::kNoId;
    New.m_Actor = GetHandle();
    New.m_Place = GetMatrix();
    New.m_ShowDistance = ShowDistance;
    New.m_Reach = m_TalkDistance;
    New.m_ReachUp = kReachUp;
    New.m_LeastPlayerFacing = kLeastPlayerFacing;
    New.m_bStaysAfterUse = true;
    ActionTargets::GetInstance().Add(New);
}

void CActorHumanNpc::SetTalk(int32_t Slot, int32_t Talk, float ShowDistance)
{
    if (Slot < 0 || Slot >= kTalkCount)
    {
        return;
    }

    m_Talks[static_cast<size_t>(Slot)] = Talk < 0 ? kNoTalk : Talk;
    m_TalkCallbacks[static_cast<size_t>(Slot)] = {};
    m_bIsBusy = false;

    if (Slot != 0)
    {
        return;
    }

    ActionTargets::GetInstance().RemoveOf(GetHandle());

    if (Talk >= 0)
    {
        HangTarget(ShowDistance);
    }
}

void CActorHumanNpc::SetTalkCallback(int32_t Slot, const TalkCallback& New, float ShowDistance)
{
    SetTalk(Slot, kNoTalk);

    if (Slot < 0 || Slot >= kTalkCount || New.m_Function.empty())
    {
        return;
    }

    m_TalkCallbacks[static_cast<size_t>(Slot)] = New;

    if (Slot == 0)
    {
        HangTarget(ShowDistance);
    }
}

int32_t CActorHumanNpc::GetTalk(int32_t Slot) const noexcept
{
    return Slot >= 0 && Slot < kTalkCount ? m_Talks[static_cast<size_t>(Slot)] : kNoTalk;
}

bool CActorHumanNpc::TakeSpokenTo(void) noexcept
{
    return std::exchange(m_bIsSpokenTo, false);
}

/**
 * @brief What is there beside all their states: it hears that a script or a talk takes over, and that it lets go. Class name from RTTI
 * (vtable 0x140B27FF8, its messages in 0x1402FE7A0, read). Not built: what they do when somebody comes near, and turning into an enemy.
 */
class CGlobalState_H_NPC final : public CState<CActorVehicle>
{
public:
    CGlobalState_H_NPC(CStateMachine<CActorVehicle>& Wishes, LifePlan& Plan) noexcept : m_Wishes(Wishes), m_Plan(Plan) {}

    bool Execute(CActorVehicle& /*Who*/, float /*Seconds*/) override { return false; }

    bool HandleMessage(CActorVehicle& Who, const StateMessage& Message) override
    {
        switch (Message.m_Number)
        {
        case StateMessage::kStartScript:
            m_Wishes.SetCurrent(std::make_unique<CStateScript_Human>());
            return true;

        case StateMessage::kSpokenTo:
        {
            const auto& Given = *static_cast<const SpokenTo*>(Message.m_pDetails);
            m_Wishes.SetCurrent(std::make_unique<CStateEventTalk_Human>(Message.m_From, Given.m_Talk, Given.m_bTurns));

            return true;
        }

        case StateMessage::kEndScript:
            m_Wishes.SetCurrent(std::make_unique<CStateLive_Human>(Who, m_Plan, Message.m_pDetails == &StateMessage::kAfterTalk));
            return true;

        // Ours: only who has been made mortal is hurt.
        case StateMessage::kHurt:
            snow::HitBlood::GetInstance().OnEnemyHurt(Who, *static_cast<const DamageResult*>(Message.m_pDetails));

            if (!Who.IsAlive())
            {
                ActionTargets::GetInstance().RemoveOf(Who.GetHandle());
                m_Wishes.SetCurrent(std::make_unique<CStateDead_Human>(Who));
            }

            return true;

        default:
            return false;
        }
    }

private:
    CStateMachine<CActorVehicle>& m_Wishes;
    LifePlan& m_Plan;
};

CActorHumanNpc::CActorHumanNpc(void) : m_Wishes(*this)
{
    static constexpr float kKilograms = 200.0f; // 0x1401EE540. The player has 70, so nobody is pushed off his place

    SetKind(Kind_Person);
    m_Radius = 0.5f;
    m_HitRadius = 0.5f;
    m_Weight = kKilograms;
    m_WaistOffset = { 0.0f, 1.0f, 0.0f };
    m_Wishes.SetGlobal(std::make_unique<CGlobalState_H_NPC>(m_Wishes, m_Plan));
}

void CActorHumanNpc::MakeMortal(int32_t Life) noexcept
{
    EnemyParam Numbers = {};
    Numbers.m_Level = 1;
    Numbers.m_Life = Life;

    GetNumbers().Set(Numbers, true);
    SetParameters(&GetNumbers());
}

void CActorHumanNpc::SpeakTo(const CActor& Player, int32_t Talk)
{
    const SpokenTo Given = { .m_Talk = Talk, .m_bTurns = m_bTurnsToTalk };
    StateMessages::GetInstance().Send(StateMessage::kSpokenTo, Player, *this, &Given);
}

void CActorHumanNpc::StandIdly(void)
{
    if (!PlayIndexAndStop(m_Standing, {}))
    {
        CActorHuman::StandIdly();
    }
}

int32_t CActorHumanNpc::GetIdleMotion(void)
{
    return m_Standing != tp::mot::MotionPackages::kNoMotion ? m_Standing : CActorHuman::GetIdleMotion();
}

void CActorHumanNpc::Live(const LifePlan& Plan)
{
    m_Plan = Plan;
    m_Wishes.SetCurrent(std::make_unique<CStateLive_Human>(*this, m_Plan, false));
}

void CActorHumanNpc::ChooseParts(std::string_view Model, int32_t Choice)
{
    static constexpr uint32_t kFirstChoice = 100;
    static constexpr uint32_t kChoiceStep = 100;
    static constexpr int32_t kChoiceCount = 9;

    /** @brief Retail asks for the number of the model's class; all models of one of these begin alike. */
    struct Rule
    {
        std::string_view m_Model;
        uint32_t m_Group;
        bool m_bShows;
    };

    static constexpr std::string_view kWithSizes[] = { "DEBOL", "YONAH" }; // whose motions make bones larger and smaller

    static constexpr Rule kRules[] = {
        { "KAINE", 1, false }, // but late in the story, two of its bits: not asked for here
        { "POPOL", 3, false },
        { "DYG", 0, false },
        { "DYG", 1, true },
        { "TYG", 1, false },
        { "SYD", 100, false },
        { "SYD", 200, false },
    };

    for (int32_t Index = 0; Choice >= 0 && Index < kChoiceCount; ++Index)
    {
        ShowParts(kFirstChoice + kChoiceStep * static_cast<uint32_t>(Index), Index == Choice);
    }

    const auto IsOf = [Model](std::string_view Kind)
    {
        return Model.size() >= Kind.size() && std::equal(Kind.begin(), Kind.end(), Model.begin(), [](unsigned char Left, unsigned char Right)
                                                         { return Left == toupper(Right); });
    };

    for (const Rule& Next : kRules)
    {
        if (IsOf(Next.m_Model))
        {
            ShowParts(Next.m_Group, Next.m_bShows);
        }
    }

    if (std::any_of(std::begin(kWithSizes), std::end(kWithSizes), IsOf))
    {
        GetMotion().UseSizes();
    }
}

bool CActorHumanNpc::ExecuteFourth(float Seconds)
{
    m_Wishes.Execute(Seconds);

    const bool Stays = CActorHuman::ExecuteFourth(Seconds);
    LookAround();
    const CActor* const pLast = m_HeadLook.GetLast();
    m_HeadLook.Choose(Seconds, GetSightPlace(), pLast != nullptr && Sees(*pLast, m_OuterView));

    return Stays;
}

void CActorHumanNpc::UpdateModel(float Seconds)
{
    m_Wishes.LastUpdate(Seconds);
    CActorHuman::UpdateModel(Seconds);
}

void CActorHumanNpc::SetViews(const ViewCone& Inner, const ViewCone& Outer) noexcept
{
    static constexpr float kLeastMore = 2.0f; // 0x140D4F098

    m_InnerView = Inner;
    m_OuterView = Outer;
    m_OuterView.m_Distance = 2.0f * Inner.m_Distance +
                             (Outer.m_Distance > Inner.m_Distance ? Outer.m_Distance - Inner.m_Distance : kLeastMore);
}

tp::K_MATH::CMatrix CActorHumanNpc::GetSightPlace(void) const noexcept
{
    if (!HasPart(ModelParts::Number_Head))
    {
        return CActorHuman::GetSightPlace();
    }

    tp::K_MATH::CMatrix Head = GetPartPlace(ModelParts::Number_Head);
    tp::K_MATH::CVector Place = GetWaistMatrix().GetColumn(tp::K_MATH::kTranslationColumn);
    Place.m_Y = Head.GetColumn(tp::K_MATH::kTranslationColumn).m_Y;
    Head.SetColumn(tp::K_MATH::kTranslationColumn, Place);

    return Head;
}

/** @brief Whether the place where others look is within the view, and no wall between. 0x1402B0020 (read). */
bool CActorHumanNpc::Sees(const CActor& Other, const ViewCone& View) const
{
    static constexpr uint32_t kWalls = 2; // of the groups of the level, as 0x140351FE0 asks

    const tp::K_MATH::CMatrix Head = GetSightPlace();
    const tp::K_MATH::CVector Place = Other.GetSightPlace().GetColumn(tp::K_MATH::kTranslationColumn);

    return View.Contains(Head, Place) &&
           !CollisionWorld::GetInstance().CheckLine(Head.GetColumn(tp::K_MATH::kTranslationColumn), Place, kWalls).m_bHit;
}

bool CActorHumanNpc::LookFor(const CActor& Player)
{
    bool HasJustNoticed = false;

    if (Sees(Player, m_InnerView))
    {
        HasJustNoticed = !m_bHasNoticed && m_bIsAware;
        m_bHasNoticed = true;
    }

    m_bIsAware = Sees(Player, m_OuterView);
    m_bHasNoticed = m_bHasNoticed && m_bIsAware;

    return HasJustNoticed;
}

/** @brief 0x1402B0710 (read), but for whom an enemy hates: those count from further away, too. */
const CActor* CActorHumanNpc::FindNearestSeen(uint32_t Kinds, const ViewCone& View) const
{
    static constexpr float kFarthest = 15.0f; // 0x140ABF80C

    const tp::K_MATH::CVector Eyes = GetSightPlace().GetColumn(tp::K_MATH::kTranslationColumn);
    const CActor* pNearest = nullptr;
    float Nearest = std::min(View.m_Distance, kFarthest);

    for (const std::unique_ptr<CActor>& Actor : ActorMan::GetInstance().GetActors())
    {
        if ((Actor->GetKind() & Kinds) == 0 || !Actor->IsActive() || Actor.get() == this)
        {
            continue;
        }

        const tp::K_MATH::CVector Place = Actor->GetSightPlace().GetColumn(tp::K_MATH::kTranslationColumn);
        const float Distance = tp::K_MATH::GetLength(Place - Eyes);

        if (Distance < Nearest && Sees(*Actor, View))
        {
            pNearest = Actor.get();
            Nearest = Distance;
        }
    }

    return pNearest;
}

/**
 * @brief At whom they look while nothing leads their head: the nearest one whom they see, until they do not see them any more. Only every
 * 16th frame, and not far from the camera. A part of 0x1401989D0, with 0x1402B09B0 (read).
 */
void CActorHumanNpc::LookAround(void)
{
    static constexpr uint32_t kFramesBetween = 16;
    static constexpr float kFarthestCamera = 15.0f; // 0x140ABF80C
    static constexpr uint32_t kKinds =
        Kind_Player | Kind_Companion | Kind_Enemy | Kind_Unknown10 | Kind_Person | Kind_Unknown800; // 0x83E

    const bool IsTheirTurn = (m_LookFrames++ + GetHandle().m_Index) % kFramesBetween == 0;

    if (!IsTheirTurn || m_HeadLook.IsLed() || IsLed() || m_HeadLook.GetLast() != nullptr)
    {
        return;
    }

    const tp::K_MATH::CVector Camera = CameraManager::GetInstance().GetMatrix().GetColumn(tp::K_MATH::kTranslationColumn);
    const CActor* const pNow = m_HeadLook.GetTarget();

    if (tp::K_MATH::GetLength(Camera - GetPosition()) > kFarthestCamera)
    {
        m_HeadLook.SetNoticed(nullptr);
    }
    else if (pNow == nullptr)
    {
        // As far as the inner view, twice.
        ViewCone Wide = m_InnerView;
        Wide.m_Distance *= 2.0f;
        m_HeadLook.SetNoticed(FindNearestSeen(kKinds, Wide));
    }
    else if (!Sees(*pNow, m_OuterView))
    {
        m_HeadLook.SetNoticed(nullptr);
    }
}

/** @brief Whether one of the motions for standing is on. Slot 335: 0x1401EE4F0 (read). */
bool CActorHumanNpc::IsStanding(void)
{
    const tp::mot::MotionPlayer* const pNow = GetMotion().IsCreated() ? GetMotion().GetChannel(0)->GetCurrent() : nullptr;

    return pNow != nullptr &&
           (pNow->GetMotion() == FindNumber(MotionNumber::Stand) || pNow->GetMotion() == FindNumber(MotionNumber::PersonStand));
}

/**
 * @brief At once for who stands about; who is led by a script, or still walks or turns, leaves it to their state. A part of 0x1401EF2D0
 * (read).
 */
void CActorHumanNpc::PlayTalkMotion(int32_t Number, int32_t Motion)
{
    static constexpr float kOneFrame = 1.0f / 60.0f; // 0x3C888889

    if (IsLed() || !(IsStanding() || GetSteering().IsDone()))
    {
        StateMessages::GetInstance().Send(Number, *this, *this, &Motion);
    }
    else if (Motion == tp::mot::MotionPackages::kNoMotion)
    {
        GetSteering().Change<CSteeringStay_Human>().m_TimeLimit = kOneFrame;
    }
    else
    {
        PlayIndexAndStop(Motion, { .m_BlendSeconds = kTalkBlendSeconds });
    }
}

/** @brief On the channel above the body's. In 0x1401EF2D0 (read). */
void CActorHumanNpc::MoveLips(void)
{
    if (const int32_t Lips = GetMotion().Find("_facial_lip_ad"); Lips != tp::mot::MotionPackages::kNoMotion)
    {
        tp::mot::MotionOrder Order;
        Order.m_Motion = Lips;
        Order.m_bLoops = true;
        Order.m_BlendTime = kTalkBlendSeconds;
        Order.m_Start = tp::mot::MotionOrder::Start::GoOn;
        Play(kFaceChannel, Order);
    }
}

void CActorHumanNpc::StopLips(void)
{
    if (tp::mot::MotionChannel* const pFace = GetMotion().GetChannel(kFaceChannel))
    {
        pFace->Stop();
    }
}

int32_t CActorHumanNpc::HandleMessage(const ActorMessage& Message)
{
    if (Message.m_Number == ActorMessage::kTalkEnds)
    {
        m_HeadLook.SetTarget(nullptr);
        m_HeadLook.SetLed(false);

        return 1;
    }

    if (Message.m_Number == ActorMessage::kTalksWith || Message.m_Number == ActorMessage::kTalkIsOver)
    {
        static constexpr float kLookOnSeconds = 0.3f; // 0x140ACE430

        const bool Talks = Message.m_Number == ActorMessage::kTalksWith;
        m_HeadLook.SetLed(true);

        if (!Talks)
        {
            m_HeadLook.KeepLooking(kLookOnSeconds);
        }

        m_HeadLook.SetTarget(Talks ? Message.m_pFrom : nullptr);

        if (Message.m_Value == 0)
        {
            PlayTalkMotion(Talks ? StateMessage::kTalkMotion : StateMessage::kStandMotion, Talks ? m_Talking : m_Standing);
            Talks ? MoveLips() : StopLips();
        }

        return 1;
    }

    // Who still makes the gesture of the talk stands again.
    if (Message.m_Number == ActorMessage::kVoiceEnds)
    {
        const tp::mot::MotionChannel* const pBody = GetMotion().GetChannel(0);
        const tp::mot::MotionPlayer* const pNow = pBody != nullptr ? pBody->GetCurrent() : nullptr;

        if (pNow != nullptr && m_Talking != tp::mot::MotionPackages::kNoMotion && pNow->GetMotion() == m_Talking)
        {
            PlayTalkMotion(StateMessage::kStandMotion, m_Standing);
        }

        StopLips();

        return 1;
    }

    if (Message.m_Number == ActorMessage::kUsed)
    {
        m_bIsSpokenTo = true;
        return 1;
    }

    return CActorHuman::HandleMessage(Message);
}
