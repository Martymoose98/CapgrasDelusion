/**
 * @brief capgras: the reconstruction of the game's own program. It starts and boots as retail does (WinMain, 0x1400B1310, read), comes to
 * the title screen and from there into the game. On request it shows textures or loads maps instead.
 */
#include <algorithm>
#include <array>
#include <cfloat>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <Windows.h>
#include <timeapi.h>

#include "Capture.h"
#include "GpuTimes.h"
#include "LevelViewTask.h"
#include "MapLoadTask.h"
#include "Options.h"
#include "TextureViewTask.h"
#include "capgras/Log.h"
#include "game/ButtonSigns.h"
#include "game/CEventMan.h"
#include "game/CScriptMan.h"
#include "game/CTitleTask.h"
#include "game/GameApplication.h"
#include "game/GameDifficult.h"
#include "game/GameMenus.h"
#include "game/GameOverScreen.h"
#include "game/GameSaveDataManager.h"
#include "game/InputManager.h"
#include "game/LargeMapScreen.h"
#include "game/LoadingScreen.h"
#include "game/MapInfoWindow.h"
#include "game/NameInputScreen.h"
#include "game/SaveMenuScreen.h"
#include "game/ScriptSounds.h"
#include "game/ShopScreen.h"
#include "game/SystemHomeScreen.h"
#include "game/SystemShortScreen.h"
#include "game/TaskSound.h"
#include "game/TextInput.h"
#include "game/TitleScreen.h"
#include "game/UIManager.h"
#include "libtp/fwk/GameLoopTaskManager.h"
#include "libtp/fwk/ResourceManager.h"
#include "libtp/gx/GxRenderSystem.h"
#include "libtp/rs/System.h"

static constexpr int32_t kExitFailure = 1;
static constexpr int32_t kExitUsage = 2;
static constexpr UINT kTimerPeriodMs = 1;
static constexpr uint32_t kIconNumber = 101;          // retail's; there only when the build was given the game's program
static constexpr int32_t kViewPriority = 122;       // that of TaskAppRender, whose place it takes
static constexpr int32_t kLoadingPriority = 101;    // behind everything else that draws, so that it lies over it
static constexpr uint64_t kKeyFrames = 8;           // how long a scripted key is held
static constexpr uint64_t kSteadyFrames = 3;        // a menu listens for a frame before it begins to open
static constexpr const char* kDlcFolder = "dlc/dlc01/";

/** @brief Retail's own size, 1920 x 1080, or the largest one below it that leaves the window's frame on the screen. Ours. */
static void ChooseWindowSize(tp::fwk::Win32::LaunchParams& Params)
{
    static constexpr SIZE kSmallerSizes[] = { { 1600, 900 }, { 1280, 720 } };

    RECT WorkArea = {};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &WorkArea, 0);

    const auto Fits = [&WorkArea](int32_t Width, int32_t Height)
    { return Width < WorkArea.right - WorkArea.left && Height + GetSystemMetrics(SM_CYCAPTION) < WorkArea.bottom - WorkArea.top; };

    for (const SIZE& Size : kSmallerSizes)
    {
        if (!Fits(Params.m_WindowWidth, Params.m_WindowHeight))
        {
            Params.m_WindowWidth = Size.cx;
            Params.m_WindowHeight = Size.cy;
        }
    }
}

