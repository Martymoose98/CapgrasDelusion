#include "game/CCamera.h"

#include <algorithm>
#include <numbers>

using namespace tp::K_MATH;

static constexpr int kUpColumn = 1;
static constexpr int kForwardColumn = 2;

CMatrix CCamera::MakeOrbit(const CVector& Point, float Yaw, float Pitch, float Roll, float Distance) noexcept
{
    CMatrix Result = MakeRotationY(Yaw) * MakeRotationX(Pitch) * MakeRotationZ(Roll);
    Result.SetColumn(kTranslationColumn, Point - Result.GetColumn(kForwardColumn) * Distance);

    return Result;
}

CameraManager& CameraManager::GetInstance(void)
{
    static CameraManager s_Instance;

    return s_Instance;
}

void CameraManager::Add(CCamera& Camera)
{
    m_Cameras.push_back(&Camera);
}

void CameraManager::Remove(CCamera& Camera) noexcept
{
    std::erase(m_Cameras, &Camera);

    if (m_pActive == &Camera)
    {
        m_pActive = nullptr;
    }
}

void CameraManager::SetActive(CCamera& Camera)
{
    if (m_pActive == &Camera)
    {
        return;
    }

    if (m_pActive != nullptr)
    {
        m_pActive->OnDeactivate();
    }

    m_pActive = &Camera;
    Camera.OnActivate();
}

void CameraManager::Update(void)
{
    for (CCamera* Camera : m_Cameras)
    {
        Camera->Calculate(Camera == m_pActive);
    }

    if (m_pActive == nullptr)
    {
        return;
    }

    const CMatrix& Matrix = m_pActive->GetMatrix();
    m_State.m_Eye = Matrix.GetColumn(kTranslationColumn);
    m_State.m_Forward = Matrix.GetColumn(kForwardColumn);
    m_State.m_Up = Matrix.GetColumn(kUpColumn);
    m_State.m_View = Inverse(Matrix * MakeRotationY(std::numbers::pi_v<float>));
    m_State.m_VerticalFieldOfView = m_pActive->GetFieldOfView();
    m_State.m_Near = kNear;
    m_State.m_Far = kFar;
}
