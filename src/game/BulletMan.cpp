#include "game/BulletMan.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "capgras/Log.h"
#include "game/AssetManager.h"
#include "game/CNormalBullet.h"
#include "game/CollisionWorld.h"
#include "libtp/math/VectorMath.h"

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

static constexpr float kRadiansPerDegree = std::numbers::pi_v<float> / 180.0f;

BulletMan& BulletMan::GetInstance(void)
{
    static BulletMan s_Instance;

    return s_Instance;
}

void BulletMan::LoadFiles(void)
{
    if (!m_Files)
    {
        m_Files = AssetManager::GetInstance().Load(AssetManager::Owner::Always, kPackName);
    }
}

void BulletMan::EndAll(void)
{
    for (const std::unique_ptr<CBulletCtrl>& Bullet : m_Bullets)
    {
        if (!Bullet->HasEnded())
        {
            Bullet->End();
        }
    }
}

void BulletMan::Finalize(void) noexcept
{
    Clear();
    m_Files = {};
}

template <typename T>
const T* BulletMan::Find(const char* File, int32_t Number) const noexcept
{
    const tp::res::Resource* const pFile = m_Files && m_Files->IsReady() ? m_Files->Find(tp::fnd::HashTextPtr(File)) : nullptr;

    if (pFile == nullptr)
    {
        return nullptr;
    }

    const std::span<const uint8_t> Bytes = pFile->GetHeader();
    const std::span<const T> Rows(reinterpret_cast<const T*>(Bytes.data()), Bytes.size() / sizeof(T));
    const auto Found = std::ranges::lower_bound(Rows, Number, {}, &T::m_Number);

    return Found != Rows.end() && Found->m_Number == Number ? &*Found : nullptr;
}

uint32_t BulletMan::ChooseKinds(const ShootAbility& Row, const CActor* pShooter) noexcept
{
    using Against = ShootAbility::Against;

    static constexpr uint32_t kFriends = CActor::Kind_Player | CActor::Kind_Companion | CActor::Kind_Unknown10; // 22
    static constexpr uint32_t kAll = 0x83F;                                                                    // 2111

    if (pShooter == nullptr)
    {
        return kAll;
    }

    switch (Row.m_Against)
    {
    case Against::ShootersTargets:
        return pShooter->GetTargets();

    case Against::Friends:
        return kFriends;

    case Against::Enemies:
        return CActor::Kind_Enemy;

    case Against::EnemiesToo:
        return CActor::Kind_Enemy | CActor::Kind_Unknown001;

    case Against::FriendsToo:
        return kFriends | CActor::Kind_Unknown001;

    default:
        return kAll;
    }
}

float BulletMan::GetFanAngle(int32_t Index, int32_t Count, float Degrees) noexcept
{
    const float Side = (Index & 1) != 0 ? Degrees * kRadiansPerDegree : -Degrees * kRadiansPerDegree;

    if ((Count & 1) == 0)
    {
        return static_cast<float>((Index >> 1) + 1) * Side - Side * 0.5f;
    }

    return Index > 0 ? static_cast<float>((Index + 1) >> 1) * Side : 0.0f;
}

CMatrix BulletMan::TurnAbout(const CMatrix& Place, int32_t Axis, float Angle) noexcept
{
    const CVector Way = Place.GetColumn(Axis) * std::sin(Angle * 0.5f);
    const CVector Position = Place.GetColumn(tp::K_MATH::kTranslationColumn);

    CMatrix Turned = tp::K_MATH::MakeTransform({}, { Way.m_X, Way.m_Y, Way.m_Z, std::cos(Angle * 0.5f) }, 1.0f) * Place;
    Turned.SetColumn(tp::K_MATH::kTranslationColumn, Position);

    return Turned;
}

std::unique_ptr<CBulletCtrl> BulletMan::MakeOne(const BulletShot& Shot, const ShootAbility& Row, const CMatrix& Place, uint32_t Kinds,
                                                const BulletAims& Aims, int32_t Index) const
{
    using Flight = BulletAbility::Flight;

    const BulletAbility* const pRow = FindBullet(Row.m_Bullet);
    const BulletLook* const pLook = pRow != nullptr ? FindLook(pRow->m_Number) : nullptr;

    if (pLook == nullptr)
    {
        return nullptr;
    }

    const CActor* const pShooter = CActor::Find(Shot.m_Shooter);
    const bool IsPlayers = pShooter != nullptr && (pShooter->GetKind() & CActor::Kind_Player) != 0;
    auto Bullet = std::make_unique<CNormalBullet>(*pRow, *pLook, Shot.m_Strength, IsPlayers);

    Bullet->SetStart(Place);
    Bullet->SetTeams(Kinds);
    Bullet->SetOrder(Shot.m_pOrder != nullptr ? *Shot.m_pOrder : BulletOrder());

    if (Row.m_Against != ShootAbility::Against::AllOfNobody)
    {
        Bullet->SetShooter(Shot.m_Shooter);
    }

    const bool HasAim = (pRow->m_Flight >= Flight::FirstWithAim && pRow->m_Flight <= Flight::LastWithAim) ||
                        (pRow->m_Flight >= Flight::FirstWithAimToo && pRow->m_Flight <= Flight::LastWithAimToo);

    if (const BulletAims::Aim* const pAim = HasAim ? Aims.GetFor(Index) : nullptr)
    {
        Bullet->SetAim(*pAim);
    }

    return Bullet;
}

