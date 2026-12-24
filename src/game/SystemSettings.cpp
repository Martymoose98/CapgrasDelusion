#include "game/SystemSettings.h"

#include <algorithm>
#include <iterator>
#include <utility>

#include "game/ButtonSigns.h"
#include "game/CScriptMan.h"
#include "game/CSnowCamera.h"
#include "game/GameDifficult.h"
#include "game/InputManager.h"
#include "game/OptionSettings.h"
#include "game/PadShakes.h"
#include "game/PlayableManager.h"
#include "game/ScriptSounds.h"
#include "game/TaskSound.h"
#include "libtp/fwk/Win32Application.h"
#include "libtp/gx/GxCentral.h"
#include "libtp/gx/GxRenderSystem.h"
#include "libtp/hid/Keyboard.h"
#include "libtp/rs/PassShadow.h"
#include "libtp/rs/System.h"

SystemSettings& SystemSettings::GetInstance(void)
{
    static SystemSettings s_Instance;

    return s_Instance;
}

void SystemSettings::Apply(const SystemSaveData& Settings)
{
    const bool HasHud = Settings.m_HidesHud == 0;
    m_bShowsHud = HasHud;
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
    snow::PadShakes::GetInstance().SetEnabled(Settings.m_Vibrates != 0);
    snow::PlayableManager::GetInstance().SetStrikesAll(Settings.m_StrikesAll == OptionValue_StrikesAll);

    // They count from the next map on, where the characters come from their files.
    CScriptMan::Settings ForScripts = CScriptMan::GetInstance().GetSettings();
    std::copy(std::begin(Settings.m_Clothes), std::end(Settings.m_Clothes), ForScripts.m_Clothes.begin());
    CScriptMan::GetInstance().SetSettings(ForScripts);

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

void SystemSettings::FillButtons(SystemSaveData& Settings)
{
    const auto Fill = [](uint8_t* pPlace, const auto& Usual, size_t First, size_t Count)
    {
        // Retail has a value for all of them: one that nobody has touched is as it came from the file.
        if (std::all_of(pPlace, pPlace + Count, [](uint8_t Number) { return Number == InputBindings::kNothing; }))
        {
            std::copy_n(Usual.begin() + static_cast<ptrdiff_t>(First), Count, pPlace);
        }
    };

    const ButtonSigns::Settings& Usual = ButtonSigns::GetInstance().GetUsualSettings();
    Fill(Settings.m_ActionButtons, Usual.m_PadButtons, 0, std::size(Settings.m_ActionButtons));
    Fill(Settings.m_ActionKeys, Usual.m_Keys, 0, std::size(Settings.m_ActionKeys));
    Fill(Settings.m_WalkKeys, Usual.m_OtherKeys, 0, std::size(Settings.m_WalkKeys));
    Fill(Settings.m_OtherKeys, Usual.m_OtherKeys, std::size(Settings.m_WalkKeys), std::size(Settings.m_OtherKeys));
}

/** @brief The buttons are those of the way to hold the pad; the player's own only count with that one. 0x140076FD0 (read). */
void SystemSettings::ApplyInput(const SystemSaveData& Settings)
{
    InputManager::GetInstance().SetDecidesWithA(Settings.m_DecidesWithA != 0);
    InputManager::GetInstance().SetExchangesSticks(Settings.m_ExchangesSticks != 0);

    ButtonSigns::Settings Signs;
    std::copy(std::begin(Settings.m_ActionButtons), std::end(Settings.m_ActionButtons), Signs.m_PadButtons.begin());

    if (Settings.m_PadLayout < ButtonSigns::kLayoutCount)
    {
        Signs.m_PadButtons = ButtonSigns::GetInstance().GetLayout(Settings.m_PadLayout);
    }

    std::copy(std::begin(Settings.m_ActionKeys), std::end(Settings.m_ActionKeys), Signs.m_Keys.begin());
    const auto Others = std::copy(std::begin(Settings.m_WalkKeys), std::end(Settings.m_WalkKeys), Signs.m_OtherKeys.begin());
    std::copy(std::begin(Settings.m_OtherKeys), std::end(Settings.m_OtherKeys), Others);
    ButtonSigns::GetInstance().SetSettings(Signs);

    // Until the file with the usual ones is there, a new player's settings have only 0xFF; then it is as if nobody had changed any.
    const ButtonSigns::Settings& Now = ButtonSigns::GetInstance().GetSettings();
    const auto IsUnknown = [](uint8_t Number) { return Number == InputBindings::kNothing; };
    const bool HasButtons = !std::ranges::all_of(Now.m_PadButtons, IsUnknown) && !std::ranges::all_of(Now.m_Keys, IsUnknown) &&
                            !std::ranges::all_of(Now.m_OtherKeys, IsUnknown);

    InputBindings Bindings = HasButtons ? InputBindings(Now.m_PadButtons, Now.m_Keys, Now.m_OtherKeys) : InputBindings();
    Bindings.SetSwitch(Settings.m_PadLayout < ButtonSigns::kLayoutCount ? uint8_t{ 0 } : Settings.m_SwitchButton, Settings.m_SwitchKey);
    InputManager::GetInstance().SetBindings(Bindings);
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

/**
 * @brief What the picture has, how fine it is, and whether the scene may be drawn smaller when the GPU does not keep up. The last part of
 * 0x1403B3E30 and 0x140494D20 (read). That the switch for smooth edges is for both passes is inferred.
 *
 * DELIBERATE DEVIATION: a smaller scene needs the first of those passes to become as large as the picture again, so without smooth edges it
 * is always drawn whole.
 */
void SystemSettings::ApplyPicture(const SystemSaveData& Settings)
{
    static constexpr float kLeastScale = 0.75f;
    static constexpr float kTargetFps = 60.0f;
    static constexpr uint32_t kAnisotropies[] = { 16, 8, 4, 2, 2 };
    static constexpr uint32_t kShadowSizes[] = { 4096, 2048, 1024 };
    static constexpr float kDetails[] = { 1.0f, 0.8f, 0.5f }; // 0x140B89CB8; the last setting has everything at its finest

    m_Picture.m_bHasAntiAliasing = Settings.m_HasAntiAliasing != 0;
    m_Picture.m_bHasAmbientOcclusion = Settings.m_HasAmbientOcclusion != 0;
    m_Picture.m_bHasReflections = Settings.m_HasReflections != 0;

    if (!m_bKeepsDetail)
    {
        const bool HasLevels = Settings.m_Detail < std::size(kDetails);
        m_Picture.m_Detail = tp::gx::LodOption{ HasLevels, HasLevels ? kDetails[Settings.m_Detail] : 1.0f };
    }

    if (Settings.m_TextureFilter < std::size(kAnisotropies))
    {
        tp::gx::GxCentral::GetInstance().SetAnisotropy(kAnisotropies[Settings.m_TextureFilter]);
    }

    if (Settings.m_ShadowQuality < std::size(kShadowSizes))
    {
        tp::rs::PassShadow::SetMapSize(kShadowSizes[Settings.m_ShadowQuality]);
    }

    const bool IsDynamic = Settings.m_HasDynamicResolution != 0 && m_Picture.m_bHasAntiAliasing;
    tp::rs::System::SetDynamicResolution(tp::rs::DynamicResolutionSettings::Make(IsDynamic, kLeastScale, 1.0f, kTargetFps));
    ApplyBrightness(Settings.m_Brightness);
}

/** @brief 0x140BE4308 has the eleven values, from 1.5 down to 0.5. */
float SystemSettings::GetGamma(int32_t Brightness) noexcept
{
    static constexpr float kDarkest = 1.5f;
    static constexpr float kSteps = 10.0f;

    return kDarkest - static_cast<float>(std::clamp(Brightness, 0, static_cast<int32_t>(kSteps))) / kSteps;
}

void SystemSettings::ApplyBrightness(int32_t Value) noexcept
{
    m_Picture.m_Gamma = GetGamma(Value);
}

/** @brief The monitor's area, and its device. */
static bool FindMonitor(MONITORINFOEXW& Monitor) noexcept
{
    const tp::fwk::Win32::Application* const pProgram = tp::fwk::Win32::Application::GetRunning();
    Monitor = {};
    Monitor.cbSize = sizeof(Monitor);

    return pProgram != nullptr && GetMonitorInfoW(MonitorFromWindow(pProgram->GetWindow(), MONITOR_DEFAULTTONEAREST), &Monitor);
}

/**
 * @brief DELIBERATE DEVIATION: retail lists every mode of the monitor from 1280 x 720 on. Here only those that are as wide as the picture,
 * which has no black edges yet, and that fit on the monitor as it is now.
 */
std::vector<OptionWindowSize> SystemSettings::FindWindowSizes(void)
{
    static constexpr uint32_t kLeastWidth = 1280;
    static constexpr uint32_t kLeastHeight = 720;
    static constexpr uint32_t kAspectWidth = 16;
    static constexpr uint32_t kAspectHeight = 9;

    std::vector<OptionWindowSize> Sizes;
    MONITORINFOEXW Monitor;

    if (!FindMonitor(Monitor))
    {
        return Sizes;
    }

    const auto Width = static_cast<uint32_t>(Monitor.rcMonitor.right - Monitor.rcMonitor.left);
    const auto Height = static_cast<uint32_t>(Monitor.rcMonitor.bottom - Monitor.rcMonitor.top);
    DEVMODEW Mode = {};
    Mode.dmSize = sizeof(Mode);

    for (DWORD Index = 0; EnumDisplaySettingsW(Monitor.szDevice, Index, &Mode); ++Index)
    {
        const OptionWindowSize Size = { Mode.dmPelsWidth, Mode.dmPelsHeight };
        const bool IsWide = Size.m_Width * kAspectHeight == Size.m_Height * kAspectWidth;
        const bool Fits = Size.m_Width >= kLeastWidth && Size.m_Height >= kLeastHeight && Size.m_Width <= Width && Size.m_Height <= Height;

        if (IsWide && Fits && std::ranges::find(Sizes, Size) == Sizes.end())
        {
            Sizes.push_back(Size);
        }
    }

    std::ranges::sort(Sizes, {}, &OptionWindowSize::m_Width);

    return Sizes;
}

/** @brief 0x140494D20 (read): both the window and the picture are asked for another size, and each gets it when it is its turn. */
void SystemSettings::ApplyWindow(const SystemSaveData& Settings)
{
    using tp::fwk::Win32::WindowRequest;

    static constexpr WindowRequest::Kind kKinds[] = { WindowRequest::Kind::WholeScreen, WindowRequest::Kind::Frameless,
                                                      WindowRequest::Kind::Framed };

    const std::vector<OptionWindowSize> Sizes = FindWindowSizes();
    tp::fwk::Win32::Application* const pProgram = tp::fwk::Win32::Application::GetRunning();

    if (pProgram == nullptr || Sizes.empty() || Settings.m_WindowMode >= std::size(kKinds))
    {
        return;
    }

    // The largest that is not larger than what was chosen, perhaps on another monitor.
    const auto Behind = std::ranges::upper_bound(Sizes, Settings.m_WindowWidth, {}, &OptionWindowSize::m_Width);
    const OptionWindowSize Size = Behind != Sizes.begin() ? *std::prev(Behind) : Sizes.front();

    WindowRequest Request;
    Request.m_Kind = kKinds[Settings.m_WindowMode];
    Request.m_Width = static_cast<int32_t>(Size.m_Width);
    Request.m_Height = static_cast<int32_t>(Size.m_Height);
    pProgram->RequestWindow(Request);
    tp::gx::GxRenderSystem::GetInstance().RequestSize(Size.m_Width, Size.m_Height);
}
