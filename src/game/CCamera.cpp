#include "game/CCamera.h"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "game/CPathCamera.h"
#include "game/ScriptEventItem.h"

using namespace tp::K_MATH;

CMatrix CCamera::MakeOrbit(const CVector& Point, float Yaw, float Pitch, float Roll, float Distance) noexcept
{
    CMatrix Result = MakeRotationY(Yaw) * MakeRotationX(Pitch) * MakeRotationZ(Roll);
    Result.SetColumn(kTranslationColumn, Point - Result.GetColumn(kForwardColumn) * Distance);

    return Result;
}

CVector CCamera::GetTarget(void) const noexcept
{
    return m_Matrix.GetColumn(kTranslationColumn) + m_Matrix.GetColumn(kForwardColumn) * GetDistance();
}

float CCamera::GetDistance(void) const noexcept
{
    static constexpr float kAhead = 1.0f;

    return kAhead;
}

float CCamera::GetYawOf(const CVector& Direction) noexcept { return std::atan2(Direction.m_X, Direction.m_Z); }

float CCamera::GetPitchOf(const CVector& Direction) noexcept
{
    return std::atan2(-Direction.m_Y, std::sqrt(Direction.m_X * Direction.m_X + Direction.m_Z * Direction.m_Z));
}

void CCamera::TurnByHand(const StickInput& Hands, const CameraLever::Range& Most, float Seconds) noexcept
{
    m_Lever.Update(Hands, Seconds);
    m_Matrix = m_Lever.Turn(m_Matrix, Most);
}

CameraManager& CameraManager::GetInstance(void)
{
    static CameraManager s_Instance;

    return s_Instance;
}

void CameraManager::Add(CCamera& Camera)
{
    if (std::find(m_Cameras.begin(), m_Cameras.end(), &Camera) == m_Cameras.end())
    {
        m_Cameras.push_back(&Camera);
    }
}

void CameraManager::Remove(CCamera& Camera) noexcept
{
    std::erase(m_Cameras, &Camera);

    if (m_pActive == &Camera)
    {
        m_pActive = nullptr;
    }

    m_pBefore = m_pBefore != &Camera ? m_pBefore : nullptr;
}

LerpOption CameraManager::MakeOption(float Seconds) noexcept
{
    static constexpr float kCurve = 0.18f;
    static constexpr float kHandOver = 0.9f;
    static constexpr float kLastRate = 0.06f;

    LerpOption Option = LerpOption::InTime(Seconds, kCurve);
    Option.m_HandOver = kHandOver;
    Option.m_Rate = kLastRate;

    return Option;
}

/** @brief The longer it takes the longer it goes by the time alone. */
void CameraManager::SetActive(CCamera& Camera, float Seconds, CameraBlend Blend)
{
    static constexpr float kLastHandOver = 0.98f;
    static constexpr float kLong = 6.0f;
    static constexpr float kVeryLong = 15.0f;

    LerpOption Option = MakeOption(Seconds);
    Option.m_HandOver = std::lerp(Option.m_HandOver, kLastHandOver, std::clamp((Seconds - kLong) / (kVeryLong - kLong), 0.0f, 1.0f));
    SetActive(Camera, Option, Blend);
}

void CameraManager::SetActive(CCamera& Camera, const LerpOption& Option, CameraBlend Blend)
{
    static constexpr float kAtOnce = 0.01f;

    const float Seconds = Option.m_Seconds;
    const bool IsSame = m_pActive == &Camera;

    if (IsSame && Seconds <= 0.0f)
    {
        return;
    }

    const CPathCamera& OfScene = CPathCamera::GetInstance();

    if (ScriptEventItem::GetInstance().IsWaiting() && !OfScene.HasEnded() && &Camera != &OfScene)
    {
        return;
    }

    m_From = m_Matrix;
    m_ViewFrom = m_View;
    m_pBefore = m_pActive;
    m_pActive = &Camera;
    m_Blend = IsSame ? CameraBlend::FromPicture : Blend;
    m_Weight.Start(0.0f, 1.0f, Option);

    if (Seconds < kAtOnce || m_pBefore == nullptr)
    {
        m_Weight.Set(1.0f);
    }

    if (m_pBefore != nullptr)
    {
        m_pBefore->OnDeactivate();
    }

    Camera.OnActivate();
}

void CameraManager::Blend(float Seconds) noexcept
{
    static constexpr float kTurn = 2.0f * std::numbers::pi_v<float>;

    m_Weight.Update(Seconds);
    const float Weight = std::clamp(m_Weight.Get(), 0.0f, 1.0f);
    m_Matrix = m_pActive->GetMatrix();
    m_View = m_pActive->GetFieldOfView();

    if (Weight >= 1.0f || (m_Blend == CameraBlend::ByTarget && m_pBefore == nullptr))
    {
        return;
    }

    const auto Turn = [Weight](float From, float To) { return From + std::remainder(To - From, kTurn) * Weight; };

    if (m_Blend == CameraBlend::ByTarget)
    {
        const CVector Target = m_pBefore->GetTarget();

        m_Matrix = CCamera::MakeOrbit(Target + (m_pActive->GetTarget() - Target) * Weight, Turn(m_pBefore->GetYaw(), m_pActive->GetYaw()),
                                      Turn(m_pBefore->GetPitch(), m_pActive->GetPitch()), 0.0f,
                                      std::lerp(m_pBefore->GetDistance(), m_pActive->GetDistance(), Weight));
        m_View = std::lerp(m_pBefore->GetFieldOfView(), m_View, Weight);

        return;
    }

    const CVector From = m_From.GetColumn(kTranslationColumn);
    const CVector To = m_Matrix.GetColumn(kTranslationColumn);
    const CVector FromAhead = m_From.GetColumn(kForwardColumn);
    m_Matrix = CCamera::MakeOrbit(From + (To - From) * Weight, Turn(CCamera::GetYawOf(FromAhead), m_pActive->GetYaw()),
                                  Turn(CCamera::GetPitchOf(FromAhead), m_pActive->GetPitch()), 0.0f, 0.0f);
    m_View = std::lerp(m_ViewFrom, m_View, Weight);
}

void CameraManager::Update(float Seconds)
{
    static constexpr float kNearlyThere = 0.8f; // 0x140D4F088

    m_SecondsWithoutWalls = std::max(m_SecondsWithoutWalls - Seconds, 0.0f);

    for (CCamera* Camera : m_Cameras)
    {
        Camera->Calculate(Camera == m_pActive, Seconds);

        // In 0x140339830 (read): only the one that is seen, once the picture has nearly come to it.
        if (Camera == m_pActive && m_Hands && m_Weight.Get() >= kNearlyThere)
        {
            Camera->TurnByHand(*m_Hands, m_LeverRange, Seconds);
        }
        else
        {
            Camera->GetLever().Reset();
        }
    }

    if (m_pActive == nullptr)
    {
        return;
    }

    Blend(Seconds);
    m_Shakes.Update(m_Matrix, Seconds);
    m_State.m_Eye = m_Matrix.GetColumn(kTranslationColumn);
    m_State.m_Forward = m_Matrix.GetColumn(kForwardColumn);
    m_State.m_Up = m_Matrix.GetColumn(kUpColumn);
    m_State.m_View = Inverse(m_Matrix * MakeRotationY(std::numbers::pi_v<float>));
    m_State.m_VerticalFieldOfView = m_View;
    m_State.m_Near = kNear;
    m_State.m_Far = kFar;
}
