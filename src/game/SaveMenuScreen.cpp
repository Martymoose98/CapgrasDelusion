#include "game/SaveMenuScreen.h"

#include <algorithm>
#include <cstdio>
#include <iterator>
#include <utility>

#include "capgras/Log.h"
#include "game/FlagPoints.h"
#include "game/GameProgress.h"
#include "game/GameSaveDataManager.h"
#include "game/TaskSound.h"
#include "libtp/fwk/ResourceManager.h"
#include "libtp/gx/GxCentral.h"
#include "libtp/gx/GxRenderSystem.h"

using tp::fwk::tanda::RenderProcessDefault;
using tp::gx::GxRenderSystem;
using tp::tanda::CompositionNode;
using tp::tanda::NodeBase;

static constexpr tp::tanda::Vector2 kCanvasSize = { 1920.0f, 1080.0f };
static constexpr int32_t kRowCount = SaveloadMenuRootSequence::kRowCount;

// The files and layers, from the widgets' parameters.
static constexpr const char* kFileName = "saveload.tanda";
static constexpr const char* kComposition = "saveload";
static constexpr const char* kBackFileName = "back.tanda";
static constexpr const char* kBackComposition = "menu_back";
static constexpr const char* kBookFileName = "menu.tanda";
static constexpr const char* kBookComposition = "base";
static constexpr const char* kBookPageLayer = "book_category"; // with a mark for each of the pause menu's pages, or without
static constexpr const char* kMenuLayer = "menu_saveload";
static constexpr const char* kTitleLayer = "title_txt"; // TITLE_TXT, a text in a composition of this name
static constexpr const char* kTextLayer = "txt";
static constexpr const char* kDifficultyHeadingLayer = "difficulty_title_txt";
static constexpr const char* kDifficultyLayer = "difficulty_txt";
static constexpr const char* kUnusedLayers[] = { "menu_select_btn", "line_02", "line_01" };
static constexpr const char* kRowLayers[kRowCount] = { "save_data_01", "save_data_02", "save_data_03" };
static constexpr const char* kDetailLayer = "save_data_detail";
static constexpr const char* kOtherDetailLayer = "save_data_special_detail"; // for the other three files
static constexpr const char* kNumberLayers[kRowCount] = { "number_no1", "number_no2", "number_no3" };
static constexpr const char* kDisabledNumberLayers[kRowCount] = { "number_no1_disabled", "number_no2_disabled", "number_no3_disabled" };
static constexpr const char* kDigitLayers[kRowCount] = { "no01", "no02", "no03" };
static constexpr const char* kPaperLayers[kRowCount] = { "clear_icon_paper_01", "clear_icon_paper_02", "clear_icon_paper_03" };
static constexpr const char* kMarkLayer = "decision_line_ll";
static constexpr const char* kDisabledMarkLayer = "decision_line_ll_disabled";

/** @brief The texts, of those that all maps share. In 0x1404BC1C0 and 0x1404BD020 (read). */
enum MenuText : int32_t
{
    MenuText_Level = 1110000,
    MenuText_Date = 1110100,
    MenuText_PlayTime = 1110200,
    MenuText_Place = 1110300,
    MenuText_Save = 1111000,
    MenuText_Load = 1111100,
    MenuText_Difficulty = 1111500,
    MenuText_EmptyFile = 1112000,
    MenuText_FirstDifficulty = 1510000, // easy, and one more for every hundred
};

static void HideLayer(const CompositionNode& Owner, const char* Layer)
{
    if (NodeBase* const pNode = Owner.Find(Layer))
    {
        pNode->SetVisible(false);
    }
}

static void SetLayerShown(const CompositionNode& Owner, const char* Layer, bool IsShown)
{
    if (NodeBase* const pNode = Owner.Find(Layer))
    {
        pNode->SetVisible(IsShown);
    }
}

SaveMenuScreen::SaveMenuScreen(const InputManager& Input)
    : m_Input(Input), m_MessageWidget([](InfoWindowSound Sound) { TaskSound::GetInstance().PlaySe(static_cast<uint32_t>(Sound)); }),
      m_Message(m_MessageWidget)
{
}