/** @brief Where the game is saved, and the save file: the one that the command line asks for, or the last one. A file that cannot be used counts as none, as for a new player. */
static void LoadSave(const Options& Chosen, GameSaveDataManager& Saves)
{
    if (Chosen.m_bShowsTextures)
    {
        return;
    }

    if (!Chosen.m_SaveFolder.empty() || Chosen.m_bUsesSave)
    {
        Saves.SetFolder(Chosen.m_SaveFolder.empty() ? GameSaveDataManager::GetDefaultFolder() : std::filesystem::path(Chosen.m_SaveFolder));
    }

    if (!Chosen.m_bUsesSave)
    {
        return;
    }

    std::error_code Error;
    std::filesystem::path File = Chosen.m_SavePath;

    // The one that this program has written; before the first, the one of the game itself.
    if (File.empty())
    {
        const std::filesystem::path Own = Saves.GetFilePath();
        File = std::filesystem::is_regular_file(Own, Error) ? Own : GameSaveDataManager::FindPlayersFile();
    }

    // Never the path: it has the player's name and number in it.
    switch (Saves.Load(File))
    {
    case GameSaveDataManager::LoadResult::Loaded:
        capgras::Log("the save file has been read");
        break;
    case GameSaveDataManager::LoadResult::NoFile:
        capgras::Log("there is no save file: the title is a new player's");
        break;
    case GameSaveDataManager::LoadResult::Damaged:
        capgras::Log("the save file cannot be used and is left alone: the title is a new player's");
        break;
    }
}

/** @brief The command line's, else the save's, else the Windows user's. */
static TextLanguage ChooseLanguage(const Options& Chosen, const GameSaveDataManager& Saves)
{
    const SystemSaveData* System = Saves.GetSystemData();

    if (Chosen.m_Language.has_value())
    {
        return *Chosen.m_Language;
    }

    if (System != nullptr && System->m_TextLanguage >= static_cast<uint32_t>(TextLanguage::Japanese) &&
        System->m_TextLanguage <= static_cast<uint32_t>(TextLanguage::Korean))
    {
        return static_cast<TextLanguage>(System->m_TextLanguage);
    }

    return GetUserTextLanguage();
}

/** @brief The save's settings of the pad and the keyboard; without a save the input keeps those of a new one. */
static void ApplyInputSettings(const GameSaveDataManager& Saves)
{
    const SystemSaveData* System = Saves.GetSystemData();

    if (System == nullptr)
    {
        return;
    }

    const uint8_t(&Keys)[4] = System->m_WalkKeys;
    InputManager::GetInstance().SetDecidesWithA(System->m_DecidesWithA != 0);

    ButtonSigns::Settings Signs;
    std::copy(std::begin(System->m_ActionButtons), std::end(System->m_ActionButtons), Signs.m_PadButtons.begin());
    std::copy(std::begin(System->m_ActionKeys), std::end(System->m_ActionKeys), Signs.m_Keys.begin());
    const auto Others = std::copy(std::begin(System->m_WalkKeys), std::end(System->m_WalkKeys), Signs.m_OtherKeys.begin());
    std::copy(std::begin(System->m_OtherKeys), std::end(System->m_OtherKeys), Others);
    ButtonSigns::GetInstance().SetSettings(Signs);

    // A number that is no key would be damage the checksum did not find.
    if (std::all_of(std::begin(Keys), std::end(Keys), [](uint8_t Key) { return Key <= tp::hid::kLastKeyCode; }))
    {
        InputManager::GetInstance().SetWalkKeys({ static_cast<tp::hid::KeyCode>(Keys[0]), static_cast<tp::hid::KeyCode>(Keys[1]),
                                                  static_cast<tp::hid::KeyCode>(Keys[2]), static_cast<tp::hid::KeyCode>(Keys[3]) });
    }

    // Which of the action keys they are: 0x1403D1E10 (read).
    static constexpr size_t kMenuKey = 8;
    static constexpr size_t kMapKey = 9;

    if (System->m_ActionKeys[kMenuKey] <= tp::hid::kLastKeyCode && System->m_ActionKeys[kMapKey] <= tp::hid::kLastKeyCode)
    {
        InputManager::GetInstance().SetMenuKeys({ static_cast<tp::hid::KeyCode>(System->m_ActionKeys[kMenuKey]),
                                                  static_cast<tp::hid::KeyCode>(System->m_ActionKeys[kMapKey]) });
    }
}

