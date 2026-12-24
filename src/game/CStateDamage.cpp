#include "game/CStateDamage.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <iterator>
#include <map>
#include <string>
#include <vector>

#include "capgras/Log.h"
#include "game/ActorMotion.h"
#include "game/AssetManager.h"
#include "game/CAudioMan.h"
#include "game/DamageInfo.h"
#include "game/GameDifficult.h"
#include "game/GameRandom.h"
#include "game/MotionLoan.h"

using tp::K_MATH::CVector;
using MotionNumber = CActorVehicle::MotionNumber;

/** @brief The first of retail's numbers that is more urgent than what an actor does by itself. */
static constexpr int32_t kDamagePriority = 4; // 0x1401FA1D0
static constexpr int32_t kDeadPriority = 9;   // 0x1401FA840

/** @brief Where a hit came from, seen from who was hit. 0x1400E07A0 (read). */
enum class HitSide : uint8_t
{
    Behind = 1,
    Left = 2,
    Right = 3, // or before it
};

static HitSide FindSide(const CActorVehicle& Who, const CVector& Push) noexcept
{
    static constexpr float kBehind = 0.7f;

    if (tp::K_MATH::DotProduct(Who.GetMatrix().GetColumn(tp::K_MATH::kForwardColumn), Push) > kBehind)
    {
        return HitSide::Behind;
    }

    return tp::K_MATH::DotProduct(Who.GetMatrix().GetColumn(tp::K_MATH::kLeftColumn), Push) < 0.0f ? HitSide::Left : HitSide::Right;
}

CStateDamage_Human::CStateDamage_Human(const DamageResult& Result, const CActorVehicle& Who)
    : CState(kDamagePriority), m_LostLife(Result.m_LostLife)
{
    if (Result.m_pHit != nullptr)
    {
        m_Push = Result.m_pHit->GetPush(Who);
    }
}

void CStateDamage_Human::Enter(CActorVehicle& Who)
{
    using Flag = CActorVehicle::HitFlag;

    if (Who.HasHitFlag(Flag::GuardHeld) || Who.HasHitFlag(Flag::GuardBroken))
    {
        capgras::NotBuilt(0x1401FAEC0, "how shades guard, and how they reel when their guard breaks");
    }

    if (Who.HasHitFlag(Flag::Thrown) || Who.HasHitFlag(Flag::ThrownFar) || Who.IsInAir())
    {
        capgras::NotBuilt(0x1401F9FD0, "shades that are thrown through the air: they only fall down");
        Fall(Who);
    }
    else if (Who.HasHitFlag(Flag::Heavy) && m_LostLife >= Who.GetLifeToFall())
    {
        Fall(Who);
    }
    else
    {
        Flinch(Who);
    }
}

void CStateDamage_Human::Flinch(CActorVehicle& Who)
{
    using Flag = CActorVehicle::HitFlag;

    // By the side the hit came from. From behind there is one motion, from the others there are two.
    const bool IsMiddle = Who.HasHitFlag(Flag::Middle) || Who.HasHitFlag(Flag::Heavy);
    const float Speed = IsMiddle ? GameRandom::GetFloat(1.5f, 1.8f) : GameRandom::GetFloat(2.0f, 2.5f);
    const int32_t Second = GameRandom::Get() & 1;
    MotionNumber Motion = IsMiddle ? MotionNumber::DamageMiddleBehind : MotionNumber::DamageSmallBehind;

    if (const HitSide Side = FindSide(Who, m_Push); Side != HitSide::Behind)
    {
        const auto First = Side == HitSide::Left ? (IsMiddle ? MotionNumber::DamageMiddleLeft : MotionNumber::DamageSmallLeft)
                                                 : (IsMiddle ? MotionNumber::DamageMiddleRight : MotionNumber::DamageSmallRight);
        Motion = static_cast<MotionNumber>(static_cast<int32_t>(First) + Second);
    }

    m_Step = Step::Flinches;
    Who.PlayNumber(Motion, { .m_Speed = Speed, .m_bLoops = false, .m_bAnew = true });
}

