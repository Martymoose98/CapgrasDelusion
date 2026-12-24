#include "SceneViewTask.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <iterator>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include "capgras/Log.h"
#include "game/CEventMan.h"
#include "game/CGameTask.h"
#include "game/CScriptMan.h"
#include "game/GameProgress.h"
#include "game/GameWindows.h"
#include "game/LoadingScreen.h"
#include "game/ScreenFade.h"
#include "game/ScriptEventItem.h"
#include "game/ScriptSounds.h"
#include "game/SkipMan.h"
#include "game/TaskSound.h"
#include "libtp/fwk/ResourceManager.h"
#include "libtp/gx/GxCentral.h"
#include "libtp/gx/GxRenderSystem.h"

using tp::fwk::tanda::RenderProcessDefault;
using tp::gx::GxRenderSystem;
using tp::hid::KeyCode;
using tp::tanda::TextAlignX;

static constexpr tp::tanda::Vector2 kCanvas = { 1920.0f, 1080.0f };
static constexpr uint32_t kListMemorySize = 1u << 20;

using Color = std::array<float, 3>;
static constexpr Color kPaper = { 0.86f, 0.84f, 0.78f };
static constexpr Color kGrey = { 0.55f, 0.54f, 0.50f };
static constexpr Color kDark = { 0.10f, 0.10f, 0.09f };
static constexpr Color kWarning = { 0.80f, 0.45f, 0.35f };

// The list: a heading, a row for each scene, and the keys below.
static constexpr float kLeft = 120.0f;
static constexpr float kRight = 1800.0f;
static constexpr float kHeadingLine = 105.0f; // where the letters stand
static constexpr float kListTop = 180.0f;
static constexpr float kRowHeight = 42.0f;
static constexpr size_t kRows = 18;
static constexpr float kPhaseLeft = 460.0f;
static constexpr float kLengthRight = 960.0f;
static constexpr float kStateLeft = 1000.0f;
static constexpr float kLettersInRow = 29.0f; // where they stand below the top of the row
static constexpr float kMessageLine = 985.0f;
static constexpr float kKeysLine = 1052.0f;
static constexpr uint8_t kHeadingSize = 44;
static constexpr uint8_t kRowSize = 26;
static constexpr uint8_t kKeysSize = 24;
static constexpr size_t kLongestState = 60; // letters

static float GetRowTop(size_t Row) noexcept
{
    return kListTop + static_cast<float>(Row) * kRowHeight;
}

/** @brief "2:41". */
static std::string GetTime(double Seconds)
{
    static constexpr int32_t kSecondsPerMinute = 60;

    const auto Whole = static_cast<int32_t>(Seconds);
    char Text[16];
    snprintf(Text, sizeof(Text), "%d:%02d", Whole / kSecondsPerMinute, Whole % kSecondsPerMinute);

    return Text;
}

void SceneViewTask::SetFirstScene(std::string Name, int32_t Cut)
{
    std::transform(Name.begin(), Name.end(), Name.begin(), [](unsigned char Letter) { return static_cast<char>(tolower(Letter)); });
    m_FirstName = std::move(Name);
    m_FirstCut = Cut;
}

// ---- Coming and going -------------------------------------------------------------------------------------------------------------------

/** @brief Called every frame until its two files are there. */
bool SceneViewTask::OnInitialize(State)
{
    tp::fwk::ResourceManager& Resources = tp::fwk::ResourceManager::GetInstance();

    if (!m_Packs[Pack_Font])
    {
        m_Packs[Pack_Shaders] = Resources.Load(RenderProcessDefault::kShaderPackName);
        m_Packs[Pack_Font] = Resources.Load(GetFontPackName(m_Language));
        m_Level.FollowGame();
        m_Level.OutliveMaps();
    }

    if (std::ranges::any_of(m_Packs, [](const auto& Pack) { return Pack->IsLoading(); }))
    {
        return false;
    }

    tp::rhi::Device& Device = GxRenderSystem::GetInstance().GetDevice();
    m_pFont = m_Packs[Pack_Font]->IsReady() ? tp::tanda::FindFont(*m_Packs[Pack_Font]) : nullptr;
    m_bHasFailed = m_pFont == nullptr || !m_Packs[Pack_Shaders]->IsReady() || !m_Renderer.Initialize(Device, *m_Packs[Pack_Shaders]);

    if (m_bHasFailed)
    {
        capgras::Log("the list of the scenes cannot be shown: a file is missing");
        return true;
    }

    for (tp::rhi::RefPtr<tp::rhi::CommandList>& List : m_Lists)
    {
        List = Device.CreateCommandList(kListMemorySize);
    }

    m_Scenes.Load();
    SetStep(Step::ListComes);

    return true;
}