/** @brief The save's four volumes, 0 to 10 each; without a save all are as loud as they can be. 0x1403B3E30 (read). */
static void ApplySoundSettings(const GameSaveDataManager& Saves)
{
    static constexpr float kFullVolume = 10.0f;

    if (const SystemSaveData* System = Saves.GetSystemData())
    {
        // 0x140052E98 (read); that the number there is the save's is inferred.
        TaskSound::GetInstance().SetVoiceLanguage(System->m_VoiceLanguage != 0 ? "english(us)" : "japanese(jp)");
        TaskSound::GetInstance().SetVolumes(static_cast<float>(System->m_MusicVolume) / kFullVolume,
                                            static_cast<float>(System->m_EffectVolume) / kFullVolume,
                                            static_cast<float>(System->m_SystemVolume) / kFullVolume,
                                            static_cast<float>(System->m_VoiceVolume) / kFullVolume);
    }
}

/** @brief Whether the scene may be drawn smaller when the GPU does not keep up. A part of 0x1403B3E30 (read); without a save it may not. */
static void ApplyPictureSettings(const Options& Chosen, const GameSaveDataManager& Saves)
{
    static constexpr float kLeastScale = 0.75f;
    static constexpr float kTargetFps = 60.0f;

    const SystemSaveData* System = Saves.GetSystemData();
    const bool IsEnabled = System != nullptr && System->m_HasDynamicResolution != 0;
    tp::rs::System::SetDynamicResolution(tp::rs::DynamicResolutionSettings::Make(IsEnabled, kLeastScale, 1.0f, kTargetFps));
    tp::rs::System::ForceResolution(Chosen.m_ResolutionScale);
}

/** @brief What scripts ask about the player: the endings of all saves, the language, whose music it is to be. */
static void ApplyScriptSettings(const Options& Chosen, const GameSaveDataManager& Saves)
{
    const SystemSaveData* const pSystem = Saves.GetSystemData();
    CScriptMan::Settings New;
    New.m_Language = ChooseLanguage(Chosen, Saves);
    New.m_Endings = pSystem != nullptr ? pSystem->m_Endings : 0;

    if (pSystem != nullptr)
    {
        std::copy(std::begin(pSystem->m_Clothes), std::end(pSystem->m_Clothes), New.m_Clothes.begin());
    }

    CScriptMan::GetInstance().SetSettings(New);
    ScriptSounds::GetInstance().SetOtherMusic(pSystem != nullptr && pSystem->m_HasTitleMusic != 0);
}

/** @brief How hard the game is, for a map that is started without the title. */
static void ApplyDifficulty(const GameSaveDataManager& Saves)
{
    using snow::GameDifficult;

    const SystemSaveData* const pSystem = Saves.GetSystemData();

    if (pSystem != nullptr && pSystem->m_Difficulty < snow::DifficultParamPackage::kLevels)
    {
        GameDifficult::GetInstance().SetLevel(static_cast<GameDifficult::Level>(pSystem->m_Difficulty));
    }
}

/** @brief The save's, but for the ending that the command line asks for, with its music and its 3D scene. */
static TitleSaveInfo GetTitleInfo(const Options& Chosen, const GameSaveDataManager& Saves)
{
    TitleSaveInfo Info = Saves.GetTitleInfo();

    if (Chosen.m_Endings != 0)
    {
        Info.m_Endings = Chosen.m_Endings;
        Info.m_bShowsScene = (Chosen.m_Endings & (kEndingD | kEndingE)) != 0;
        Info.m_bHasMusic = true;
    }

    return Info;
}

/** @brief Where the way through the game begins. */
static CScriptMan::NextPart GetFirstPart(TitleMenuRootSequence::StartMode Mode) noexcept
{
    switch (Mode)
    {
    case TitleMenuRootSequence::StartMode::PressAnyButton:
        return CScriptMan::NextPart::Title;
    case TitleMenuRootSequence::StartMode::MainMenu:
        return CScriptMan::NextPart::TitleMenu;
    default:
        return CScriptMan::NextPart::TitleWithLogos;
    }
}

/**
 * @brief The game's application with the title and the maps, or with what is to be looked at, in the place of the scenes that follow the
 * boot. Ours.
 */
