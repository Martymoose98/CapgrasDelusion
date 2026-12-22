#include "game/CTitleTask.h"

#include <numbers>

#include "game/BgManager.h"
#include "game/CLightMan.h"
#include "game/SnowEffectMan.h"
#include "game/TitleBG.h"

using snow::TitleBG;

// The numbers of 0x14042D310.
static constexpr tp::K_MATH::CVector kCameraPoint = { -0.698000014f, 5.00449991f, -21.4048996f };
static constexpr float kCameraYaw = 0.0740260035f;
static constexpr float kCameraPitch = 0.156526998f;
static constexpr float kCameraRoll = 0.0f;
static constexpr float kCameraDistance = 0.5f;
static constexpr float kCameraFieldOfView = 0.34906587f; // 20 degrees

// The groups of 0x14042CE60: parts of the meshes and lights.
static constexpr uint32_t kFlowerParts = 1;
static constexpr uint32_t kWeaponParts = 2;
static constexpr uint8_t kFlowerLights = 6;
static constexpr uint8_t kWeaponLights = 7;

// 0x14042CE60 asks for the numbers 14901 and 14902 (read). That they are these two effects is inferred from their names.
static constexpr const char* kEffectPack = "TITLE";
static constexpr const char* kFlowerEffect = "efG_title_flower01";
static constexpr const char* kWeaponEffect = "efG_title_sword01";

static constexpr float kEffectYaw = std::numbers::pi_v<float>; // the effects stand at the origin, turned by 180 degrees: 0x140BAB270

void TitleCamera::Calculate(bool, float)
{
    m_FieldOfView = kCameraFieldOfView;
    m_Matrix = MakeOrbit(kCameraPoint, kCameraYaw, kCameraPitch, kCameraRoll, kCameraDistance);
}

CTitleTask& CTitleTask::GetInstance(void)
{
    static CTitleTask s_Instance;

    return s_Instance;
}

void CTitleTask::OnStart(int32_t)
{
    m_bMenuReady = false;
    SnowEffectMan::GetInstance().Load(kEffectPack);
    CameraManager::GetInstance().Add(m_Camera);
    CameraManager::GetInstance().SetActive(m_Camera);
}

void CTitleTask::OnEnd(int32_t)
{
    SnowEffectMan::GetInstance().Clear();
    m_Effect = {};
    CLightMan::GetInstance().Clear();
    CameraManager::GetInstance().Remove(m_Camera);
    TitleBG::GetInstance().Release();
}

void CTitleTask::ShowScene(uint32_t PartGroup, uint32_t HiddenPartGroup, uint8_t LightGroup, uint8_t HiddenLightGroup)
{
    BgManager& Background = BgManager::GetInstance();
    CLightMan& Lights = CLightMan::GetInstance();

    TitleBG::GetInstance().Show();
    Background.SetPartGroupShown(PartGroup, true);
    Background.SetPartGroupShown(HiddenPartGroup, false);
    Lights.SetGroupOn(LightGroup, true);
    Lights.SetGroupOn(HiddenLightGroup, false);
}

void CTitleTask::Update(float DeltaSeconds)
{
    // Retail does not ask whether the level is ready: the title's sequence starts this task only then (0x14070AE10).
    if (m_bMenuReady && TitleBG::GetInstance().GetState() == TitleBG::State::Ready)
    {
        if ((m_Endings & kEndingE) != 0)
        {
            ShowScene(kWeaponParts, kFlowerParts, kWeaponLights, kFlowerLights);
        }
        else if ((m_Endings & kEndingD) != 0)
        {
            ShowScene(kFlowerParts, kWeaponParts, kFlowerLights, kWeaponLights);
        }
    }

    if (TitleBG::GetInstance().IsShown())
    {
        SnowEffectMan& Effects = SnowEffectMan::GetInstance();

        if (!Effects.IsPlaying(m_Effect))
        {
            const char* const Name = (m_Endings & kEndingE) != 0 ? kWeaponEffect : kFlowerEffect;
            m_Effect = Effects.Create(Name, tp::K_MATH::MakeRotationY(kEffectYaw));
        }

        Effects.Update(DeltaSeconds);
    }

    CameraManager::GetInstance().Update(DeltaSeconds);
}