/**
 * @brief How long somebody lies there, by the share of life that is left. In 0x1401A7DD0 (read), as it is: 1 s, but the longer the more
 * is left between a tenth and four tenths, and the longest below that. Not built: a class can have numbers of its own (0x1405A5F80).
 */
static float DrawLieSeconds(float Share) noexcept
{
    static constexpr float kNoneAbove = 0.5f; // 0x14112B71C and on
    static constexpr float kLeast = 1.0f;
    static constexpr float kMost = 3.0f;
    static constexpr float kFrom = 0.1f;
    static constexpr float kTo = 0.4f;
    static constexpr float kMostExtra = 1.0f;
    static constexpr float kExtraTo = 0.3f;

    if (Share > kNoneAbove)
    {
        return 0.0f;
    }

    const auto Rise = [Share](float To, float Low, float High)
    {
        return Share >= To ? Low : Share <= kFrom ? High : (Share - kFrom) / (To - kFrom) * (High - Low) + Low;
    };
    const snow::DifficultParam& Difficulty = snow::GameDifficult::GetInstance().Get();
    const float Seconds = Rise(kTo, kLeast, kMost) + GameRandom::GetFloat(0.0f, Rise(kExtraTo, 0.0f, kMostExtra));

    return Seconds * GameRandom::GetFloat(Difficulty.m_LieLeast, Difficulty.m_LieMost);
}

void CStateDamage_Human::Fall(CActorVehicle& Who)
{
    const Param::ParameterSetAccessor* const pNumbers = Who.GetParameters();
    const bool HasLife = pNumbers != nullptr && pNumbers->GetMaxLife() > 0;
    const float Share = HasLife ? static_cast<float>(pNumbers->GetLife()) / static_cast<float>(pNumbers->GetMaxLife()) : 1.0f;

    m_LieSeconds = DrawLieSeconds(Share);
    m_bFromBehind = tp::K_MATH::DotProduct(Who.GetMatrix().GetColumn(tp::K_MATH::kForwardColumn), m_Push) > 0.0f;
    m_Step = Step::Falls;
    Who.PlayNumber(m_bFromBehind ? MotionNumber::FallFromBehind : MotionNumber::FallFromFront, { .m_bLoops = false, .m_bAnew = true });
}

void CStateDamage_Human::Exit(CActorVehicle& Who)
{
    Who.SetLying(false);
}

bool CStateDamage_Human::Execute(CActorVehicle& Who, float Seconds)
{
    switch (m_Step)
    {
    case Step::Falls:
        if (Who.HasMotionEnded())
        {
            m_Step = Step::Lies;
            Who.SetLying(true);
            Who.PlayNumber(m_bFromBehind ? MotionNumber::LieFromBehind : MotionNumber::LieFromFront, { .m_bLoops = true, .m_bAnew = true });
        }

        return false;

    case Step::Lies:
        m_LieSeconds -= Seconds;

        if (m_LieSeconds <= 0.0f)
        {
            m_Step = Step::GetsUp;
            Who.SetLying(false);
            Who.PlayNumber(m_bFromBehind ? MotionNumber::RiseFromBehind : MotionNumber::RiseFromFront,
                           { .m_bLoops = false, .m_bAnew = true });
        }

        return false;

    case Step::Over:
        return true;

    default:
        break;
    }

    if (!Who.HasMotionEnded())
    {
        return false;
    }

    m_Step = Step::Over;
    StateMessages::GetInstance().Send(StateMessage::kBackToOwnState, Who, Who);

    return true;
}

CStateDead_Human::CStateDead_Human(const CActorVehicle& Who)
    : CState(kDeadPriority), m_bWasLying(Who.IsLying()), m_WaitSeconds(GameRandom::GetFloat(0.8f, 1.2f))
{}