void SaveMenuScreen::SetPurpose(Mode Purpose, int32_t SavePoint, bool IsAfterEndingD) noexcept
{
    m_Mode = Purpose;
    m_SavePoint = SavePoint;
    m_bIsAfterEndingD = IsAfterEndingD;
}

/** @brief Called every frame until the files are there. */
bool SaveMenuScreen::OnInitialize(State)
{
    static constexpr int32_t kToldFlag = 500;       // 0x1404B9320, of the new version's flags: the player knows of the other three files
    static constexpr int32_t kOtherFilesFlag = 503; // and this game is saved in one of them

    if (!m_Packs[Pack_Picture])
    {
        const char* const Names[Pack_Count] = { kPackName,
                                                kBackPackName,
                                                kBookPackName,
                                                RenderProcessDefault::kShaderPackName,
                                                GetFontPackName(m_Font.m_Language),
                                                CTextDataMan::kCommonPackName,
                                                InfoWindowTexts::kPackName,
                                                WindowInfoWidget::kPackName,
                                                WindowInfoWidget::kSelectPackName,
                                                WindowInfoWidget::kMarkPackName };

        std::transform(std::begin(Names), std::end(Names), m_Packs.begin(),
                       [](const char* pName) { return tp::fwk::ResourceManager::GetInstance().Load(pName); });
        FlagPoints::GetInstance().LoadFiles();
        m_DoneSlot = SaveloadMenuRootSequence::kNoSlot;
    }

    if (std::any_of(m_Packs.begin(), m_Packs.end(), [](const auto& Pack) { return Pack->IsLoading(); }) ||
        FlagPoints::GetInstance().IsLoading())
    {
        return false;
    }

    FlagPoints::GetInstance().TakeFiles();
    GameProgress& Progress = GameProgress::GetInstance();
    const GameSaveDataManager& Saves = GameSaveDataManager::GetInstance();
    bool HasOtherFiles = Progress.IsFlagOn(GameProgress::Set::Snow, kOtherFilesFlag);

    for (int32_t Row = 0; Row < kRowCount && m_Mode == Mode::Load; ++Row)
    {
        HasOtherFiles |= Saves.HasSlot(GameSaveDataManager::kFirstOtherSlot + Row);
    }

    HasOtherFiles = HasOtherFiles && !m_bIsAfterEndingD; // the first three again: 0x1404B9478 (read)

    SaveloadMenuRootSequence::Files Shown;
    Shown.m_bIsAfterEndingD = m_bIsAfterEndingD;
    Shown.m_FirstSlot = HasOtherFiles ? GameSaveDataManager::kFirstOtherSlot : 0;
    Shown.m_bAreNewToPlayer = HasOtherFiles && !Progress.IsFlagOn(GameProgress::Set::Snow, kToldFlag);
    m_bHasFailed = !CreatePicture();

    if (m_bHasFailed)
    {
        capgras::Log("the menu of the save files cannot be shown");
        return true;
    }

    for (const CompositionNode* const pRow : m_Rows)
    {
        HideLayer(*pRow, HasOtherFiles ? kDetailLayer : kOtherDetailLayer);
    }

    if (Shown.m_bAreNewToPlayer)
    {
        Progress.SetFlag(GameProgress::Set::Snow, kToldFlag, true);
    }

    if (m_bFadesOut)
    {
        BeginFading();
    }
    else
    {
        m_Sequence = std::make_unique<SaveloadMenuRootSequence>(*this, m_Mode, Shown);
        m_Sequence->Start();
    }

    m_Root->PlayMarker("open", true);
    m_Back->PlayMarker("open", true);
    m_Book->PlayMarker("down_open", true); // the lower half of the page (+0x80 of the widget)

    return true;
}

// ---- A scene ---------------------------------------------------------------------------------------------------------------------