bool SceneViewTask::OnFinalize(void)
{
    GxRenderSystem::GetInstance().GetDevice().WaitIdle(); // the last picture may still be drawn on the other thread
    m_Lists = {};
    m_Renderer.Finalize();
    m_Scenes.Clear();
    m_pFont = nullptr;
    m_Packs = {};

    return true;
}

void SceneViewTask::SetStep(Step Next) noexcept
{
    m_Step = Next;
    m_StepSince = std::chrono::steady_clock::now();
}

bool SceneViewTask::IsTooLate(void) const noexcept
{
    static constexpr std::chrono::seconds kLongest{ 120 }; // a map from a slow disk takes a part of that

    return std::chrono::steady_clock::now() - m_StepSince > kLongest;
}

/** @brief How many scenes play as a whole, how many lack what, and which. */
static void LogLacks(std::span<const SceneEntry> Scenes)
{
    std::map<std::string, int32_t> Counts; // sorted

    for (const SceneEntry& Scene : Scenes)
    {
        if (Scene.IsPlayable() && Scene.m_Lacks.empty())
        {
            ++Counts["nothing that we know of"];
        }

        std::string All;

        for (const std::string& Lack : Scene.m_Lacks)
        {
            ++Counts[Lack];
            All += (All.empty() ? "" : ", ") + Lack;
        }

        if (!All.empty())
        {
            capgras::Log("%s lacks %s", Scene.m_Name.c_str(), All.c_str());
        }
    }

    for (const auto& [Lack, Count] : Counts)
    {
        capgras::Log("  %d lack %s", Count, Lack.c_str());
    }
}

void SceneViewTask::OnUpdate(const tp::fwk::FrameInfo& Frame)
{
    if (m_bHasFailed)
    {
        return;
    }

    // The scripts are held all the time, so none of them begins the story of its map.
    CScriptMan::GetInstance().SetPause(CScriptMan::Pause_Scripts | CScriptMan::Pause_Timers);

    // The mouse turns the camera that flies, and nothing else.
    using PointerUse = InputManager::PointerUse;
    InputManager::GetInstance().SetPointerUse(m_Level.HasFreeCamera() ? PointerUse::Held : PointerUse::Free);

    switch (m_Step)
    {
    case Step::ListComes:
        if (m_Scenes.Update())
        {
            const auto IsPlayable = [](const SceneEntry& Scene) { return Scene.IsPlayable(); };
            capgras::Log("%zu scenes, of which %td can be played", m_Scenes.GetScenes().size(),
                         std::ranges::count_if(m_Scenes.GetScenes(), IsPlayable));
            LogLacks(m_Scenes.GetScenes());
            ApplyFilter();
            SetStep(Step::List);
        }

        break;

    case Step::List:
        UpdateList(Frame.m_DeltaSeconds);
        break;

    case Step::MapComes:
        if (IsMapThere())
        {
            // Whoever left while a map was coming, and has chosen a scene of another one since then, gets that map first.
            if (GetScene().m_Phase == CScriptMan::GetInstance().GetPhaseName())
            {
                LoadScene();
            }
            else
            {
                BringMap();
            }
        }
        else if (CScriptMan::GetInstance().HasFailed() || CGameTask::GetInstance().HasFailed())
        {
            EndScene("its map cannot be loaded", false);
        }
        else if (IsTooLate() || m_Input.GetMenuInput().IsKeyCancelPressed())
        {
            EndScene(IsTooLate() ? "its map does not come" : "nobody waited for its map", false);
        }

        break;

    case Step::SceneComes:
        if (CEventMan::GetInstance().IsRunning())
        {
            // Only now, so that the sound is not ahead of the picture.
            if (const int32_t Cut = std::exchange(m_FirstCut, 0); Cut > 0)
            {
                CEventMan::GetInstance().GoToCut(Cut);
            }

            CEventMan::GetInstance().RestartSound();
            SetStep(Step::Plays);
        }
        else if (!ScriptEventItem::GetInstance().IsWaiting() || IsTooLate())
        {
            EndScene("it does not begin", false);
        }

        break;

    case Step::Plays:
        UpdatePlaying();
        break;
    }
}

// ---- The list ---------------------------------------------------------------------------------------------------------------------------

/** @brief The scenes with the typed letters in their name; the chosen one stays if it is still there. */
void SceneViewTask::ApplyFilter(void)
{
    const std::optional<size_t> Before = m_Selected < m_Shown.size() ? std::optional(m_Shown[m_Selected]) : std::nullopt;
    const std::vector<SceneEntry>& Scenes = m_Scenes.GetScenes();
    m_Shown.clear();

    for (size_t Index = 0; Index < Scenes.size(); ++Index)
    {
        if (Scenes[Index].m_Folder.find(m_Filter) != std::string::npos)
        {
            m_Shown.push_back(Index);
        }
    }

    const auto Same = Before ? std::ranges::find(m_Shown, *Before) : m_Shown.end();
    m_Selected = Same != m_Shown.end() ? static_cast<size_t>(Same - m_Shown.begin()) : 0;
}

