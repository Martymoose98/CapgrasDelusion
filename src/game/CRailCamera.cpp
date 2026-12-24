#include "game/CRailCamera.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

#include "game/ActorPlayable.h"
#include "game/PlaceMath.h"
#include "game/PlayableManager.h"
#include "game/ScriptPathScenes.h"
#include "game/ScriptScenes.h"
#include "libtp/math/VectorMath.h"

using namespace tp::K_MATH;

static constexpr float kPi = std::numbers::pi_v<float>;
static constexpr float kRadiansPerDegree = kPi / 180.0f;
static constexpr CVector kUp = { 0.0f, 1.0f, 0.0f };

CRailCamera& CRailCamera::Get(size_t Index)
{
    static std::array<CRailCamera, kCount> s_Cameras;

    return s_Cameras[Index % kCount];
}

void CRailCamera::Clear(void) noexcept
{
    m_Number = kNoRail;
    m_pRail = nullptr;
    m_pEye = nullptr;
    m_pTarget = nullptr;
    m_CameraWay.reset();
    m_bIsNew = true;
    m_SlowSeconds = -1.0f;
}

static const PathFile::Way* FindWay(const RailParam::WayNumber& Which)
{
    return Which.m_File >= 0 ? ScriptPathScenes::GetInstance().FindWay(Which.m_File, Which.m_Way) : nullptr;
}

bool CRailCamera::SetRail(int32_t Number, const RailParam& Param)
{
    static constexpr size_t kLeastForWay = 3; // keys

    const PathFile::Way* const pRail = FindWay(Param.m_Rail);
    m_CameraWay.reset();

    if (pRail == nullptr || pRail->m_Keys.empty())
    {
        return false;
    }

    m_Number = Number;
    m_Param = Param;

    const PathFile::Key& First = pRail->m_Keys.front();
    const PathFile::Key& Last = pRail->m_Keys.back();
    m_Begin = First.m_Matrix.GetColumn(kTranslationColumn);
    m_End = Last.m_Matrix.GetColumn(kTranslationColumn);

    float From = First.m_Data.m_Values[CpfKey::Value_FieldOfView];
    float To = Last.m_Data.m_Values[CpfKey::Value_FieldOfView];
    From = From > 0.0f ? From : To;
    To = To > 0.0f ? To : From;

    if (From > 0.0f && To > 0.0f)
    {
        m_Views[0] = From * kRadiansPerDegree;
        m_Views[1] = To * kRadiansPerDegree;
    }

    m_pRail = pRail->m_Keys.size() >= kLeastForWay ? pRail : nullptr;
    m_pEye = FindWay(Param.m_Eye);
    m_pTarget = FindWay(Param.m_Target);

    return true;
}

static CVector GetPlayerWaist(const snow::ActorPlayable& Player) noexcept
{
    return Transform(Player.GetMatrix(), Player.GetWaistOffset());
}

void CRailCamera::OnActivate(void)
{
    m_bIsNew = true;

    if (const snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer())
    {
        m_bIsNew = false;
        m_Player.Set(GetPlayerWaist(*pPlayer));
    }
}

void CRailCamera::OnDeactivate(void)
{
    m_SlowSeconds = -1.0f;
    m_SlowTime = 0.0f;
}

void CRailCamera::Follow(const Vector& Player, float Seconds) noexcept
{
    static constexpr float kRate = 0.1f;      // 0x14116D11C
    static constexpr float kSlowRate = 0.02f; // 0x140AC24C8
    static constexpr float kFarthest = 5.0f;  // 0x14116D120, metres that it may be behind

    if (m_SlowSeconds > 0.0f)
    {
        m_SlowTime += Seconds;

        if (m_SlowTime >= m_SlowSeconds)
        {
            m_SlowSeconds = -1.0f;
            m_SlowTime = 0.0f;
        }
    }

    // From one rail to the next it does not follow slowly, too.
    const CameraManager& Cameras = CameraManager::GetInstance();
    const bool ComesFromRail = Cameras.GetBefore() == &Get(0) || Cameras.GetBefore() == &Get(1);
    const CVector Way = Player - m_Player.Get();

    if (m_bIsNew || (ComesFromRail && Cameras.IsChanging()))
    {
        m_bIsNew = false;
        m_Player.Set(Player);
    }
    else if (GetLength(Way) > kFarthest)
    {
        m_Player.Set(Player - GetDirection(Way) * kFarthest);
    }
    else
    {
        m_Player.SetTarget(Player);
    }

    m_Player.SetRate(m_SlowSeconds > 0.0f ? std::lerp(kSlowRate, kRate, m_SlowTime / m_SlowSeconds) : kRate);
    m_Player.Update(Seconds);
}

/** @brief To the side of a way over the ground. */
static CVector GetSide(const CVector& From, const CVector& To) noexcept
{
    const CVector Side = Cross(kUp, { To.m_X - From.m_X, 0.0f, To.m_Z - From.m_Z });

    return GetLength(Side) > 0.0f ? Normalize(Side) : CVector{};
}