/** @brief 0x1404740E0 (read). */
void SaveMenuScreen::BeginFading(void)
{
    static constexpr float kFirstWait = 0.5f; // seconds

    for (int32_t Row = 0; Row < kRowCount; ++Row)
    {
        ShowRow(Row, GetFile(Row));
        SetRowLook(Row, false, true);
    }

    m_FadeStep = FadeStep::Wait;
    m_FadeRow = kRowCount;
    m_FadeSeconds = kFirstWait;
    PlaySe(SaveMenuSound::Open);
}

/** @brief 0x140474690 (read): from the last file to the first. The noise over the picture (event_flash_performance) is not built. */
void SaveMenuScreen::UpdateFading(float DeltaSeconds)
{
    static constexpr float kFadeSeconds = 2.0f;
    static constexpr float kSecondSoundAt = 0.6f; // before the end of that
    static constexpr float kPauseSeconds = 0.2f;
    static constexpr float kLastPauseSeconds = 0.1f;
    static constexpr float kRestSeconds = 1.5f;

    TaskSound& Sounds = TaskSound::GetInstance();
    m_FadeSeconds -= DeltaSeconds;

    if (m_FadeStep == FadeStep::Fades && m_FadeSeconds <= kSecondSoundAt && !std::exchange(m_bHasMarked, true))
    {
        Sounds.PlaySe("se_core_sys_disap_mark");
    }

    if (m_FadeStep == FadeStep::Closes)
    {
        m_FadeStep = IsGone() ? FadeStep::Gone : FadeStep::Closes;
        return;
    }

    if (m_FadeSeconds >= 0.0f || m_FadeStep == FadeStep::Gone)
    {
        return;
    }

    switch (m_FadeStep)
    {
    case FadeStep::Wait:
        m_Root->FindComposition(kMenuLayer)->PlayMarker("delete", true); // the lines and headings go meanwhile
        [[fallthrough]];

    case FadeStep::Pause:
    {
        if (m_FadeRow == 0)
        {
            Sounds.PlaySe("se_core_sys_disap_title");
            m_FadeStep = FadeStep::Rest;
            m_FadeSeconds = kRestSeconds;
            break;
        }

        CompositionNode* const pDetail = m_Rows[--m_FadeRow]->FindComposition(kDetailLayer);

        for (const char* const pPaperLayer : kPaperLayers)
        {
            if (CompositionNode* const pPaper = pDetail->FindComposition(pPaperLayer); pPaper != nullptr && pPaper->IsVisible())
            {
                pPaper->PlayMarker("delete", true);
            }
        }

        pDetail->PlayMarker("delete", true);
        Sounds.PlaySe("se_core_sys_disap_title");
        m_bHasMarked = false;
        m_FadeStep = FadeStep::Fades;
        m_FadeSeconds = kFadeSeconds;
        break;
    }

    case FadeStep::Fades:
        m_Rows[m_FadeRow]->SetVisible(false);
        m_FadeStep = FadeStep::Pause;
        m_FadeSeconds = m_FadeRow > 0 ? kPauseSeconds : kLastPauseSeconds;
        break;

    case FadeStep::Rest:
        Sounds.PlaySe("se_core_sys_dend_wsh");
        Close();
        m_FadeStep = FadeStep::Closes;
        break;

    default:
        break;
    }
}