void SceneViewTask::Select(ptrdiff_t Row) noexcept
{
    m_Message.clear();
    const auto Last = static_cast<ptrdiff_t>(m_Shown.size()) - 1;
    m_Selected = static_cast<size_t>(std::clamp<ptrdiff_t>(Row, 0, std::max<ptrdiff_t>(Last, 0)));
}

/** @brief The chosen scene stays in the middle, as far as the ends of the list let it. */
size_t SceneViewTask::GetFirstRow(void) const noexcept
{
    const size_t Last = m_Shown.size() > kRows ? m_Shown.size() - kRows : 0;

    return std::min(m_Selected > kRows / 2 ? m_Selected - kRows / 2 : 0, Last);
}

void SceneViewTask::UpdateFilter(void)
{
    static constexpr size_t kMostLetters = 24;
    static constexpr int32_t kLetters = 26;
    static constexpr int32_t kDigits = 10;

    const tp::hid::Keyboard& Keys = m_Input.GetKeyboard();
    const std::string Before = m_Filter;

    const auto Type = [this, &Keys](KeyCode First, int32_t Count, char Letter)
    {
        for (int32_t Index = 0; Index < Count; ++Index)
        {
            if (Keys.IsPressed(static_cast<KeyCode>(static_cast<int32_t>(First) + Index)) && m_Filter.size() < kMostLetters)
            {
                m_Filter += static_cast<char>(Letter + Index);
            }
        }
    };

    Type(KeyCode::A, kLetters, 'a');
    Type(KeyCode::Digit0, kDigits, '0');
    Type(KeyCode::Numpad0, kDigits, '0');
    Type(KeyCode::OemMinus, 1, '_');

    if (Keys.IsPressed(KeyCode::Backspace) && !m_Filter.empty())
    {
        m_Filter.pop_back();
    }

    if (m_Filter != Before)
    {
        ApplyFilter();
    }
}

void SceneViewTask::UpdateList(float DeltaSeconds)
{
    static constexpr int32_t kWheelStep = 120; // Windows' WHEEL_DELTA
    static constexpr ptrdiff_t kRowsPerTurn = 3;

    if (m_TestRun)
    {
        AdvanceTest();
        return;
    }

    if (!m_FirstName.empty())
    {
        const std::string Name = std::exchange(m_FirstName, {});
        const auto Found = std::ranges::find(m_Scenes.GetScenes(), Name, &SceneEntry::m_Folder);

        if (Found != m_Scenes.GetScenes().end())
        {
            Select(Found - m_Scenes.GetScenes().begin());
            Choose(m_Selected);
            return;
        }

        m_Message = "there is no scene " + Name;
        capgras::Log("%s", m_Message.c_str());
    }

    const MenuInput& Input = m_Input.GetMenuInput();
    const tp::hid::Keyboard& Keys = m_Input.GetKeyboard();

    if (!Input.m_bIsActive)
    {
        return;
    }

    UpdateFilter();

    const auto GetBits = [&Keys](KeyCode Key)
    { return static_cast<uint32_t>((Keys.IsPressed(Key) ? BUTTON_PRESSED : 0) | (Keys.IsHeld(Key) ? BUTTON_HELD : 0)); };

    const auto Selected = static_cast<ptrdiff_t>(m_Selected);
    const uint32_t Up = Input.m_KeyUp | Input.m_PadUp | Input.m_StickUp;
    const uint32_t Down = Input.m_KeyDown | Input.m_PadDown | Input.m_StickDown;
    const uint32_t PageUp = GetBits(KeyCode::PageUp) | Input.m_PadLeft;
    const uint32_t PageDown = GetBits(KeyCode::PageDown) | Input.m_PadRight;
    const ptrdiff_t Rows = m_RowRepeat.FindStep(Up, Down, DeltaSeconds) +
                           m_PageRepeat.FindStep(PageUp, PageDown, DeltaSeconds) * static_cast<ptrdiff_t>(kRows) -
                           m_Input.GetMouse().GetWheelTurn() / kWheelStep * kRowsPerTurn;

    if (Rows != 0)
    {
        Select(Selected + Rows);
    }

    if (Keys.IsPressed(KeyCode::Home) || Keys.IsPressed(KeyCode::End))
    {
        Select(Keys.IsPressed(KeyCode::Home) ? 0 : static_cast<ptrdiff_t>(m_Shown.size()));
    }

    // A click chooses the row below the pointer, and plays the one that is chosen already.
    const float PointerX = Input.m_MouseX * kCanvas.m_X;
    const float PointerRow = (Input.m_MouseY * kCanvas.m_Y - kListTop) / kRowHeight;
    const bool IsOnList = PointerX >= kLeft && PointerX <= kRight && PointerRow >= 0.0f && PointerRow < static_cast<float>(kRows);
    const size_t Row = IsOnList ? GetFirstRow() + static_cast<size_t>(PointerRow) : m_Shown.size();
    const bool IsClicked = Input.IsClicked() && Row < m_Shown.size();
    const bool IsPlayed = Input.IsDecidePressed() || (IsClicked && Row == m_Selected);

    if (IsClicked)
    {
        Select(static_cast<ptrdiff_t>(Row));
    }

    if (IsPlayed && m_Selected < m_Shown.size())
    {
        Choose(m_Shown[m_Selected]);
    }
    else if (Input.IsKeyCancelPressed() || (Input.m_PadCancel & BUTTON_PRESSED) != 0)
    {
        // The first time it takes back what was typed.
        m_bIsDone = m_Filter.empty();
        m_Filter.clear();
        ApplyFilter();
    }
}