class CapgrasApplication final : public GameApplication
{
public:
    CapgrasApplication(const Options& Chosen, const GameSaveDataManager& Saves)
        : m_Options(Chosen), m_View(Chosen.m_PackName, Chosen.m_TextureName, *this), m_Maps(Chosen.m_MapNames),
          m_Level(Chosen.m_ViewedMap, Chosen.m_ViewPoint, Chosen.GetShownPicture(), Chosen.m_Ev, Chosen.m_Stage, Chosen.m_Model),
          m_Title(InputManager::GetInstance(), Chosen.m_StartMode, ChooseLanguage(Chosen, Saves), GetTitleInfo(Chosen, Saves)),
          m_GpuTimes(Chosen.m_GpuTimesPath, Chosen.m_FrameCount)
    {
        m_Level.SetDetail(Chosen.m_Detail);
        m_Level.SetLanguage(ChooseLanguage(Chosen, Saves));
        LoadingScreen::GetInstance().SetLanguage(ChooseLanguage(Chosen, Saves));
        m_Name.SetLanguage(ChooseLanguage(Chosen, Saves));
        m_SaveMenu.SetLanguage(ChooseLanguage(Chosen, Saves));
        m_GameOver.SetLanguage(ChooseLanguage(Chosen, Saves));
        m_Home.SetLanguage(ChooseLanguage(Chosen, Saves));
        m_Quick.SetLanguage(ChooseLanguage(Chosen, Saves));
        m_LargeMap.SetLanguage(ChooseLanguage(Chosen, Saves));
        m_Shop.SetLanguage(ChooseLanguage(Chosen, Saves));
        m_Name.SetTypedText({ Chosen.m_TypedText.begin(), Chosen.m_TypedText.end() });

        if (const SystemSaveData* const pSystem = Saves.GetSystemData())
        {
            m_Name.SetForbiddenName({ pSystem->m_ForbiddenName, strnlen(pSystem->m_ForbiddenName, sizeof(pSystem->m_ForbiddenName)) });
        }

        if (Chosen.m_Radio)
        {
            m_Level.SetRadio(*Chosen.m_Radio);
        }

        m_Level.SetInfo(Chosen.m_Info);
        m_Level.SetFlags(Chosen.m_Flags);
        m_Level.SetThings(Chosen.m_Things, Chosen.m_Money);
        m_Level.SetCaption(Chosen.m_Caption);

        if (Chosen.m_Talk)
        {
            m_Level.SetTalk(*Chosen.m_Talk, Chosen.m_TalkKind);
        }

        ApplyInputSettings(Saves);
        ApplySoundSettings(Saves);
        ApplyScriptSettings(Chosen, Saves);
        ApplyDifficulty(Saves);
        ApplyPictureSettings(Chosen, Saves);
        SetGameFolder(Chosen.m_GameFolder);
        SetDebugLayer(Chosen.m_bDebugLayer);
        SetSound(Chosen.m_bHasSound);

        GameMenus::GetInstance().SetOpensWithoutFocus(Chosen.m_bPausesWithoutFocus && Chosen.m_bTakeFocus && !Chosen.m_bIsHidden);

        if (!Chosen.m_bHasScenes)
        {
            CEventMan::GetInstance().SetOff();
        }

        SetFrameTimes(Chosen.m_FrameTimes);
        TaskSound::GetInstance().SetOutputFile(Chosen.m_SoundFile);
    }

    bool HasFailed(void) const noexcept
    {
        return m_bCaptureFailed || m_GpuTimes.HasFailed() || m_View.HasFailed() || m_Maps.HasFailed() || m_Level.HasFailed() ||
               m_Title.HasFailed();
    }

protected:
    bool OnInitialize(tp::fwk::Win32::LaunchParams& Params) override
    {
        if (!GameApplication::OnInitialize(Params))
        {
            return false;
        }

        ChooseWindowSize(Params);

        if (m_Options.m_bShowsTextures)
        {
            AddMessageHook(&m_View);
        }
        else
        {
            AddMessageHook(&InputManager::GetInstance());
            AddMessageHook(&TextInput::GetInstance());
        }

        return true;
    }