void BulletMan::MeetWallBefore(CBulletCtrl& Bullet, const CActor& Shooter)
{
    static constexpr uint32_t kSolid = ToMask(CollisionGroup::Floor) | ToMask(CollisionGroup::Wall) | ToMask(CollisionGroup::Box); // 67

    const CollisionHit Hit = CollisionWorld::GetInstance().CheckLine(Shooter.GetWaist(), Bullet.GetWaist(), kSolid);

    // Not built: things that can be hit do not count (slots 51 and 53 of whom the wall belongs to).
    if (Hit.m_bHit && CActor::Find({ Hit.m_Owner.m_Index, Hit.m_Owner.m_Serial }) == nullptr)
    {
        Bullet.OnMeetLevel(Hit);
    }
}

bool BulletMan::Add(std::unique_ptr<CBulletCtrl> Bullet)
{
    if (Bullet == nullptr || m_Bullets.size() >= kMaxBullets)
    {
        return false;
    }

    m_Bullets.push_back(std::move(Bullet));

    return true;
}

int32_t BulletMan::Make(const BulletShot& Shot)
{
    using Pattern = ShootAbility::Pattern;

    const ShootAbility* const pRow = FindShot(Shot.m_Number);

    if (pRow == nullptr)
    {
        return 0;
    }

    const CActor* const pShooter = CActor::Find(Shot.m_Shooter);
    const bool IsPlayers = pShooter != nullptr && (pShooter->GetKind() & CActor::Kind_Player) != 0;
    const uint32_t Kinds = Shot.m_Kinds != 0 ? Shot.m_Kinds : ChooseKinds(*pRow, pShooter);
    const bool IsFan = pRow->m_Pattern == Pattern::Fan || pRow->m_Pattern == Pattern::FanToo;

    if (pRow->m_LevelsOut > 0.0f && IsPlayers)
    {
        capgras::NotBuilt(0x140314060, "a player's shot that is turned to an enemy ahead");
    }

    if (!IsFan && pRow->m_Pattern != Pattern::Same)
    {
        capgras::NotBuilt(0x140312C90, "the other patterns of a shot: its bullets go one like the other");
    }

    const CMatrix Place = pRow->m_Pitch != 0.0f
                              ? TurnAbout(Shot.m_Place, tp::K_MATH::kLeftColumn, -pRow->m_Pitch * kRadiansPerDegree)
                              : Shot.m_Place;
    const BulletAims Aims = Shot.m_pAims != nullptr ? *Shot.m_pAims
                            : pRow->m_Choice != ShootAbility::AimChoice::None ? BulletAims::Find(*pRow, Kinds, Place, pShooter)
                                                                              : BulletAims();
    int32_t Made = 0;

    for (int32_t Index = 0; Index < pRow->m_Count; ++Index)
    {
        const CMatrix Turned =
            IsFan ? TurnAbout(Place, tp::K_MATH::kUpColumn, GetFanAngle(Index, pRow->m_Count, pRow->m_FanAngle)) : Place;
        const float Waiting = Shot.m_Delay + static_cast<float>(Index) * pRow->m_Interval;
        std::unique_ptr<CBulletCtrl> Bullet = MakeOne(Shot, *pRow, Turned, Kinds, Aims, Index);

        if (Bullet == nullptr)
        {
            continue;
        }

        if (Waiting > 0.0f)
        {
            Bullet->SetWaiting(Waiting);
        }
        else if (!Bullet->Begin())
        {
            continue;
        }

        if (IsPlayers)
        {
            MeetWallBefore(*Bullet, *pShooter);
        }

        Made += Add(std::move(Bullet)) ? 1 : 0;
    }

    return Made;
}

void BulletMan::Execute(float Seconds)
{
    // A bullet may make more of them, so by number.
    for (size_t Index = 0; Index < m_Bullets.size();)
    {
        if (m_Bullets[Index]->Update(Seconds))
        {
            ++Index;
        }
        else
        {
            m_Bullets.erase(m_Bullets.begin() + static_cast<ptrdiff_t>(Index));
        }
    }
}