// ---- To a scene, and back ---------------------------------------------------------------------------------------------------------------

/**
 * @brief Whom the story has at that point, by the first letter of the script's name: A for its first half, B for the second, E for the new
 * ending, X for the maps of the DLC, whom CGameTask knows by itself. That the letters mean this is inferred. A script that says something
 * else wins, as in the game.
 */
static int32_t FindPlayerModel(std::string_view Phase) noexcept
{
    static constexpr int32_t kBoy = 0; // the numbers of the save
    static constexpr int32_t kModern = 1;
    static constexpr int32_t kAdult = 2;
    static constexpr int32_t kKaine = 4;

    if (Phase.find("TOKYO") != std::string_view::npos)
    {
        return kModern;
    }

    const char Part = !Phase.empty() ? Phase.front() : '\0';

    return Part == 'B' || Part == 'D' ? kAdult : Part == 'E' ? kKaine : kBoy;
}

void SceneViewTask::Choose(size_t Scene)
{
    m_Scene = Scene;
    m_Message.clear();
    const SceneEntry& Chosen = GetScene();

    if (!Chosen.IsPlayable())
    {
        EndScene(Chosen.GetState(), false);
        return;
    }

    capgras::Log("%s, in the map of %s%s; it %s", Chosen.m_Name.c_str(), Chosen.m_Phase.c_str(),
                 Chosen.m_bIsPhaseGuessed ? ", which is a guess: no script names it, and that is the map of the scene before it" : "",
                 Chosen.GetState().c_str());

    const CScriptMan& Scripts = CScriptMan::GetInstance();
    const bool HasMap = IsMapThere();
    m_Level.SetHeld(false);

    if (HasMap && Chosen.m_Phase == Scripts.GetPhaseName())
    {
        LoadScene();
        return;
    }

    // A map that is still coming has to come to its end first.
    if (!HasMap && m_bHasMapBegun && !Scripts.HasFailed() && !CGameTask::GetInstance().HasFailed())
    {
        SetStep(Step::MapComes);
        return;
    }

    BringMap();
}

void SceneViewTask::BringMap(void)
{
    static constexpr int32_t kEntrance = 1;

    const std::string& Phase = GetScene().m_Phase;
    CScriptMan& Scripts = CScriptMan::GetInstance();
    GameProgress::GetInstance().GetData().m_PlayerModel = FindPlayerModel(Phase);

    if (IsMapThere())
    {
        Scripts.ChangeMap(Phase.c_str(), kEntrance);
    }
    else
    {
        Scripts.StartPhase(Phase.c_str(), kEntrance);
    }

    m_bHasMapBegun = true;
    SetStep(Step::MapComes);
}

/** @brief The map can be seen, and its script waits before `start`. */
bool SceneViewTask::IsMapThere(void) const
{
    CScriptMan& Scripts = CScriptMan::GetInstance();

    return m_Level.HasPicture() && CGameTask::GetInstance().IsMapRunning() && !Scripts.IsChangingMap() && !Scripts.HasFailed() &&
           Scripts.GetPhase().GetStep() == PhaseScriptManager::Step::StartHeld && !LoadingScreen::GetInstance().IsVisible();
}