/** @brief Some people have no fall, but a motion in which they lie there dead, for a scene. Blended slowly it is one. Ours. */
static bool LieDown(CActorVehicle& Who, uint32_t First)
{
    static constexpr const char* kLying[] = { "_dead_a", "_dead_b", "_dead_c", "_dead_lp", "_eid_all_dead_a", "_eid_all_dead_b", "_eid_all_dead_c" };
    static constexpr float kFallSeconds = 0.45f;

    for (size_t Step = 0; Step < std::size(kLying); ++Step)
    {
        const int32_t Motion = Who.GetMotion().Find(kLying[(First + Step) % std::size(kLying)]);

        if (Who.PlayIndex(Motion, { .m_BlendSeconds = kFallSeconds, .m_bLoops = true, .m_bAnew = true }))
        {
            return true;
        }
    }

    return false;
}

/**
 * @brief The cry of the dying, ours like all that lets people die. The game has one for men and one for women, which the tables of their motions
 * name (old_resource/timing: the guards' for 21003 to 21005, the young women's for 22004). It has none for children, who have the same, higher.
 */
static void CryOut(const CActorVehicle& Who)
{
    static constexpr uint32_t kCryOfMen = 21005;
    static constexpr uint32_t kCryOfWomen = 22005;
    static constexpr size_t kShortNames = 6; // three letters and a number: from where, how old, and what
    static constexpr size_t kAge = 1;
    static constexpr size_t kSex = 2;
    static constexpr float kBoysPitch = 700.0f; // cents
    static constexpr float kGirlsPitch = 400.0f;

    const std::string Model = Who.GetModelName();
    const bool IsShort = Model.size() == kShortNames;
    const auto GetLetter = [&Model](size_t Place) { return std::tolower(static_cast<unsigned char>(Model[Place])); };

    // The few with a longer name are women, and one is a girl.
    const bool IsWoman = !IsShort || GetLetter(kSex) == 'w';
    const bool IsChild = IsShort ? GetLetter(kAge) == 'c' : _strnicmp(Model.c_str(), "yonah", 5) == 0;
    const float Pitch = !IsChild ? 0.0f : IsWoman ? kGirlsPitch : kBoysPitch;
    const CVector Place = Who.GetWaist();

    CAudioMan::GetInstance().PlaySe(IsWoman ? kCryOfWomen : kCryOfMen, &Place, 1.0f, 0.0f, Pitch);
}

void CStateDead_Human::Enter(CActorVehicle& Who)
{
    const float Speed = GameRandom::GetFloat(0.8f, 1.2f);
    const auto Second = GameRandom::Get() & 1;

    // A script can want it of somebody who is still well.
    if (Who.IsAlive())
    {
        Who.Kill();
    }

    // Whoever lies on the ground dies there (inferred: which of its two pairs retail takes comes from a number that was not followed).
    const MotionNumber First = m_bWasLying ? MotionNumber::DieFromFront : MotionNumber::Die;
    const MotionNumber Other = m_bWasLying ? MotionNumber::DieFromBehind : MotionNumber::DieOther;

    const bool Falls = Who.PlayNumber(Second != 0 ? Other : First, { .m_Speed = Speed, .m_bLoops = false, .m_bAnew = true });

    // Ours, since the game lets no people die: they stay where they lie.
    if ((Who.GetKind() & CActor::Kind_Person) != 0)
    {
        CryOut(Who);
        m_bStaysLying = Falls;
        m_bBorrows = !Falls;
        m_Lender = Falls ? tp::fnd::SharedHandle<tp::res::ResourcePack>()
                         : AssetManager::GetInstance().Load(AssetManager::Owner::Script, "snow/chara/dyg010");
    }
}