bool SaveMenuScreen::CreatePicture(void)
{
    static constexpr uint32_t kListMemorySize = 0x100000;

    tp::rhi::Device& Device = GxRenderSystem::GetInstance().GetDevice();
    const bool HasAll = std::all_of(m_Packs.begin(), m_Packs.end(), [](const auto& Pack) { return Pack->IsReady(); });

    if (!HasAll || !m_Renderer.Initialize(Device, *m_Packs[Pack_Shaders]) ||
        !m_Texts.Load(*m_Packs[Pack_Texts], CTextDataMan::kCommonFileName, m_Font.m_Language) ||
        !m_WindowTexts.Load(*m_Packs[Pack_WindowTexts], m_Font.m_Language))
    {
        return false;
    }

    m_Font.m_pFont = tp::tanda::FindFont(*m_Packs[Pack_Font]);
    m_Font.m_pTextures = &*m_Packs[Pack_Font];

    m_Back = CompositionNode::Create(*m_Packs[Pack_Back], kBackFileName, kBackComposition);
    m_Book = CompositionNode::Create(*m_Packs[Pack_Book], kBookFileName, kBookComposition);
    m_Root = CompositionNode::Create(*m_Packs[Pack_Picture], kFileName, kComposition);
    CompositionNode* const pPage = m_Book ? m_Book->FindComposition(kBookPageLayer) : nullptr;
    CompositionNode* const pMenu = m_Root ? m_Root->FindComposition(kMenuLayer) : nullptr;

    if (!m_Back || pPage == nullptr || pMenu == nullptr)
    {
        return false;
    }

    // Without a marker a composition runs through all of them.
    pPage->PlayMarker("off");
    pMenu->PlayMarker("show");

    for (int32_t Row = 0; Row < kRowCount; ++Row)
    {
        m_Rows[Row] = pMenu->FindComposition(kRowLayers[Row]);

        for (const char* pDetailLayer : { kDetailLayer, kOtherDetailLayer })
        {
            CompositionNode* const pDetail = m_Rows[Row] != nullptr ? m_Rows[Row]->FindComposition(pDetailLayer) : nullptr;

            if (pDetail == nullptr)
            {
                return false;
            }

            pDetail->PlayMarker("show");

            for (const char* pPaperLayer : kPaperLayers)
            {
                if (CompositionNode* const pPaper = pDetail->FindComposition(pPaperLayer))
                {
                    pPaper->PlayMarker("show");
                }
            }
        }

        m_Rows[Row]->PlayMarker("normal");
    }

    for (const char* pLayer : kUnusedLayers)
    {
        HideLayer(*pMenu, pLayer);
    }

    ShowHeadings(*pMenu);

    WindowInfoWidget::Files Files;
    Files.m_pWindow = &*m_Packs[Pack_Window];
    Files.m_pSelect = &*m_Packs[Pack_Select];
    Files.m_pMark = &*m_Packs[Pack_Mark];
    Files.m_pFontTextures = m_Font.m_pTextures;
    Files.m_pFont = m_Font.m_pFont;
    m_MessageWidget.SetFiles(Files);

    for (tp::rhi::RefPtr<tp::rhi::CommandList>& List : m_Lists)
    {
        List = Device.CreateCommandList(kListMemorySize);
    }

    return true;
}

/** @brief 0x1404BC1C0 (read). */
void SaveMenuScreen::ShowHeadings(const CompositionNode& Menu) const
{
    static constexpr int32_t kNextDifficulty = 100;
    static constexpr uint32_t kDifficultyCount = 3;

    const SystemSaveData* const pSystem = GameSaveDataManager::GetInstance().GetSystemData();
    const uint32_t Difficulty = pSystem != nullptr ? pSystem->m_Difficulty : 1;

    if (const CompositionNode* const pTitle = Menu.FindComposition(kTitleLayer))
    {
        m_Font.SetText(*pTitle, kTextLayer, m_Texts.Get(m_Mode == Mode::Save ? MenuText_Save : MenuText_Load));
    }

    m_Font.SetText(Menu, kDifficultyHeadingLayer, m_Texts.Get(MenuText_Difficulty));

    if (Difficulty < kDifficultyCount)
    {
        const int32_t Text = MenuText_FirstDifficulty + static_cast<int32_t>(Difficulty) * kNextDifficulty;
        m_Font.SetText(Menu, kDifficultyLayer, m_Texts.Get(Text));
    }
}