void SceneViewTask::LoadScene(void)
{
    static constexpr int32_t kNoText = -1;

    // The keys of the viewer must not bring up the note about skipping.
    SkipMan::GetInstance().SetAllowed(false);
    SkipMan::GetInstance().SetRefusalText(kNoText);
    ScreenFade::GetInstance().ShowPicture(ScreenFade::Colour::Black, 0.0f);
    ScreenFade::GetSceneInstance().ShowPicture(ScreenFade::Colour::Black, 0.0f);

    CEventMan::GetInstance().Load(GetScene().m_Name.c_str());
    ScriptEventItem::GetInstance().Begin(0, "", {});
    m_bIsPaused = false;
    m_bNeedsSound = false;
    m_bHasPicture = false;
    m_TestJumps = 0;
    SetStep(Step::SceneComes);
}

void SceneViewTask::EndScene(const std::string& Result, bool HasPlayed)
{
    static constexpr float kSoundSeconds = 0.3f;

    m_Message = GetScene().m_Name + ": " + Result;
    capgras::Log("scene %s", m_Message.c_str());

    if (m_TestRun && !HasPlayed)
    {
        m_NotPlayed.push_back(m_Message);
    }

    ScriptSounds::GetInstance().StopSe(ScriptSounds::kSceneSlot, kSoundSeconds);

    if (m_Step == Step::SceneComes || m_Step == Step::Plays)
    {
        CEventMan::GetInstance().Release(0);
        ScriptEventItem::GetInstance().Clear();
    }

    m_Level.SetFreeCamera(false);
    m_Level.SetHeld(true);
    SetStep(Step::List);
}

// ---- While it plays ---------------------------------------------------------------------------------------------------------------------

void SceneViewTask::SetPaused(bool IsPaused)
{
    CEventMan& Scenes = CEventMan::GetInstance();
    m_bIsPaused = IsPaused;
    m_Level.SetHeld(IsPaused);

    if (!IsPaused && std::exchange(m_bNeedsSound, false))
    {
        Scenes.RestartSound();
    }
    else
    {
        Scenes.SetSoundPaused(IsPaused);
    }
}

void SceneViewTask::GoTo(double Seconds)
{
    static constexpr float kStep = 1.0f / 30.0f;

    CEventMan& Scenes = CEventMan::GetInstance();
    const std::vector<EventBlock>& Cuts = Scenes.GetText().m_Cuts;
    const double Wanted = std::max(Seconds, 0.0);
    int32_t Cut = 0;

    while (Cut + 1 < static_cast<int32_t>(Cuts.size()) && Cuts[Cut + 1].m_Beginning <= Wanted)
    {
        ++Cut;
    }

    Scenes.GoToCut(Cut);

    // One step at least, for the picture.
    do
    {
        m_Level.AdvanceGame(kStep);
    } while (Scenes.IsRunning() && Scenes.GetSceneTime() + kStep <= Wanted);

    m_bNeedsSound = m_bIsPaused;

    if (!m_bIsPaused)
    {
        Scenes.RestartSound();
    }
}

/** @brief Back to the beginning of this cut, or if that has just been to the one before. */
void SceneViewTask::GoToNeighbour(int32_t Cuts)
{
    static constexpr double kJustBegun = 1.0; // seconds

    const CEventMan& Scenes = CEventMan::GetInstance();
    const std::vector<EventBlock>& All = Scenes.GetText().m_Cuts;
    const int32_t Now = Scenes.GetCut();
    const bool HasJustBegun = Scenes.GetSceneTime() - All[Now].m_Beginning < kJustBegun;
    const int32_t Next = Cuts > 0 ? Now + 1 : HasJustBegun ? std::max(Now - 1, 0) : Now;

    if (Next < static_cast<int32_t>(All.size()))
    {
        GoTo(All[Next].m_Beginning);
    }
}

