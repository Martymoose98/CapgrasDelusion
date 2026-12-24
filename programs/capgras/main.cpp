/**
 * @brief capgras: the reconstruction of the game's own program. It starts and boots as retail does (WinMain, 0x1400B1310, read), comes to
 * the title screen and from there into the game. On request it shows textures or loads maps instead.
 */
#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <iterator>
#include <memory>
#include <numbers>
#include <string>
#include <utility>
#include <vector>

#include <Windows.h>
#include <timeapi.h>

#include "BindingReport.h"
#include "Capture.h"
#include "GpuTimes.h"
#include "LevelViewTask.h"
#include "MapLoadTask.h"
#include "Options.h"
#include "SceneViewTask.h"
#include "TextureViewTask.h"
#include "capgras/Log.h"
#include "game/ActorPlayable.h"
#include "game/ButtonSigns.h"
#include "game/CCamera.h"
#include "game/CEventMan.h"
#include "game/CGameTask.h"
#include "game/CScriptMan.h"
#include "game/CTitleTask.h"
#include "game/Chapters.h"
#include "game/CActorModelBase.h"
#include "game/CollisionWorld.h"
#include "game/GameApplication.h"
#include "game/GameDifficult.h"
#include "game/GameMenus.h"
#include "game/GameOverScreen.h"
#include "game/GameProgress.h"
#include "game/GameSaveDataManager.h"
#include "game/InputManager.h"
#include "game/LargeMapScreen.h"
#include "game/LoadingScreen.h"
#include "game/MapInfoWindow.h"
#include "game/NameInputScreen.h"
#include "game/OptionSettings.h"
#include "game/OptionScreen.h"
#include "game/PlayableManager.h"
#include "game/LicenseScreen.h"
#include "game/QuestMapScreen.h"
#include "game/QuickMagicScreen.h"
#include "game/RecordScreen.h"
#include "game/SaveMenuScreen.h"
#include "game/ScriptSounds.h"
#include "game/ShopScreen.h"
#include "game/StaffRollScreen.h"
#include "game/SystemHomeScreen.h"
#include "game/SystemSettings.h"
#include "game/SystemShortScreen.h"
#include "game/TaskSound.h"
#include "game/TextInput.h"
#include "game/TitleScreen.h"
#include "game/TravelScreen.h"
#include "game/TutorialScreen.h"
#include "game/UIManager.h"
#include "game/WhiteBookScreen.h"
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
static constexpr int32_t kSceneListPriority = 100;  // over that, too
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
}