    bool OnWindowCreated(const tp::fwk::Win32::LaunchParams& Params) override
    {
        if (!GameApplication::OnWindowCreated(Params))
        {
            return false;
        }

        // Retail leaves this to tp::dlc::GameContentManager, once Steam says that the DLC is installed.
        const std::string DlcRoot = m_Options.m_GameFolder + kDlcFolder;
        std::string Error;

        if (!tp::fwk::ResourceManager::GetInstance().GetLoader().GetArchives().AddArchive(DlcRoot.c_str(), Error))
        {
            capgras::Log("no DLC: %s", Error.c_str());
        }

        return true;
    }

    void AddRenderTask(const tp::fnd::SharedHandle<tp::res::ResourcePack>& Resident) override
    {
        using tp::fwk::GameLoopTask;
        tp::fwk::GameLoopTaskManager& Tasks = tp::fwk::GameLoopTaskManager::GetInstance();

        if (!m_Options.m_MapNames.empty())
        {
            Tasks.Add(m_Maps, kViewPriority, true, GameLoopTask::Group::Game);
            return;
        }

        if (m_Options.m_bShowsTextures)
        {
            m_View.SetResidentPack(Resident); // only a task that runs gives its packs back before the resource manager ends
            Tasks.Add(m_View, kViewPriority, true, GameLoopTask::Group::Game);
            return;
        }

        Tasks.Add(m_Level, kViewPriority, true, GameLoopTask::Group::Game);
        Tasks.Add(LoadingScreen::GetInstance(), kLoadingPriority, true, GameLoopTask::Group::Game);

        // One can also save and die in a map that is only looked at, and open the player's own menu.
        UIManager::GetInstance().Register(UIManager::Menu::Saveload, m_SaveMenu);
        UIManager::GetInstance().Register(UIManager::Menu::GameOver, m_GameOver);
        UIManager::GetInstance().Register(UIManager::Menu::Home, m_Home);
        UIManager::GetInstance().Register(UIManager::Menu::Quick, m_Quick);
        UIManager::GetInstance().Register(UIManager::Menu::LargeMap, m_LargeMap);
        UIManager::GetInstance().Register(UIManager::Menu::Shop, m_Shop);

        if (IsPlayed())
        {
            m_Level.FollowGame();
            UIManager::GetInstance().Register(UIManager::Menu::Title, m_Title);
            UIManager::GetInstance().Register(UIManager::Menu::NameInput, m_Name);
            CScriptMan::GetInstance().StartGame(GetFirstPart(m_Options.m_StartMode));
        }
    }

    /** @brief Whether a key would count now: a menu may not be there yet, or not listen yet. */
    bool IsListening(void) const
    {
        if (!m_Title.IsClosed())
        {
            return m_Title.GetMenu() != nullptr && m_Title.GetMenu()->IsListening();
        }

        if (!m_SaveMenu.IsClosed())
        {
            return m_SaveMenu.IsListening();
        }

        if (!m_GameOver.IsClosed())
        {
            return m_GameOver.IsListening();
        }

        if (!m_Quick.IsClosed())
        {
            return m_Quick.IsListening();
        }

        if (!m_Shop.IsClosed())
        {
            return m_Shop.IsListening() || MapInfoWindow::GetInstance().IsOpen();
        }

        if (!m_LargeMap.IsClosed())
        {
            return m_LargeMap.IsListening();
        }

        if (!m_Home.IsClosed())
        {
            return m_Home.IsListening();
        }

        return m_Name.IsClosed() ? !IsPlayed() || CScriptMan::GetInstance().GetGame().IsRunning() : m_Name.IsListening();
    }