/**
 * @brief How far along a way somebody is, from 0 to 1, and where that is on it. 0x140409CE0 (read): each piece of the way has a band of
 * this half width, whose ends are cut so that it fits to the next one. Who is in none of them is at the nearest key.
 */
static float FindShare(const PathFile::Way& Way, const CVector& Place, float HalfWidth, CVector& Nearest)
{
    const auto& Keys = Way.m_Keys;
    const auto GetPlace = [&Keys](size_t Index) { return Keys[Index].m_Matrix.GetColumn(kTranslationColumn); };
    const auto Flatten = [](const CVector& Point) { return CVector{ Point.m_X, 0.0f, Point.m_Z }; };
    const CVector Point = Flatten(Place);
    CVector SideFrom = GetSide(GetPlace(0), GetPlace(1));

    for (size_t Index = 0; Index + 1 < Keys.size(); ++Index)
    {
        const CVector From = Flatten(GetPlace(Index));
        const CVector To = Flatten(GetPlace(Index + 1));
        const CVector Ahead = GetLength(To - From) > 0.0f ? Normalize(To - From) : CVector{};
        CVector SideTo = GetSide(From, To);

        if (Index + 2 < Keys.size())
        {
            const CVector Both = SideFrom + GetSide(To, GetPlace(Index + 2));
            SideTo = GetLength(Both) > 0.0f ? Normalize(Both) : SideTo;
        }

        // The corners in turn; inside, the point is on the same side of all four edges.
        const std::array<CVector, 4> Corners = { From + SideFrom * HalfWidth, From - SideFrom * HalfWidth, To - SideTo * HalfWidth,
                                                 To + SideTo * HalfWidth };
        bool IsLeft = true;
        bool IsRight = true;

        for (size_t Corner = 0; Corner < Corners.size(); ++Corner)
        {
            const CVector Edge = Corners[(Corner + 1) % Corners.size()] - Corners[Corner];
            const CVector ToPoint = Point - Corners[Corner];
            const float Turn = Edge.m_X * ToPoint.m_Z - Edge.m_Z * ToPoint.m_X;
            IsLeft = IsLeft && Turn >= 0.0f;
            IsRight = IsRight && Turn <= 0.0f;
        }

        if (IsLeft || IsRight)
        {
            const CVector Off = Point - (From + Ahead * DotProduct(Point - From, Ahead));
            const float Distance = GetLength(Off);
            CVector Begin = From;
            CVector End = To;

            if (Distance > 0.0f)
            {
                const CVector Direction = Off * (1.0f / Distance);
                Begin = From + SideFrom * (Distance / DotProduct(Direction, SideFrom));
                End = To + SideTo * (Distance / DotProduct(Direction, SideTo));
            }

            const float Length = GetLength(End - Begin);
            const float Share = Length > 0.0f ? std::clamp(GetLength(Point - Begin) / Length, 0.0f, 1.0f) : 0.0f;
            Nearest = GetPlace(Index) + (GetPlace(Index + 1) - GetPlace(Index)) * Share;

            return std::lerp(Keys[Index].m_Seconds, Keys[Index + 1].m_Seconds, Share) / Way.GetLength();
        }

        SideFrom = SideTo;
    }

    const auto GetDistance = [&Place](const PathFile::Key& Each) { return GetLength(Each.m_Matrix.GetColumn(kTranslationColumn) - Place); };
    const auto Found = std::ranges::min_element(Keys, {}, GetDistance);
    Nearest = Found->m_Matrix.GetColumn(kTranslationColumn);

    // Retail answers the key's time here, and not the share of the way: from the second key on that is mostly the end of the rail.
    return Found->m_Seconds;
}

CRailCamera::Along CRailCamera::FindAlong(void) const
{
    const CVector& Player = m_Player.Get();
    const CVector Rail = m_End - m_Begin;
    const float Length = GetLength(Rail);
    const CVector Direction = Length > 0.0f ? Rail * (1.0f / Length) : CVector{};
    const float Metres = std::clamp(DotProduct(Player - m_Begin, Direction), 0.0f, Length);

    Along Result;
    Result.m_Share = Length > 0.0f ? Metres / Length : 0.0f;

    if (m_pRail != nullptr)
    {
        CVector Nearest;
        Result.m_Share = FindShare(*m_pRail, Player, m_Param.m_HalfWidth, Nearest);
        const CVector Off = Player - Nearest;

        if (m_Param.m_MostBeside > 0.0f && GetLength(Off) > 0.0f)
        {
            Result.m_Beside = Normalize(Off) * std::min(GetLength(Off), m_Param.m_MostBeside);
        }
    }

    Result.m_Eye = m_Begin + Direction * (std::lerp(m_Param.m_More[0], m_Param.m_More[1], Result.m_Share) + Metres);

    return Result;
}

