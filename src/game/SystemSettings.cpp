#include "game/SystemSettings.h"

#include <algorithm>
#include <iterator>
#include <utility>

#include "game/ButtonSigns.h"
#include "game/CSnowCamera.h"
#include "game/GameDifficult.h"
#include "game/InputManager.h"
#include "game/OptionSettings.h"
#include "game/PlayableManager.h"
#include "game/ScriptSounds.h"
#include "game/TaskSound.h"
#include "libtp/hid/Keyboard.h"
#include "libtp/rs/System.h"

SystemSettings& SystemSettings::GetInstance(void)
{
    static SystemSettings s_Instance;

    return s_Instance;
}

void SystemSettings::Apply(const SystemSaveData& Settings)
{
    const bool HasHud = Settings.m_HidesHud == 0;
    m_bHasSubtitles = Settings.m_HasSubtitles != 0;
    m_bHasBlood = Settings.m_HasBlood != 0;
    m_bPlaysWithoutFocus = Settings.m_PlaysWithoutFocus != 0;
    m_bSoundsWithoutFocus = Settings.m_SoundsWithoutFocus != 0;
    m_bShowsPlayerGauges = HasHud && Settings.m_ShowsPlayerGauges != 0;
    m_bShowsBossGauge = HasHud && Settings.m_ShowsBossGauge != 0;
    m_bShowsSmallMap = HasHud && Settings.m_ShowsSmallMap != 0;

    // 0x140052E98 (read); that the number there is the save's is inferred.
    TaskSound::GetInstance().SetVoiceLanguage(Settings.m_VoiceLanguage != 0 ? "english(us)" : "japanese(jp)");
    ScriptSounds::GetInstance().SetOtherMusic(Settings.m_HasTitleMusic != 0);
    snow::PlayableManager::GetInstance().SetDashesByItself(Settings.m_DashesByItself != 0);
    snow::PlayableManager::GetInstance().SetStrikesAll(Settings.m_StrikesAll == OptionValue_StrikesAll);

    ApplyVolumes(Settings);
    ApplyInput(Settings);
    ApplyCamera(Settings);
    ApplyPicture(Settings);
}

void SystemSettings::FollowWindow(bool IsActive)
{
    const bool IsSilent = !IsActive && !m_bSoundsWithoutFocus;

    if (std::exchange(m_bIsSilent, IsSilent) != IsSilent)
    {
        TaskSound::GetInstance().SetAllMuted(IsSilent);
    }
}

/** @brief 0x1403B3E30 (read). */
void SystemSettings::ApplyVolumes(const SystemSaveData& Settings)
{
    static constexpr float kFullVolume = 10.0f;

    TaskSound::GetInstance().SetVolumes(
        static_cast<float>(Settings.m_MusicVolume) / kFullVolume, static_cast<float>(Settings.m_EffectVolume) / kFullVolume,
        static_cast<float>(Settings.m_SystemVolume) / kFullVolume, static_cast<float>(Settings.m_VoiceVolume) / kFullVolume);
}

void SystemSettings::ApplyTextLanguage(const SystemSaveData& Settings)
{
    if (m_LanguageListener)
    {
        m_LanguageListener(static_cast<TextLanguage>(Settings.m_TextLanguage));
    }
}

void SystemSettings::ApplyDifficulty(const SystemSaveData& Settings)
{
    using snow::GameDifficult;

    if (Settings.m_Difficulty < snow::DifficultParamPackage::kLevels)
    {
        GameDifficult::GetInstance().SetLevel(static_cast<GameDifficult::Level>(Settings.m_Difficulty));
    }
}

void SystemSettings::ApplyInput(const SystemSaveData& Settings)
{
    const uint8_t(&Keys)[4] = Settings.m_WalkKeys;
    InputManager::GetInstance().SetDecidesWithA(Settings.m_DecidesWithA != 0);

    ButtonSigns::Settings Signs;
    std::copy(std::begin(Settings.m_ActionButtons), std::end(Settings.m_ActionButtons), Signs.m_PadButtons.begin());
    std::copy(std::begin(Settings.m_ActionKeys), std::end(Settings.m_ActionKeys), Signs.m_Keys.begin());
    const auto Others = std::copy(std::begin(Settings.m_WalkKeys), std::end(Settings.m_WalkKeys), Signs.m_OtherKeys.begin());
    std::copy(std::begin(Settings.m_OtherKeys), std::end(Settings.m_OtherKeys), Others);
    ButtonSigns::GetInstance().SetSettings(Signs);

    // A number that is no key would be damage the checksum did not find; 0xFF stands for the usual one.
    if (std::all_of(std::begin(Keys), std::end(Keys), [](uint8_t Key) { return Key <= tp::hid::kLastKeyCode; }))
    {
        InputManager::GetInstance().SetWalkKeys({ static_cast<tp::hid::KeyCode>(Keys[0]), static_cast<tp::hid::KeyCode>(Keys[1]),
                                                  static_cast<tp::hid::KeyCode>(Keys[2]), static_cast<tp::hid::KeyCode>(Keys[3]) });
    }

    // Which of the action keys they are: 0x1403D1E10 (read).
    static constexpr size_t kMenuKey = 8;
    static constexpr size_t kMapKey = 9;

    if (Settings.m_ActionKeys[kMenuKey] <= tp::hid::kLastKeyCode && Settings.m_ActionKeys[kMapKey] <= tp::hid::kLastKeyCode)
    {
        InputManager::GetInstance().SetMenuKeys({ static_cast<tp::hid::KeyCode>(Settings.m_ActionKeys[kMenuKey]),
                                                  static_cast<tp::hid::KeyCode>(Settings.m_ActionKeys[kMapKey]) });
    }
}

/** @brief Which place is for what is inferred from the names in the menu; the other bars belong to fights, which the camera cannot yet. */
void SystemSettings::ApplyCamera(const SystemSaveData& Settings)
{
    CameraSettings New;
    New.m_bInvertsYaw = Settings.m_InvertsCameraYaw != 0;
    New.m_bInvertsPitch = Settings.m_InvertsCameraPitch != 0;
    New.m_Distance = Settings.m_CameraDistance;
    New.m_YawSpeed = Settings.m_CameraYawSpeed;
    New.m_PitchSpeed = Settings.m_CameraPitchSpeed;
    New.m_FollowRate = Settings.m_CameraFollowRate;
    New.m_HeightRate = Settings.m_CameraHeightRate;
    New.m_YawRate = Settings.m_CameraYawRate;
    New.m_PitchRate = Settings.m_CameraPitchRate;
    New.m_SwingSpeed = Settings.m_CameraSwingSpeed;
    New.m_SwingDelay = Settings.m_CameraSwingDelay;
    New.m_bTurningPulls = Settings.m_CameraTurningPulls != 0;
    CSnowCamera::GetInstance().SetSettings(New);
    CameraManager::GetInstance().GetShakes().SetEnabled(Settings.m_CameraShakes != 0);
}

/** @brief Whether the scene may be drawn smaller when the GPU does not keep up. A part of 0x1403B3E30 (read). */
void SystemSettings::ApplyPicture(const SystemSaveData& Settings)
{
    static constexpr float kLeastScale = 0.75f;
    static constexpr float kTargetFps = 60.0f;

    tp::rs::System::SetDynamicResolution(
        tp::rs::DynamicResolutionSettings::Make(Settings.m_HasDynamicResolution != 0, kLeastScale, 1.0f, kTargetFps));
}