    /**
     * @brief The keys of the command line, if there are any: they count without the focus, so that tests need not take it. They come one
     * after the other, none before its frame, and wait for the title.
     */
    void UpdateInput(float DeltaSeconds) override
    {
        if (m_Options.m_Keys.empty())
        {
            GameApplication::UpdateInput(DeltaSeconds);
            return;
        }

        tp::hid::Keyboard::KeySet Keys;
        std::array<tp::hid::PadRawState, tp::hid::kPadCount> Pads;
        const KeyPress* const pNext = m_NextKey < m_Options.m_Keys.size() ? &m_Options.m_Keys[m_NextKey] : nullptr;

        m_ListeningFrames = IsListening() ? m_ListeningFrames + 1 : 0;

        if (pNext != nullptr && m_KeyFramesLeft == 0 && m_ShownFrames >= pNext->m_Frame && m_ListeningFrames >= kSteadyFrames)
        {
            m_KeyFramesLeft = kKeyFrames;
        }
        else if (pNext != nullptr && m_KeyFramesLeft > 0)
        {
            // The last one of these frames is without the key, so that the same one can follow.
            --m_KeyFramesLeft;
            m_NextKey += m_KeyFramesLeft == 0 ? 1 : 0;
        }

        if (pNext != nullptr && m_KeyFramesLeft > 0)
        {
            Keys.set(static_cast<size_t>(pNext->m_Key), pNext->m_PadButtons == 0);
            Pads[0].m_bIsConnected = pNext->m_PadButtons != 0;
            Pads[0].m_Buttons = pNext->m_PadButtons;
        }

        InputManager::GetInstance().Update(Keys, tp::hid::MouseRawState(), Pads, true);
    }

    void Capture(const std::string& Path)
    {
        tp::gx::GxRenderSystem& Graphics = tp::gx::GxRenderSystem::GetInstance();
        m_bCaptureFailed |= !CaptureBackBuffer(Graphics.GetDevice(), Graphics.GetSwapchain(), Path.c_str());
    }

    /** @brief "out.bmp" becomes "out_2.bmp". */
    void CaptureNumber(size_t Number)
    {
        std::string Path = m_Options.m_CapturePath;
        Path.insert(std::min(Path.rfind('.'), Path.size()), "_" + std::to_string(Number));
        Capture(Path);
    }

    /** @brief --capture-frame. The first picture has the name given there, those after it have their number in it. */
    void CaptureFrame(void)
    {
        const std::vector<uint64_t>& Wanted = m_Options.m_CaptureFrames;
        const auto Found = std::find(Wanted.begin(), Wanted.end(), m_ShownFrames);

        if (m_Options.m_CapturePath.empty() || Found == Wanted.end())
        {
            return;
        }

        if (Found == Wanted.begin())
        {
            Capture(m_Options.m_CapturePath);
        }
        else
        {
            CaptureNumber(static_cast<size_t>(Found - Wanted.begin()) + 1);
        }
    }

    /** @brief --capture-scene: "out.bmp" becomes "out_1.bmp" for the first time, and so on. */
    void CaptureScene(void)
    {
        const std::vector<float>& Times = m_Options.m_CaptureSceneTimes;
        const CEventMan& Scenes = CEventMan::GetInstance();

        if (m_CapturedTimes == Times.size() || !Scenes.IsRunning() || Scenes.GetSceneTime() < Times[m_CapturedTimes])
        {
            return;
        }

        CaptureNumber(++m_CapturedTimes);

        if (m_CapturedTimes == Times.size())
        {
            RequestClose();
        }
    }

    void OnFrameRendered(void) override
    {
        if (m_Maps.IsDone() || m_Level.HasFailed())
        {
            RequestClose();
        }

        // A picture can be made of several layers. With --view the count begins when the map can be seen.
        const uint64_t DrawnLayers = GetDrawnLayers();
        const bool HasDrawn = DrawnLayers != std::exchange(m_DrawnLayers, DrawnLayers);
        m_ShownFrames += HasDrawn && (IsPlayed() || !LoadingScreen::GetInstance().IsVisible()) ? 1 : 0;
        const TitleMenuRootSequence* Menu = m_Title.GetMenu();

        const bool IsOver = m_Title.HasFailed() || (Menu != nullptr && Menu->IsQuitRequested());

        if (IsOver && !m_bIsClosing)
        {
            m_bIsClosing = true; // a few frames may still follow
            capgras::Log(m_Title.HasFailed() ? "there is no title screen" : "the player has left the game");
            RequestClose();
        }

        if (!m_Options.m_CaptureSceneTimes.empty())
        {
            CaptureScene();
        }
        else
        {
            CaptureFrame();
        }

        m_GpuTimes.Update(tp::gx::GxRenderSystem::GetInstance().GetDevice(), m_ShownFrames);

        if (m_Options.m_FrameCount != 0 && m_ShownFrames >= m_Options.m_FrameCount)
        {
            RequestClose();
        }
    }

private:
    /** @brief Whether this is the game from its title on, and not something to look at. */
    bool IsPlayed(void) const noexcept
    {
        return !m_Options.m_bShowsTextures && m_Options.m_MapNames.empty() && m_Options.m_ViewedMap.empty() &&
               m_Options.m_Model.m_PackName.empty();
    }