void CRailCamera::SetView(const CMatrix& Matrix, float Distance) noexcept
{
    m_Matrix = Matrix;
    m_Distance = Distance;
    m_Target = Matrix.GetColumn(kTranslationColumn) + Matrix.GetColumn(kForwardColumn) * Distance;
}

/** @brief The whole camera of a level's file goes on with the player. False if there is none. */
bool CRailCamera::LookAsCameraWay(const Along& Now)
{
    static constexpr int32_t kFileOfRails = 3; // of the level: 0x1411595C0

    const auto Path = ScriptScenes::GetInstance().FindCamera(kFileOfRails, *m_CameraWay);

    if (!Path.IsReady())
    {
        return false;
    }

    const auto View = Path.GetView(Path.GetLength() * Now.m_Share);
    SetView(View.m_Matrix * MakeRotationY(kPi), kUsualDistance);
    m_FieldOfView = View.m_FieldOfView > 0.0f ? View.m_FieldOfView : m_FieldOfView;

    return true;
}

/** @brief It is where m_Eye says, and looks ahead there, or at something. */
void CRailCamera::LookAsWay(const Along& Now, Vector Target)
{
    static constexpr float kUsualDegrees = 50.0f;

    float Share = 0.0f;
    const size_t Key = m_pEye->FindKey(m_pEye->GetLength() * Now.m_Share, Share);
    CMatrix Place = m_pEye->GetMatrix(Key, Share);
    const CVector Eye = Place.GetColumn(kTranslationColumn) + Now.m_Beside;
    const float View = m_pEye->GetValue(Key, Share, CpfKey::Value_FieldOfView, kUsualDegrees) * kRadiansPerDegree;
    m_FieldOfView = View > 0.0f ? View : m_FieldOfView;

    static constexpr int32_t kAlways = 100; // of m_LooksAhead

    if (m_Param.m_LooksAhead == kAlways || (m_Param.m_LooksAhead == 0 && m_pTarget == nullptr))
    {
        // Retail leaves what is beside the way out of the picture here, but not out of what the picture goes by.
        SetView(Place, kUsualDistance);
        m_Target = m_Target + Now.m_Beside;

        return;
    }

    Target = m_pTarget != nullptr ? Target + Now.m_Beside : Target;
    const CVector Way = Target - Eye;
    const CMatrix Turned = GetLength(Way) > 0.0f ? LookAlong(Normalize(Way), Place.GetColumn(kUpColumn), Eye) : CMatrix();
    SetView(Turned, GetLength(Way));
}

/** @brief It is on the straight line, a little to the side with the player, and looks at them. */
void CRailCamera::LookFromRail(const Along& Now, Vector Target) noexcept
{
    static constexpr float kLeastAngle = -360.0f; // from there on the row says one

    CVector Eye = Now.m_Eye;

    if (const CVector Side = GetSide(m_Begin, m_End); m_Param.m_MostBeside > 0.0f && GetLength(Side) > 0.0f)
    {
        const float Off = DotProduct(m_Player.Get() - m_Begin, Side) - m_Param.m_Beside;
        Eye = Eye + Side * std::clamp(Off, -m_Param.m_MostBeside, m_Param.m_MostBeside);
    }

    Target.m_Y += m_Param.m_Height;
    const CVector Way = Target - Eye;
    const float Distance = GetLength(Way);
    const float Yaw = m_Param.m_Yaw >= kLeastAngle ? m_Param.m_Yaw * kRadiansPerDegree : GetYawOf(Way);
    const float Pitch = m_Param.m_Pitch >= kLeastAngle ? m_Param.m_Pitch * kRadiansPerDegree : GetPitchOf(Way);

    CMatrix Matrix = MakeRotationY(Yaw) * MakeRotationX(Pitch);
    Matrix.SetColumn(kTranslationColumn, Eye);
    SetView(Matrix, Distance);
    m_FieldOfView = std::lerp(m_Views[0], m_Views[1], Now.m_Share);
}

void CRailCamera::Calculate(bool IsActive, float Seconds)
{
    const snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer();

    if (!IsActive || pPlayer == nullptr || m_Number == kNoRail)
    {
        return;
    }

    Follow(GetPlayerWaist(*pPlayer), Seconds);

    const Along Now = FindAlong();

    if (m_CameraWay)
    {
        LookAsCameraWay(Now); // without that camera it stays where it is, as in retail

        return;
    }

    CVector Target = m_Player.Get();

    if (m_pTarget != nullptr)
    {
        float Share = 0.0f;
        const size_t Key = m_pTarget->FindKey(m_pTarget->GetLength() * Now.m_Share, Share);
        Target = m_pTarget->GetMatrix(Key, Share).GetColumn(kTranslationColumn);
    }

    if (m_pEye != nullptr)
    {
        LookAsWay(Now, Target);
    }
    else
    {
        LookFromRail(Now, Target);
    }
}