void CStateDead_Human::BorrowFall(CActorVehicle& Who)
{
    static constexpr const char* kFalls[] = { "_dm_die_01", "_dm_die_02" };
    static constexpr const char* kLent[] = { "lent_die_01", "lent_die_02" };
    static constexpr const char* kStay = "_01_stay^lo_01";
    static constexpr const char* kOtherStays[] = { "_01_stay^lo_04", "_01_stayrot^l^lo_01" }; // of some women
    static constexpr float kFadeSecondsOfPeople = 0.6f;

    // They have to stay as long as somebody plays them, so all models keep theirs.
    static std::map<std::string, std::vector<uint8_t>> s_Loans;

    const uint32_t Which = GameRandom::Get() % std::size(kFalls);
    std::vector<uint8_t>& Loan = s_Loans[Who.GetModelName() + kLent[Which]];
    const tp::mot::Cjf* const pBones = Who.GetMotion().GetSkeleton();
    ActorMotion Guard;

    if (Loan.empty() && pBones != nullptr && m_Lender && m_Lender->IsReady() && Guard.Create(*m_Lender, 1, 1))
    {
        int32_t Stay = Who.GetMotion().Find(kStay);

        for (const char* const pOther : kOtherStays)
        {
            Stay = Stay != tp::mot::MotionPackages::kNoMotion ? Stay : Who.GetMotion().Find(pOther);
        }

        const tp::mot::Cmf Own = Who.GetMotion().GetMotions().Get(Stay);
        const tp::mot::Cmf Theirs = Guard.GetMotions().Get(Guard.Find(kStay));
        const tp::mot::Cmf Fall = Guard.GetMotions().Get(Guard.Find(kFalls[Which]));

        Loan = LendMotion(Fall, { *Guard.GetSkeleton(), Theirs }, { *pBones, Own }, kLent[Which]);
    }

    const bool HasFall = !Loan.empty() && Who.GetMotion().AddMotions(tp::res::Kpk(Loan));
    m_bStaysLying = (HasFall && Who.PlayIndex(Who.GetMotion().Find(kLent[Which]), { .m_bLoops = false, .m_bAnew = true })) || LieDown(Who, Which);

    // Who has nothing to lie down with fades away at once, and quickly, since the material of their hair cannot fade.
    if (!m_bStaysLying)
    {
        m_bHasEnded = true;
        m_WaitSeconds = 0.0f;
        m_FadeSeconds = kFadeSecondsOfPeople;
        m_FadeLeft = m_FadeSeconds;
    }
}

bool CStateDead_Human::Execute(CActorVehicle& Who, float Seconds)
{
    static constexpr float kLongest = 5.0f; // whatever the motion does

    if (m_bBorrows && !(m_Lender && m_Lender->IsLoading()))
    {
        m_bBorrows = false;
        BorrowFall(Who);
        m_Lender = {};
    }

    if (m_bStaysLying || m_bBorrows)
    {
        return false;
    }

    m_bHasEnded = m_bHasEnded || Who.HasMotionEnded() || GetTime() > kLongest;

    if (!m_bHasEnded)
    {
        return false;
    }

    if (m_WaitSeconds > 0.0f)
    {
        m_WaitSeconds -= Seconds;

        return false;
    }

    if (m_FadeLeft == m_FadeSeconds)
    {
        Who.FadeAway();
    }

    m_FadeLeft -= Seconds;
    Who.SetColorAlpha(std::clamp(m_FadeLeft / m_FadeSeconds, 0.0f, 1.0f));

    if (m_FadeLeft <= 0.0f)
    {
        Who.SetShown(false);
        Who.Vanish();
    }

    return false;
}

void CStateFlick_Human::Enter(CActorVehicle& Who)
{
    static constexpr float kBlendSeconds = 0.1f;

    Who.PlayNumber(CActorVehicle::MotionNumber::Flick, { .m_BlendSeconds = kBlendSeconds, .m_bLoops = false, .m_bAnew = true });
}

bool CStateFlick_Human::Execute(CActorVehicle& Who, float /*Seconds*/)
{
    if (Who.HasMotionEnded())
    {
        StateMessages::GetInstance().Send(StateMessage::kBackToOwnState, Who, Who);
    }

    return false;
}