void SceneViewTask::UpdatePlaying(void)
{
    static constexpr double kSeekSeconds = 5.0;
    static constexpr double kLeftAtEnd = 1.0; // so that going on does not end the scene

    CEventMan& Scenes = CEventMan::GetInstance();

    if (!ScriptEventItem::GetInstance().IsWaiting())
    {
        char Result[64];
        snprintf(Result, sizeof(Result), "played to its end, %zu cuts, %.1f s", GetScene().m_CutCount, GetScene().m_Seconds);
        EndScene(Result, true);
        return;
    }

    if (m_TestRun)
    {
        AdvanceTest();
        return;
    }

    const tp::hid::Keyboard& Keys = m_Input.GetKeyboard();
    const MenuInput& Input = m_Input.GetMenuInput();

    // Behind its end the last picture stays for a few frames, in which nothing can be asked for any more.
    if (!Input.m_bIsActive || !Scenes.IsRunning())
    {
        return;
    }

    const auto IsPressed = [&Keys, Pad = m_Input.GetPad().GetPressed()](KeyCode Key, uint32_t Button)
    { return Keys.IsPressed(Key) || (Pad & Button) != 0; };

    if (IsPressed(KeyCode::Escape, tp::hid::PAD_B | tp::hid::PAD_START))
    {
        char Result[64];
        snprintf(Result, sizeof(Result), "left after %.1f s", Scenes.GetSceneTime());
        EndScene(Result, true);
        return;
    }

    if (IsPressed(KeyCode::Space, tp::hid::PAD_A))
    {
        SetPaused(!m_bIsPaused);
    }

    if (IsPressed(tp::hid::GetLetterKey('r'), tp::hid::PAD_Y))
    {
        GoTo(0.0);
    }
    else if (IsPressed(KeyCode::Left, tp::hid::PAD_LEFT))
    {
        GoTo(Scenes.GetSceneTime() - kSeekSeconds);
    }
    else if (IsPressed(KeyCode::Right, tp::hid::PAD_RIGHT))
    {
        const double End = Scenes.GetText().m_Length - kLeftAtEnd;
        const double Now = Scenes.GetSceneTime();

        if (Now < End)
        {
            GoTo(std::min(Now + kSeekSeconds, End));
        }
    }
    else if (IsPressed(KeyCode::Up, tp::hid::PAD_UP))
    {
        GoToNeighbour(1);
    }
    else if (IsPressed(KeyCode::Down, tp::hid::PAD_DOWN))
    {
        GoToNeighbour(-1);
    }

    if (IsPressed(KeyCode::F, tp::hid::PAD_X))
    {
        m_Level.SetFreeCamera(!m_Level.HasFreeCamera());
    }

    if (IsPressed(tp::hid::GetLetterKey('t'), tp::hid::PAD_LEFT_SHOULDER))
    {
        m_bShowsCaptions = !m_bShowsCaptions;
        GameWindows::GetInstance().SetCaptionsShown(m_bShowsCaptions);
    }

    if (IsPressed(tp::hid::GetLetterKey('h'), tp::hid::PAD_RIGHT_SHOULDER))
    {
        m_bShowsKeys = !m_bShowsKeys;
    }
}

// ---- The test run -----------------------------------------------------------------------------------------------------------------------

/** @brief Those of one map after another, so that each map comes once. */
void SceneViewTask::BeginNextTest(void)
{
    const std::vector<SceneEntry>& Scenes = m_Scenes.GetScenes();

    if (m_TestOrder.empty())
    {
        for (size_t Index = 0; Index < Scenes.size(); ++Index)
        {
            m_TestOrder.push_back(Index);
        }

        std::ranges::stable_sort(m_TestOrder, {}, [&Scenes](size_t Index) { return Scenes[Index].m_Phase; });

        const auto First = std::ranges::find(m_TestOrder, m_TestRun->m_First, [&Scenes](size_t Index) { return Scenes[Index].m_Folder; });
        m_NextTest = First != m_TestOrder.end() ? static_cast<size_t>(First - m_TestOrder.begin()) : 0;
    }

    if (m_bIsDone)
    {
        return; // a few frames may still follow
    }

    if (m_NextTest == m_TestOrder.size())
    {
        LogTest();
        m_bIsDone = true;
        return;
    }

    Choose(m_TestOrder[m_NextTest++]);
}

void SceneViewTask::LogTest(void) const
{
    capgras::Log("test of the scenes: %zu, of which %zu were not played", m_TestOrder.size(), m_NotPlayed.size());

    for (const std::string& Result : m_NotPlayed)
    {
        capgras::Log("not played: %s", Result.c_str());
    }
}

void SceneViewTask::AdvanceTest(void)
{
    static constexpr int32_t kUnseenSteps = 3; // for each frame with a picture
    static constexpr float kStep = 1.0f / 30.0f;

    if (m_Step == Step::List)
    {
        BeginNextTest();
        return;
    }

    CEventMan& Scenes = CEventMan::GetInstance();
    const float End = m_TestRun->m_Seconds > 0.0f ? std::min(m_TestRun->m_Seconds, GetScene().m_Seconds) : GetScene().m_Seconds;

    // With a sound as its clock it takes the time that it takes.
    for (int32_t Index = 0; Index < kUnseenSteps && Scenes.IsRunning() && !TaskSound::GetInstance().IsRunning(); ++Index)
    {
        m_Level.AdvanceGame(kStep);
    }

    if (!m_bHasPicture && Scenes.GetSceneTime() >= End / 2.0f)
    {
        m_bHasPicture = true;
        m_NameForPicture = GetScene().m_Name;
    }

    if (m_TestRun->m_Seconds <= 0.0f || !Scenes.IsRunning() || (m_TestJumps == 0 && Scenes.GetSceneTime() < End))
    {
        return;
    }

    // One jump a frame, so that each has its picture.
    const std::vector<EventBlock>& Cuts = Scenes.GetText().m_Cuts;
    const size_t Goals[] = { Cuts.size() - 1, Cuts.size() / 2, 0 };

    if (m_TestJumps < static_cast<int32_t>(std::size(Goals)))
    {
        GoTo(Cuts[Goals[m_TestJumps++]].m_Beginning);
    }
    else
    {
        char Result[64];
        snprintf(Result, sizeof(Result), "played for %.1f s of %.1f, with %d jumps", End, GetScene().m_Seconds, m_TestJumps);
        EndScene(Result, true);
    }
}