    uint64_t GetDrawnLayers(void) const noexcept
    {
        return m_View.GetDrawnFrames() + m_Level.GetDrawnFrames() + m_Title.GetDrawnFrames() +
               m_Name.GetDrawnFrames() + m_SaveMenu.GetDrawnFrames() + LoadingScreen::GetInstance().GetDrawnFrames();
    }

    Options m_Options;
    TextureViewTask m_View;
    MapLoadTask m_Maps;
    LevelViewTask m_Level;
    TitleScreen m_Title;
    NameInputScreen m_Name{ InputManager::GetInstance() };
    SaveMenuScreen m_SaveMenu{ InputManager::GetInstance() };
    GameOverScreen m_GameOver{ InputManager::GetInstance() };
    SystemHomeScreen m_Home{ InputManager::GetInstance() };
    SystemShortScreen m_Quick{ InputManager::GetInstance() };
    LargeMapScreen m_LargeMap{ InputManager::GetInstance() };
    ShopScreen m_Shop{ InputManager::GetInstance() };
    uint64_t m_DrawnLayers = 0;
    uint64_t m_ShownFrames = 0;
    size_t m_NextKey = 0; // of the command line
    uint64_t m_KeyFramesLeft = 0;
    uint64_t m_ListeningFrames = 0;
    GpuTimes m_GpuTimes;
    bool m_bCaptureFailed = false;
    size_t m_CapturedTimes = 0; // of --capture-scene
    bool m_bIsClosing = false;
};

/** @brief Lets a program without a console write to the one it was started from. */
static void AttachToConsole(void)
{
    if (GetFileType(GetStdHandle(STD_OUTPUT_HANDLE)) == FILE_TYPE_UNKNOWN && AttachConsole(ATTACH_PARENT_PROCESS))
    {
        FILE* Stream = nullptr;
        freopen_s(&Stream, "CONOUT$", "w", stdout);
        freopen_s(&Stream, "CONOUT$", "w", stderr);
    }
}

int WINAPI WinMain(_In_ HINSTANCE hInstance, _In_opt_ HINSTANCE, _In_ LPSTR, _In_ int ShowCommand)
{
    // Rounds towards minus infinity on this thread only, which will do nothing but pump messages: see docs/startup_and_entities.md.
    unsigned int ControlWord = 0;
    _controlfp_s(&ControlWord, _RC_DOWN, _MCW_RC);

    AttachToConsole();
    Options Chosen;

    if (!Chosen.Parse(__argc, __argv))
    {
        capgras::Log("%s", Options::GetUsage());
        return kExitUsage;
    }

    tp::fwk::Win32::LaunchParams Params;
    Params.m_hInstance = hInstance;
    Params.m_hIcon = LoadIconW(hInstance, MAKEINTRESOURCEW(kIconNumber));
    Params.m_ShowCommand = Chosen.m_bIsHidden ? SW_HIDE : Chosen.m_bTakeFocus ? ShowCommand : SW_SHOWNOACTIVATE;

    GameSaveDataManager& Saves = GameSaveDataManager::GetInstance();
    LoadSave(Chosen, Saves);
    const auto Application = std::make_unique<CapgrasApplication>(Chosen, Saves);

    timeBeginPeriod(kTimerPeriodMs);
    const int32_t Result = Application->Run(Params);
    timeEndPeriod(kTimerPeriodMs);

    return Result == 0 && Application->HasFailed() ? kExitFailure : Result;
}