/** @brief The player's settings, or a new player's. The difficulty counts for a map that is started without the title. */
static void ApplySettings(const Options& Chosen, const GameSaveDataManager& Saves)
{
    auto Settings = std::make_unique<SystemSaveData>();

    if (const SystemSaveData* const pSystem = Saves.GetSystemData())
    {
        *Settings = *pSystem;
    }
    else
    {
        Settings->Reset(static_cast<uint32_t>(ChooseLanguage(Chosen, Saves)));
    }

    if (Chosen.m_bChoosesDetail)
    {
        SystemSettings::GetInstance().KeepDetail();
    }

    SystemSettings::GetInstance().Apply(*Settings);
    SystemSettings::GetInstance().ApplyDifficulty(*Settings);
    tp::rs::System::ForceResolution(Chosen.m_ResolutionScale);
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
          m_GpuTimes(Chosen.m_GpuTimesPath, Chosen.m_FrameCount), m_Bindings(Chosen.m_BindingsPath, Chosen.m_FrameCount)
    {
        m_Level.SetDetail(Chosen.m_Detail);
        SetLanguages(ChooseLanguage(Chosen, Saves));
        m_Name.SetTypedText({ Chosen.m_TypedText.begin(), Chosen.m_TypedText.end() });

        if (const SystemSaveData* const pSystem = Saves.GetSystemData())
        {
            m_Name.SetForbiddenName({ pSystem->m_ForbiddenName, strnlen(pSystem->m_ForbiddenName, sizeof(pSystem->m_ForbiddenName)) });
        }

        if (Chosen.m_Radio)
        {
            m_Level.SetRadio(*Chosen.m_Radio);
        }

        m_Scenes.SetFirstScene(Chosen.m_FirstScene, Chosen.m_FirstSceneCut);

        if (Chosen.m_SceneTest)
        {
            m_Scenes.SetTestRun(*Chosen.m_SceneTest);
        }

        m_Level.SetInfo(Chosen.m_Info);
        m_Level.SetFlags(Chosen.m_Flags);
        m_Level.SetThings(Chosen.m_Things, Chosen.m_Money);
        m_Level.SetPlayerLevel(Chosen.m_Level);
        m_Level.SetCaption(Chosen.m_Caption);

        if (Chosen.m_Talk)
        {
            m_Level.SetTalk(*Chosen.m_Talk, Chosen.m_TalkKind);
        }

        ApplyScriptSettings(Chosen, Saves);
        ApplySettings(Chosen, Saves);
        SystemSettings::GetInstance().SetLanguageListener([this](TextLanguage Language) { ChangeLanguage(Language); });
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
        return m_bCaptureFailed || m_GpuTimes.HasFailed() || m_Bindings.HasFailed() || m_View.HasFailed() || m_Maps.HasFailed() ||
               m_Level.HasFailed() || m_Title.HasFailed() || m_Scenes.HasFailed();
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

        // A size that was chosen in the game's own program does not count here: ours would have changed its window by itself.
        const SystemSaveData* const pSystem = GameSaveDataManager::GetInstance().GetSystemData();

        if (pSystem != nullptr && pSystem->m_HasOwnWindow == OptionValue_OwnWindow)
        {
            SystemSettings::GetInstance().ApplyWindow(*pSystem);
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
        UIManager::GetInstance().Register(UIManager::Menu::Options, m_OptionMenu);
        UIManager::GetInstance().Register(UIManager::Menu::GameOver, m_GameOver);
        UIManager::GetInstance().Register(UIManager::Menu::Home, m_Home);
        UIManager::GetInstance().Register(UIManager::Menu::Quick, m_Quick);
        UIManager::GetInstance().Register(UIManager::Menu::LargeMap, m_LargeMap);
        UIManager::GetInstance().Register(UIManager::Menu::Shop, m_Shop);
        UIManager::GetInstance().Register(UIManager::Menu::Book, m_Book);
        UIManager::GetInstance().Register(UIManager::Menu::Records, m_Record);
        UIManager::GetInstance().Register(UIManager::Menu::QuickMagic, m_QuickMagic);
        UIManager::GetInstance().Register(UIManager::Menu::Tutorials, m_Tutorials);
        UIManager::GetInstance().Register(UIManager::Menu::Licences, m_Licences);
        UIManager::GetInstance().Register(UIManager::Menu::Credits, m_Credits);
        UIManager::GetInstance().Register(UIManager::Menu::NameInput, m_Name);
        UIManager::GetInstance().Register(UIManager::Menu::Travel, m_Travel);
        UIManager::GetInstance().Register(UIManager::Menu::DebolMap, m_QuestMap);
        m_SavesOut.SetFadesOut();
        UIManager::GetInstance().Register(UIManager::Menu::BookFadesOut, m_BookOut);
        UIManager::GetInstance().Register(UIManager::Menu::BookFadesIn, m_BookIn);
        UIManager::GetInstance().Register(UIManager::Menu::SavesFadeOut, m_SavesOut);

        if (m_Options.m_bShowsSceneList)
        {
            Tasks.Add(m_Scenes, kSceneListPriority, true, GameLoopTask::Group::Game);
        }

        if (IsPlayed())
        {
            m_Level.FollowGame();
            UIManager::GetInstance().Register(UIManager::Menu::Title, m_Title);

            if (const auto First = m_Options.FindChapter())
            {
                Chapters::Begin(*First->first, First->second, GameProgress::GetInstance());
            }

            CScriptMan::GetInstance().StartGame(m_Options.m_Chapter.empty() ? GetFirstPart(m_Options.m_StartMode)
                                                                            : CScriptMan::NextPart::Game);
        }
    }

    /** @brief Whether a key would count now: a menu may not be there yet, or not listen yet. */
    bool IsListening(void) const
    {
        if (!m_Title.IsClosed())
        {
            return m_Title.GetMenu() != nullptr && m_Title.GetMenu()->IsListening();
        }

        if (!m_Record.IsClosed())
        {
            return m_Record.IsListening();
        }

        if (!m_QuickMagic.IsClosed())
        {
            return m_QuickMagic.IsListening();
        }

        if (!m_Tutorials.IsClosed())
        {
            return m_Tutorials.IsListening();
        }

        if (!m_Licences.IsClosed())
        {
            return m_Licences.IsListening();
        }

        if (!m_Credits.IsClosed() && m_Credits.IsForPlayer())
        {
            return m_Credits.IsListening();
        }

        if (!m_Travel.IsClosed())
        {
            return m_Travel.IsListening();
        }

        if (!m_QuestMap.IsClosed())
        {
            return m_QuestMap.IsListening();
        }

        for (const MenuScreen* const pScene : std::initializer_list<const MenuScreen*>{ &m_BookOut, &m_BookIn, &m_SavesOut })
        {
            if (!pScene->IsClosed())
            {
                return false; // the player only looks on
            }
        }

        if (!m_SaveMenu.IsClosed())
        {
            return m_SaveMenu.IsListening();
        }

        if (!m_OptionMenu.IsClosed())
        {
            return m_OptionMenu.IsListening();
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

        if (!m_Book.IsClosed())
        {
            return m_Book.IsListening() || MapInfoWindow::GetInstance().IsOpen();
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

    /** @brief Ours, for whoever plays and finds something odd: F9 writes into the log where that is. */
    static void LogPlace(void)
    {
        static constexpr uint32_t kF9AfterF1 = 8;
        static constexpr auto kKey = static_cast<tp::hid::KeyCode>(static_cast<uint32_t>(tp::hid::KeyCode::F1) + kF9AfterF1);

        const snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer();

        if (!InputManager::GetInstance().GetKeyboard().IsPressed(kKey) || pPlayer == nullptr)
        {
            return;
        }

        const tp::K_MATH::CVector& Feet = pPlayer->GetPosition();
        const CameraState& Camera = CameraManager::GetInstance().GetState();
        capgras::Log("here: %s, the player at %.2f,%.2f,%.2f, the camera at %.2f,%.2f,%.2f, which looks to %.2f,%.2f,%.2f",
                     CGameTask::GetInstance().GetMapName(), Feet.m_X, Feet.m_Y, Feet.m_Z, Camera.m_Eye.m_X, Camera.m_Eye.m_Y,
                     Camera.m_Eye.m_Z, Camera.m_Forward.m_X, Camera.m_Forward.m_Y, Camera.m_Forward.m_Z);
        LogWallsRound(Feet);
    }

    /** @brief What stands round a place, as far as somebody can reach, and in which group of the collision it is. */
    static void LogWallsRound(const tp::K_MATH::CVector& Feet)
    {
        static constexpr uint32_t kDirections = 16;
        static constexpr float kReach = 2.0f;
        static constexpr float kHeights[] = { 0.4f, 1.0f };
        static constexpr CollisionGroup kGroups[] = { CollisionGroup::Wall, CollisionGroup::CharacterWall, CollisionGroup::Box,
                                                      CollisionGroup::Moving };

        for (uint32_t Index = 0; Index < kDirections; ++Index)
        {
            const float Angle = 2.0f * std::numbers::pi_v<float> * static_cast<float>(Index) / static_cast<float>(kDirections);
            const tp::K_MATH::CVector Way = { sinf(Angle) * kReach, 0.0f, cosf(Angle) * kReach };

            for (const float Height : kHeights)
            {
                const tp::K_MATH::CVector From = Feet + tp::K_MATH::CVector{ 0.0f, Height, 0.0f };

                for (const CollisionGroup Group : kGroups)
                {
                    if (const CollisionHit Hit = CollisionWorld::GetInstance().CheckLine(From, From + Way, ToMask(Group)); Hit.m_bHit)
                    {
                        const auto* const pOwner =
                            dynamic_cast<const CActorModelBase*>(CActor::Find({ Hit.m_Owner.m_Index, Hit.m_Owner.m_Serial }));
                        const std::string Whose = pOwner != nullptr ? pOwner->GetModelName() : "the level";

                        capgras::Log("  %.1f up, towards %.1f,%.1f: group %d at %.2f,%.2f,%.2f, instance 0x%08X of %s", Height, Way.m_X, Way.m_Z,
                                     static_cast<int32_t>(Group), Hit.m_Point.m_X, Hit.m_Point.m_Y, Hit.m_Point.m_Z, Hit.m_Instance, Whose.c_str());
                    }
                }
            }
        }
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
            LogPlace();

            // A test whose window is never shown is not to be silent.
            if (!m_Options.m_bIsHidden)
            {
                SystemSettings::GetInstance().FollowWindow(InputManager::GetInstance().IsWindowActive());
            }

            return;
        }

        tp::hid::Keyboard::KeySet Keys;
        std::array<tp::hid::PadRawState, tp::hid::kPadCount> Pads;
        tp::hid::MouseRawState Mouse;
        Mouse.m_Wheel = m_WheelSum;
        // On the screen after losing: to "Exit", choose it, and say yes.
        static constexpr KeyPress kGivesUp[] = { { 0, tp::hid::KeyCode::Right, 0 }, { 0, tp::hid::KeyCode::Enter, 0 },
                                                 { 0, tp::hid::KeyCode::Enter, 0 } };

        const std::span<const KeyPress> Written = m_Options.m_Keys;
        const bool GivesUp = !m_GameOver.IsClosed() && m_GiveUpKey < static_cast<size_t>(m_Options.m_GiveUps) * std::size(kGivesUp);
        size_t& Which = GivesUp ? m_GiveUpKey : m_NextKey;
        const KeyPress* const pNext = GivesUp ? &kGivesUp[Which % std::size(kGivesUp)] : Which < Written.size() ? &Written[Which] : nullptr;

        m_ListeningFrames = IsListening() ? m_ListeningFrames + 1 : 0;

        if (pNext != nullptr && m_KeyFramesLeft == 0 && m_ShownFrames >= pNext->m_Frame && m_ListeningFrames >= kSteadyFrames)
        {
            m_KeyFramesLeft = pNext->m_HeldFrames != 0 ? pNext->m_HeldFrames : kKeyFrames;
        }
        else if (pNext != nullptr && m_KeyFramesLeft > 0)
        {
            // The last one of these frames is without the key, so that the same one can follow.
            --m_KeyFramesLeft;
            Which += m_KeyFramesLeft == 0 ? 1 : 0;
        }

        if (pNext != nullptr && m_KeyFramesLeft > 0)
        {
            Keys.set(static_cast<size_t>(pNext->m_Key), pNext->IsKey());
            Pads[0].m_bIsConnected = pNext->m_PadButtons != 0;
            Pads[0].m_Buttons = pNext->m_PadButtons;
        }

        // A mouse that only the test moves is in the middle of the window all the time, as when it is held.
        if (const bool HasMouse = std::ranges::any_of(m_Options.m_Keys, [](const KeyPress& Press) { return !Press.m_Mouse.IsNone(); }))
        {
            const bool IsMoving = pNext != nullptr && m_KeyFramesLeft > 0;
            m_WheelSum += IsMoving ? pNext->m_Mouse.m_Wheel : 0;
            const tp::rhi::SwapchainDesc& Window = tp::gx::GxRenderSystem::GetInstance().GetSwapchain().GetDesc();

            if (IsMoving && pNext->m_Mouse.m_PointX >= 0.0f)
            {
                m_PointerX = static_cast<int32_t>(pNext->m_Mouse.m_PointX * static_cast<float>(Window.m_Width));
                m_PointerY = static_cast<int32_t>(pNext->m_Mouse.m_PointY * static_cast<float>(Window.m_Height));
            }

            Mouse.m_bIsValid = HasMouse;
            Mouse.m_X = m_PointerX;
            Mouse.m_Y = m_PointerY;
            Mouse.m_MovedX = IsMoving ? pNext->m_Mouse.m_X : 0;
            Mouse.m_MovedY = IsMoving ? pNext->m_Mouse.m_Y : 0;
            Mouse.m_Wheel = m_WheelSum;
            Mouse.m_Held = IsMoving ? pNext->m_Mouse.m_Buttons : 0;
        }

        InputManager::GetInstance().Update(Keys, Mouse, Pads, true);
        InputManager::GetInstance().UpdatePointer();
        LogPlace();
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

    /** @brief --way: a picture at every place: "out.bmp" becomes "out_place_1.bmp". Those of --capture-frame come besides. */
    void CaptureWay(void)
    {
        if (const size_t Done = m_Level.GetWay().GetPlacesDone(); Done != m_CapturedPlaces && !m_Options.m_CapturePath.empty())
        {
            m_CapturedPlaces = Done;
            std::string Path = m_Options.m_CapturePath;
            Path.insert(std::min(Path.rfind('.'), Path.size()), "_place_" + std::to_string(Done));
            Capture(Path);
        }

        if (m_Level.GetWay().IsDone())
        {
            RequestClose();
        }
    }

    /** @brief In a test of all scenes, "out.bmp" becomes "out_<name>.bmp". */
    void CaptureNamedScene(void)
    {
        const std::string Name = m_Scenes.TakeNameForPicture();

        if (!Name.empty() && !m_Options.m_CapturePath.empty())
        {
            std::string Path = m_Options.m_CapturePath;
            Path.insert(std::min(Path.rfind('.'), Path.size()), "_" + Name);
            Capture(Path);
        }
    }

    void OnFrameRendered(void) override
    {
        if (m_Maps.IsDone() || m_Level.HasFailed() || m_Scenes.IsDone() || m_Scenes.HasFailed())
        {
            RequestClose();
        }

        // A picture can be made of several layers. With --view the count begins when the map can be seen.
        const uint64_t DrawnLayers = GetDrawnLayers();
        const bool HasDrawn = DrawnLayers != std::exchange(m_DrawnLayers, DrawnLayers);
        m_ShownFrames += HasDrawn && (IsPlayed() || !LoadingScreen::GetInstance().IsVisible()) ? 1 : 0;
        const TitleMenuRootSequence* Menu = m_Title.GetMenu();

        const bool HasLeft = CScriptMan::GetInstance().IsQuitWanted() || (Menu != nullptr && Menu->IsQuitRequested());
        const bool IsOver = m_Title.HasFailed() || HasLeft;

        if (IsOver && !m_bIsClosing)
        {
            m_bIsClosing = true; // a few frames may still follow
            capgras::Log(m_Title.HasFailed() ? "there is no title screen" : "the player has left the game");
            RequestClose();
        }

        if (m_Options.m_SceneTest)
        {
            CaptureNamedScene();
        }
        else if (!m_Options.m_CaptureSceneTimes.empty())
        {
            CaptureScene();
        }
        else if (!m_Level.GetWay().IsEmpty())
        {
            CaptureWay();
            CaptureFrame();
        }
        else
        {
            CaptureFrame();
        }

        m_GpuTimes.Update(tp::gx::GxRenderSystem::GetInstance().GetDevice(), m_ShownFrames);
        m_Bindings.Update(tp::gx::GxRenderSystem::GetInstance().GetDevice(), m_ShownFrames);

        if (m_Options.m_FrameCount != 0 && m_ShownFrames >= m_Options.m_FrameCount)
        {
            RequestClose();
        }
    }

private:
    /** @brief To all that show texts. */
    void SetLanguages(TextLanguage Language)
    {
        m_Level.SetLanguage(Language);
        m_Scenes.SetLanguage(Language);
        LoadingScreen::GetInstance().SetLanguage(Language);
        m_Name.SetLanguage(Language);
        m_SaveMenu.SetLanguage(Language);
        m_GameOver.SetLanguage(Language);
        m_Home.SetLanguage(Language);
        m_Quick.SetLanguage(Language);
        m_LargeMap.SetLanguage(Language);
        m_Shop.SetLanguage(Language);
        m_Book.SetLanguage(Language);
        m_Record.SetLanguage(Language);
        m_QuickMagic.SetLanguage(Language);
        m_Tutorials.SetLanguage(Language);
        m_Licences.SetLanguage(Language);
        m_Credits.SetLanguage(Language);
        m_Travel.SetLanguage(Language);
        m_QuestMap.SetLanguage(Language);
        m_BookOut.SetLanguage(Language);
        m_BookIn.SetLanguage(Language);
        m_SavesOut.SetLanguage(Language);
        m_OptionMenu.SetLanguage(Language);
    }

    /** @brief The options of the title have another one: everything is opened anew after them, with the new texts. */
    void ChangeLanguage(TextLanguage Language)
    {
        SetLanguages(Language);
        m_Title.SetLanguage(Language);
        CScriptMan::Settings New = CScriptMan::GetInstance().GetSettings();
        New.m_Language = Language;
        CScriptMan::GetInstance().SetSettings(New);
    }

    /** @brief Whether this is the game from its title on, and not something to look at. */
    bool IsPlayed(void) const noexcept
    {
        return !m_Options.m_bShowsTextures && m_Options.m_MapNames.empty() && m_Options.m_ViewedMap.empty() &&
               m_Options.m_Model.m_PackName.empty() && !m_Options.m_bShowsSceneList;
    }

    uint64_t GetDrawnLayers(void) const noexcept
    {
        return m_View.GetDrawnFrames() + m_Level.GetDrawnFrames() + m_Title.GetDrawnFrames() + m_Name.GetDrawnFrames() +
               m_SaveMenu.GetDrawnFrames() + m_OptionMenu.GetDrawnFrames() + m_Scenes.GetDrawnFrames() +
               LoadingScreen::GetInstance().GetDrawnFrames();
    }

    Options m_Options;
    TextureViewTask m_View;
    MapLoadTask m_Maps;
    LevelViewTask m_Level;
    SceneViewTask m_Scenes{ m_Level, InputManager::GetInstance() };
    TitleScreen m_Title;
    NameInputScreen m_Name{ InputManager::GetInstance() };
    SaveMenuScreen m_SaveMenu{ InputManager::GetInstance() };
    OptionScreen m_OptionMenu{ InputManager::GetInstance() };
    GameOverScreen m_GameOver{ InputManager::GetInstance() };
    SystemHomeScreen m_Home{ InputManager::GetInstance() };
    SystemShortScreen m_Quick{ InputManager::GetInstance() };
    LargeMapScreen m_LargeMap{ InputManager::GetInstance() };
    ShopScreen m_Shop{ InputManager::GetInstance() };
    WhiteBookScreen m_Book{ InputManager::GetInstance() };
    RecordScreen m_Record{ InputManager::GetInstance() };
    QuickMagicScreen m_QuickMagic{ InputManager::GetInstance() };
    LicenseScreen m_Licences{ InputManager::GetInstance() };
    StaffRollScreen m_Credits{ InputManager::GetInstance() };
    TravelScreen m_Travel{ InputManager::GetInstance() };
    QuestMapScreen m_QuestMap{ InputManager::GetInstance() };
    WhiteBookScreen m_BookOut{ InputManager::GetInstance(), WhiteBookScreen::Purpose::FadingOut };
    WhiteBookScreen m_BookIn{ InputManager::GetInstance(), WhiteBookScreen::Purpose::FadingIn };
    SaveMenuScreen m_SavesOut{ InputManager::GetInstance() };
    TutorialScreen m_Tutorials{ InputManager::GetInstance() };
    uint64_t m_DrawnLayers = 0;
    uint64_t m_ShownFrames = 0;
    size_t m_NextKey = 0; // of the command line
    size_t m_GiveUpKey = 0; // of all that --give-up asks for
    uint64_t m_KeyFramesLeft = 0;
    uint64_t m_ListeningFrames = 0;
    int32_t m_WheelSum = 0; // of a mouse that the command line moves
    int32_t m_PointerX = 1;
    int32_t m_PointerY = 1;
    GpuTimes m_GpuTimes;
    BindingReport m_Bindings;
    bool m_bCaptureFailed = false;
    size_t m_CapturedTimes = 0;  // of --capture-scene
    size_t m_CapturedPlaces = 0; // of --way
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