// ---- The picture ------------------------------------------------------------------------------------------------------------------------

void SceneViewTask::AddLine(const std::string& Text, float Left, float Top, uint8_t Size, const Color& Tint, TextAlignX Align)
{
    tp::tanda::TextSource Style = {};
    std::copy(Tint.begin(), Tint.end(), Style.m_Color);
    Style.m_ScaleX = 1.0f;
    Style.m_ScaleY = 1.0f;
    Style.m_Size = Size;
    Style.m_AlignX = Align;
    m_Renderer.AddText(Text, Style, *m_pFont, *m_Packs[Pack_Font], { Left, Top });
}

void SceneViewTask::AddList(void)
{
    static constexpr float kBarLeft = 1812.0f;
    static constexpr float kBarWidth = 4.0f;
    static constexpr float kMargin = 8.0f; // of the chosen row
    static constexpr std::array<float, 4> kBehind = { 0.03f, 0.03f, 0.03f, 0.88f };
    static constexpr std::array<float, 4> kChosen = { 0.86f, 0.84f, 0.78f, 1.0f };
    static constexpr std::array<float, 4> kBar = { 0.55f, 0.54f, 0.50f, 1.0f };

    const std::vector<SceneEntry>& Scenes = m_Scenes.GetScenes();
    const size_t First = GetFirstRow();
    m_Renderer.AddRectangle({ 0.0f, 0.0f }, kCanvas, kBehind);
    AddLine("Scenes", kLeft, kHeadingLine, kHeadingSize, kPaper);
    AddLine(m_Filter.empty() ? "type to filter" : "with \"" + m_Filter + "\" in the name", kPhaseLeft, kHeadingLine, kRowSize,
            m_Filter.empty() ? kGrey : kPaper);
    AddLine(std::to_string(m_Shown.empty() ? 0 : m_Selected + 1) + " of " + std::to_string(m_Shown.size()), kRight, kHeadingLine, kRowSize,
            kGrey, TextAlignX::Right);

    for (size_t Row = 0; Row < kRows && First + Row < m_Shown.size(); ++Row)
    {
        const SceneEntry& Scene = Scenes[m_Shown[First + Row]];
        const bool IsChosen = First + Row == m_Selected;
        const float Line = GetRowTop(Row) + kLettersInRow;
        const Color& Main = IsChosen ? kDark : Scene.IsPlayable() ? kPaper : kGrey;
        const Color& Other = IsChosen ? kDark : kGrey;
        std::string State = Scene.GetState();

        if (IsChosen)
        {
            m_Renderer.AddRectangle({ kLeft - kMargin, GetRowTop(Row) }, { kRight, GetRowTop(Row + 1) }, kChosen);
        }

        if (State.size() > kLongestState)
        {
            State = State.substr(0, kLongestState) + " ...";
        }

        AddLine(Scene.m_Name, kLeft, Line, kRowSize, Main);
        AddLine((Scene.m_bIsPhaseGuessed ? "? " : "") + Scene.m_Phase, kPhaseLeft, Line, kRowSize, Other);
        AddLine(Scene.m_CutCount > 0 ? GetTime(Scene.m_Seconds) : "", kLengthRight, Line, kRowSize, Other, TextAlignX::Right);
        AddLine(State, kStateLeft, Line, kRowSize, Scene.IsPlayable() || IsChosen ? Other : kWarning);
    }

    if (m_Shown.size() > kRows)
    {
        const float Height = static_cast<float>(kRows) * kRowHeight / static_cast<float>(m_Shown.size());
        const float Top = kListTop + static_cast<float>(First) * Height;
        m_Renderer.AddRectangle({ kBarLeft, Top }, { kBarLeft + kBarWidth, Top + static_cast<float>(kRows) * Height }, kBar);
    }

    // What became of the last one, until another is chosen; then all that would not fit into its row.
    const std::string Whole = m_Selected < m_Shown.size() ? Scenes[m_Shown[m_Selected]].GetState() : "";
    AddLine(!m_Message.empty() ? m_Message : Whole.size() > kLongestState ? Whole : "", kLeft, kMessageLine, kRowSize, kPaper);
    AddLine(m_Input.IsPadInUse() ? "Up, Down: choose    Left, Right: a page    A: play    B: close"
                                 : "Up, Down, wheel: choose    Page Up, Page Down: a page    Enter, click: play    Esc: close",
            kLeft, kKeysLine, kKeysSize, kGrey);
}

