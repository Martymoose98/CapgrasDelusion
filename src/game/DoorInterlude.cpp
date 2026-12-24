#include "game/DoorInterlude.h"

#include <array>
#include <string>
#include <utility>

#include "capgras/Log.h"
#include "game/ActorMan.h"
#include "game/AssetManager.h"
#include "game/CActorModelBase.h"
#include "game/CAudioMan.h"
#include "game/CPathCamera.h"
#include "game/CSnowCamera.h"
#include "game/CScriptMan.h"
#include "game/ScreenFade.h"
#include "game/ScriptScenes.h"

using Colour = ScreenFade::Colour;

/** @brief The door's model and what is heard of it. 0x140AE0DE0 and 0x140AE0E40 (read). */
struct InterludeDoor
{
    const char* m_pModel;
    uint32_t m_Sound;
};

static constexpr int32_t kWaysOfADoor = 2;
static constexpr std::array<InterludeDoor, 3> kDoors = { {
    { "snow/obj/door001-southmansion-11-c", 88102 },
    { "snow/obj/door002-southmansion-11-c", 88102 },
    { "snow/obj/door003-southmansion-11-c", 88100 },
} };

DoorInterlude& DoorInterlude::GetInstance(void)
{
    static DoorInterlude s_Instance;

    return s_Instance;
}

bool DoorInterlude::Start(int32_t Kind)
{
    Clear();

    if (Kind < 0 || Kind >= static_cast<int32_t>(kDoors.size()) * kWaysOfADoor)
    {
        return false;
    }

    m_Kind = Kind;
    m_Model = AssetManager::GetInstance().Load(AssetManager::Owner::Script, kDoors[static_cast<size_t>(Kind / kWaysOfADoor)].m_pModel);
    m_Step = Step::Loads;

    return true;
}

void DoorInterlude::Open(void)
{
    // Far away from everything. 0x140AE0EA0 (read).
    static constexpr tp::K_MATH::CVector kPlace = { 1000.0f, 3000.0f, 1000.0f };
    static constexpr float kShowSeconds = 0.5f;
    static constexpr uint32_t kPause = CScriptMan::Pause_Actors | CScriptMan::Pause_Fight | 0x40; // 0x43

    tp::K_MATH::CMatrix Place;
    Place.SetColumn(tp::K_MATH::kTranslationColumn, kPlace);

    auto* const pDoor = dynamic_cast<CActorModelBase*>(ActorMan::GetInstance().Create(ActorMan::ClassNumber::Event, Place));
    CPathCamera& Camera = CPathCamera::GetInstance();

    if (pDoor == nullptr || !pDoor->SetModel(m_Model) || !Camera.SetPath(ScriptScenes::GetInstance().FindSharedCamera(m_Kind)))
    {
        capgras::Log("the door %s cannot be shown", kDoors[static_cast<size_t>(m_Kind / kWaysOfADoor)].m_pModel);

        if (pDoor != nullptr)
        {
            ActorMan::GetInstance().Remove(*pDoor);
        }

        m_Step = Step::Off;

        return;
    }

    pDoor->PlaceAt(Place, false);
    pDoor->Play(0, { .m_Motion = 0 });
    m_Door = pDoor->GetHandle();

    CameraManager& Cameras = CameraManager::GetInstance();
    m_pCameraBefore = Cameras.GetActive();
    Camera.SetPlace(Place);
    Camera.StartAlone(1.0f, nullptr);
    Camera.Calculate(true, 0.0f);
    Cameras.Add(Camera);
    Cameras.SetActive(Camera, 0.0f, CameraBlend::FromPicture);

    CScriptMan::GetInstance().SetPause(kPause);
    ScreenFade::GetInstance().ShowPicture(Colour::Black, kShowSeconds);
    CAudioMan::GetInstance().PlaySe(kDoors[static_cast<size_t>(m_Kind / kWaysOfADoor)].m_Sound, nullptr);
    m_Step = Step::Opens;
}

void DoorInterlude::Update(float Seconds, bool IsSkipped)
{
    static constexpr float kDarkFrame = 310.0f; // 0x140AE0E54: the door is open, and it is dark behind it

    if (m_Step == Step::Loads && m_Model && m_Model->IsReady())
    {
        Open();

        return;
    }

    if (m_Step != Step::Opens)
    {
        return;
    }

    if (IsSkipped || CPathCamera::GetInstance().HasEnded())
    {
        End();

        return;
    }

    // Everybody else stands still.
    auto* const pDoor = dynamic_cast<CActorModelBase*>(CActor::Find(m_Door));

    if (pDoor == nullptr)
    {
        return;
    }

    pDoor->UpdateModel(Seconds);

    const tp::mot::MotionChannel* const pChannel = pDoor->GetMotion().GetChannel(0);
    const tp::mot::MotionPlayer* const pMotion = pChannel != nullptr ? pChannel->GetCurrent() : nullptr;
    const float Before = std::exchange(m_Frame, pMotion != nullptr ? pMotion->GetFrame() : m_Frame);

    if (Before < kDarkFrame && m_Frame >= kDarkFrame)
    {
        ScreenFade::GetInstance().HidePicture(Colour::Black, 0.0f);
    }
}

void DoorInterlude::End(void)
{
    // As in retail the picture is there again at once: what comes next is up to the script.
    ScreenFade::GetInstance().ShowPicture(Colour::Black, 0.0f);

    if (m_pCameraBefore != nullptr)
    {
        CameraManager::GetInstance().SetActive(*m_pCameraBefore, 0.0f, CameraBlend::ByTarget);
    }

    CScriptMan::GetInstance().SetPause(0);
    Clear();
}

void DoorInterlude::Clear(void) noexcept
{
    if (CActor* const pDoor = CActor::Find(m_Door))
    {
        ActorMan::GetInstance().Remove(*pDoor);
    }

    m_Door = {};
    m_Model = {};
    m_pCameraBefore = nullptr;
    m_Frame = 0.0f;
    m_Step = Step::Off;
}