bool SaveMenuScreen::OnFinalize(void)
{
    GxRenderSystem::GetInstance().GetDevice().WaitIdle(); // the last picture may still be drawn on the other thread

    for (tp::rhi::RefPtr<tp::rhi::CommandList>& List : m_Lists)
    {
        List.Reset();
    }

    m_Sequence.reset();
    m_MessageWidget.HideWindow();
    m_Rows = {};
    m_Root.reset();
    m_Book.reset();
    m_Back.reset();
    m_Renderer.Finalize();
    m_Packs = {};
    m_bHasFailed = false;

    return true;
}

const GameSaveData* SaveMenuScreen::GetFile(int32_t Slot) const
{
    return GameSaveDataManager::GetInstance().GetSlot(Slot);
}

bool SaveMenuScreen::IsFileValid(int32_t Slot) const
{
    return GameSaveDataManager::GetInstance().IsSlotValid(Slot);
}

bool SaveMenuScreen::Save(int32_t Slot)
{
    GameProgress& Progress = GameProgress::GetInstance();
    GameSaveDataManager& Saves = GameSaveDataManager::GetInstance();

    // 0x1403BD9B0 (read): the player gets all life back, and all magic power, which is not built.
    Progress.SetLife(Progress.GetMaxLife());
    Saves.StoreSlot(Slot, Progress.GetData(), m_SavePoint, static_cast<uint32_t>(m_Font.m_Language), GameSaveDate::GetNow());

    const GameSaveDataManager::WriteResult Result = Saves.Write();

    switch (Result)
    {
    case GameSaveDataManager::WriteResult::Written:
        capgras::Log("the game is saved as file %d, at the mail box %d", Slot + 1, m_SavePoint);
        break;
    case GameSaveDataManager::WriteResult::NoFolder:
        capgras::Log("the game is not saved: there is no folder for it");
        break;
    case GameSaveDataManager::WriteResult::GamesFolder:
        capgras::Log("the game is not saved: the folder is, or may be, the game's own, where nothing is ever written");
        break;
    case GameSaveDataManager::WriteResult::Failed:
        capgras::Log("the game is not saved: the file cannot be written");
        break;
    }

    m_DoneSlot = Result == GameSaveDataManager::WriteResult::Written ? Slot : m_DoneSlot;

    return Result == GameSaveDataManager::WriteResult::Written;
}

void SaveMenuScreen::Load(int32_t Slot)
{
    if (GameSaveDataManager::GetInstance().LoadSlot(Slot, GameProgress::GetInstance().GetData()))
    {
        const GameSaveData& Data = GameProgress::GetInstance().GetData();
        capgras::Log("the save file %d is loaded: %s, mail box %d", Slot + 1, Data.m_Phase, Data.m_Entrance);
        GameSaveDataManager::GetInstance().SetLastSlot(Slot);
        m_DoneSlot = Slot;
    }
}