void SceneViewTask::AddWaiting(void)
{
    static constexpr std::array<float, 4> kBlack = { 0.0f, 0.0f, 0.0f, 1.0f };
    static constexpr float kMiddle = 540.0f;

    // The map's own loading screen is there while that comes.
    if (LoadingScreen::GetInstance().IsVisible())
    {
        return;
    }

    m_Renderer.AddRectangle({ 0.0f, 0.0f }, kCanvas, kBlack);

    if (m_Step == Step::ListComes)
    {
        const size_t Done = m_Scenes.GetFileCount() - m_Scenes.GetFilesLeft();
        const std::string Text = "Looking through the scenes: " + std::to_string(Done) + " of " + std::to_string(m_Scenes.GetFileCount());
        AddLine(Text, kCanvas.m_X / 2.0f, kMiddle, kRowSize, kGrey, TextAlignX::Center);
    }
}

void SceneViewTask::AddKeys(void)
{
    static constexpr std::array<float, 4> kBehind = { 0.0f, 0.0f, 0.0f, 0.55f };
    static constexpr float kStripTop = 1016.0f;

    if (!m_bShowsKeys || m_TestRun)
    {
        return;
    }

    const CEventMan& Scenes = CEventMan::GetInstance();
    const bool HasPad = m_Input.IsPadInUse();
    const bool IsFree = m_Level.HasFreeCamera();
    const std::string Cut = std::to_string(Scenes.GetCut() + 1) + "/" + std::to_string(GetScene().m_CutCount);
    const std::string Time = GetTime(Scenes.GetSceneTime()) + " / " + GetTime(GetScene().m_Seconds);

    // For the scene's camera and for the one that flies, on the keyboard and on a pad.
    static constexpr const char* kKeys[2][2] = {
        { "Space: pause    Left, Right: 5 s    Up, Down: cut    R: again    F: free camera    T: texts    H: hide    Esc: list",
          "W A S D, Q, E, mouse, Shift: fly    Wheel: zoom    C: level    F: the scene's camera    Space: pause    Esc: list" },
        { "A: pause    Left, Right: 5 s    Up, Down: cut    Y: again    X: free camera    LB: texts    RB: hide    B: list",
          "Sticks, triggers: fly    L3: level    X: the scene's camera    A: pause    Left, Right: 5 s    Up, Down: cut    B: list" },
    };

    const char* const pKeys = kKeys[HasPad ? 1 : 0][IsFree ? 1 : 0];
    m_Renderer.AddRectangle({ 0.0f, kStripTop }, kCanvas, kBehind);
    AddLine(pKeys, kLeft, kKeysLine, kKeysSize, kPaper);
    AddLine((m_bIsPaused ? "paused    " : "") + Cut + "    " + Time, kRight, kKeysLine, kKeysSize, kPaper, TextAlignX::Right);
}

void SceneViewTask::OnDrawUpdate(const tp::fwk::FrameInfo& Frame)
{
    static constexpr float kBlack[4] = { 0.0f, 0.0f, 0.0f, 1.0f };

    if (m_bHasFailed || m_pFont == nullptr)
    {
        return;
    }

    GxRenderSystem& Graphics = GxRenderSystem::GetInstance();
    const tp::rhi::SwapchainDesc& Window = Graphics.GetSwapchain().GetDesc();
    const D3D11_VIEWPORT Viewport = { 0.0f, 0.0f, static_cast<float>(Window.m_Width), static_cast<float>(Window.m_Height), 0.0f, 1.0f };
    tp::rhi::CommandList& List = *m_Lists[Frame.m_Index % kFramesInFlight];
    const bool IsAlone = !m_Level.HasPicture() && !LoadingScreen::GetInstance().IsVisible();

    m_Renderer.BeginFrame(Frame.m_Index);

    switch (m_Step)
    {
    case Step::List:
        AddList();
        break;
    case Step::Plays:
        AddKeys();
        break;
    default:
        AddWaiting();
        break;
    }

    List.Reset();
    tp::gx::GxCentral::GetInstance().RecordInitCommands(List);
    m_Renderer.RecordUploads(List);

    if (IsAlone)
    {
        List.ClearTarget(Graphics.GetLinearBackBufferTargets(), kBlack); // there is no map behind it
    }

    List.BeginRenderPass(Graphics.GetLinearBackBufferTargets());
    List.SetViewports({ &Viewport, 1 });
    m_Renderer.Record(List, kCanvas);
    List.EndRenderPass();

    Graphics.GetDevice().ExecuteCommandList(List);
    m_DrawnFrames += m_Step == Step::ListComes ? 0 : 1;
}