/** @brief 0x1404BD020, 0x1404BCB00 (read). */
void SaveMenuScreen::ShowRow(int32_t Row, const GameSaveData* pFile)
{
    static constexpr int32_t kEndingFlags[] = { 918, 919, 920 };
    static constexpr const char* kEndingLayers[] = { "clear_a", "clear_b", "clear_c" };
    static constexpr size_t kMostLetters = 64;

    for (const char* pDetail : { kDetailLayer, kOtherDetailLayer })
    {
        const CompositionNode& Detail = *m_Rows[Row]->FindComposition(pDetail);

        const auto SetText = [this, &Detail](const char* Layer, const std::string& Text) { m_Font.SetText(Detail, Layer, Text); };
        const auto GetText = [this, pFile](MenuText Text) { return pFile != nullptr ? m_Texts.Get(Text) : std::string(); };

        SetText("data_title_txt_01", GetText(MenuText_Date));
        SetText("data_title_txt_02", GetText(MenuText_PlayTime));
        SetText("data_title_txt_03", GetText(MenuText_Place));

        bool HasEnding = false;

        for (int32_t Paper = 0; Paper < kRowCount; ++Paper)
        {
            const CompositionNode* const pPaper = Detail.FindComposition(kPaperLayers[Paper]);

            for (size_t Ending = 0; pPaper != nullptr && Ending < std::size(kEndingFlags); ++Ending)
            {
                static constexpr int32_t kWordBits = 64;
                const uint64_t Word = pFile != nullptr ? pFile->m_Flags[kEndingFlags[Ending] / kWordBits] : 0;
                const bool IsShown = Paper == Row && ((Word >> (kEndingFlags[Ending] % kWordBits)) & 1) != 0;
                SetLayerShown(*pPaper, kEndingLayers[Ending], IsShown);
                HasEnding |= IsShown;
            }

            SetLayerShown(Detail, kPaperLayers[Paper], Paper == Row && HasEnding);
        }

        if (pFile == nullptr)
        {
            SetText("player_name_txt", m_Texts.Get(MenuText_EmptyFile));
            SetText("level_txt", {});
            SetText("data_txt_01", {});
            SetText("data_txt_02", {});
            SetText("data_txt_03", {});
            continue;
        }

        const std::string Name(pFile->m_PlayerName, strnlen(pFile->m_PlayerName, sizeof(pFile->m_PlayerName)));
        const bool IsKaines = pDetail == kOtherDetailLayer && pFile->m_bIsKaineStory == 1; // 0x1403BBEF0
        char Text[kMostLetters] = {};
        sprintf_s(Text, " %2d", (IsKaines ? pFile->m_KaineLevel : pFile->m_Level[0]) + 1);

        SetText("player_name_txt", Name);
        SetText("level_txt", m_Texts.Get(MenuText_Level) + Text);
        SetText("data_txt_01", MakeDateText(pFile->m_Date, m_Font.m_Language));
        SetText("data_txt_02", MakePlayTimeText(pFile->m_PlaySeconds));

        std::string Place = FlagPoints::GetInstance().GetName(pFile->m_Entrance, m_Texts, Name);

        if (Place.empty())
        {
            Place = "SAVE_POINT_ID : " + std::to_string(pFile->m_Entrance); // retail's own words for one that is not in its table
        }

        SetText("data_txt_03", Place);
    }
}

/** @brief 0x1404BC350, 0x1404BC170 and 0x1404BCB00 (read). */
void SaveMenuScreen::SetRowLook(int32_t Row, bool IsChosen, bool IsUsable)
{
    m_Rows[Row]->PlayMarker(IsUsable ? "normal" : "disabled");

    for (const char* pDetail : { kDetailLayer, kOtherDetailLayer })
    {
        const CompositionNode& Detail = *m_Rows[Row]->FindComposition(pDetail);

        SetLayerShown(Detail, kMarkLayer, IsChosen && IsUsable);
        SetLayerShown(Detail, kDisabledMarkLayer, IsChosen && !IsUsable);

        if (CompositionNode* const pMark = Detail.FindComposition(kMarkLayer); pMark != nullptr && IsChosen)
        {
            pMark->PlayMarker("open", true);
        }

        for (int32_t Number = 0; Number < kRowCount; ++Number)
        {
            for (const bool IsForUsable : { true, false })
            {
                const char* const pLayer = IsForUsable ? kNumberLayers[Number] : kDisabledNumberLayers[Number];
                CompositionNode* const pNumber = Detail.FindComposition(pLayer);

                if (pNumber == nullptr)
                {
                    continue;
                }

                pNumber->SetVisible(Number == Row && IsForUsable == IsUsable);
                pNumber->PlayMarker(IsChosen ? "select" : "normal");

                for (int32_t Digit = 0; Digit < kRowCount; ++Digit)
                {
                    SetLayerShown(*pNumber, kDigitLayers[Digit], Digit == Row);
                }
            }
        }
    }
}

int32_t SaveMenuScreen::FindRowAt(float X, float Y) const
{
    const tp::tanda::Vector2 Point = { X * kCanvasSize.m_X, Y * kCanvasSize.m_Y };
    const auto Found = std::find_if(m_Rows.begin(), m_Rows.end(), [&Point](const CompositionNode* pRow) { return pRow->Contains(Point); });

    return Found != m_Rows.end() ? static_cast<int32_t>(Found - m_Rows.begin()) : SaveloadMenuRootSequence::kNoSlot;
}

void SaveMenuScreen::OpenMessage(SystemMessage Message)
{
    const SystemMessageText Text = GetSystemMessageText(Message);
    m_bIsMessageAnswered = Text.m_bIsAnswered;
    m_Message.Open(m_WindowTexts.Find(Text.m_Text).value_or(InfoWindowText()));
}

void SaveMenuScreen::PlaySe(SaveMenuSound Sound)
{
    TaskSound::GetInstance().PlaySe(static_cast<uint32_t>(Sound));
}

void SaveMenuScreen::Close(void)
{
    m_Root->PlayMarker("close");
    m_Book->PlayMarker("down_close");
    m_Back->PlayMarker("close");
}

bool SaveMenuScreen::IsGone(void) const
{
    return m_Root->IsAtMarker("hide");
}

bool SaveMenuScreen::IsListening(void) const noexcept
{
    return (m_Sequence != nullptr && m_Sequence->IsChoosing()) || (m_bIsMessageAnswered && m_Message.IsWaiting());
}

void SaveMenuScreen::OnUpdate(const tp::fwk::FrameInfo& Frame)
{
    if (m_bHasFailed || !m_Root)
    {
        return;
    }

    // The message is asked first: what closes it shall not count for the menu in the same frame.
    const bool WasOpen = m_Message.IsOpen();
    m_Message.Update(m_bIsMessageAnswered ? m_Input.GetMenuInput() : MenuInput(), Frame.m_DeltaSeconds);

    if (m_Sequence)
    {
        m_Sequence->Update(WasOpen ? MenuInput() : m_Input.GetMenuInput(), Frame.m_DeltaSeconds);
    }
    else
    {
        UpdateFading(Frame.m_DeltaSeconds);
    }

    m_Back->UpdateTree(Frame.m_DeltaSeconds);
    m_Book->UpdateTree(Frame.m_DeltaSeconds);
    m_Root->UpdateTree(Frame.m_DeltaSeconds);

    if (m_MessageWidget.GetRoot() != nullptr)
    {
        m_MessageWidget.GetRoot()->UpdateTree(Frame.m_DeltaSeconds);
    }
}

void SaveMenuScreen::OnDrawUpdate(const tp::fwk::FrameInfo& Frame)
{
    static constexpr float kBlack[4] = { 0.0f, 0.0f, 0.0f, 1.0f };

    if (m_bHasFailed || !m_Root)
    {
        return;
    }

    GxRenderSystem& Graphics = GxRenderSystem::GetInstance();
    const tp::rhi::SwapchainDesc& Window = Graphics.GetSwapchain().GetDesc();
    const D3D11_VIEWPORT Viewport = { 0.0f, 0.0f, static_cast<float>(Window.m_Width), static_cast<float>(Window.m_Height), 0.0f, 1.0f };
    tp::rhi::CommandList& List = *m_Lists[Frame.m_Index % kFramesInFlight];

    m_Renderer.BeginFrame(Frame.m_Index);
    m_Renderer.Add(*m_Back);
    m_Renderer.Add(*m_Book);
    m_Renderer.Add(*m_Root);

    if (m_MessageWidget.GetRoot() != nullptr)
    {
        m_Renderer.Add(*m_MessageWidget.GetRoot());
    }

    List.Reset();
    tp::gx::GxCentral::GetInstance().RecordInitCommands(List);
    m_Renderer.RecordUploads(List);

    if (m_Mode == Mode::Load)
    {
        List.ClearTarget(Graphics.GetLinearBackBufferTargets(), kBlack); // there is no map behind it
    }

    List.BeginRenderPass(Graphics.GetLinearBackBufferTargets());
    List.SetViewports({ &Viewport, 1 });
    m_Renderer.Record(List, kCanvasSize);
    List.EndRenderPass();

    Graphics.GetDevice().ExecuteCommandList(List);
    ++m_DrawnFrames;
}
