#include "game/OptionScreen.h"

#include <algorithm>
#include <cstdio>
#include <iterator>

#include "capgras/Log.h"
#include "game/GameProgress.h"
#include "game/SystemSettings.h"
#include "game/TaskSound.h"
#include "game/UIManager.h"
#include "libtp/fwk/ResourceManager.h"
#include "libtp/gx/GxCentral.h"
#include "libtp/gx/GxRenderSystem.h"

using tp::fwk::tanda::RenderProcessDefault;
using tp::gx::GxRenderSystem;
using tp::tanda::CompositionNode;
using tp::tanda::NodeBase;

static constexpr tp::tanda::Vector2 kCanvasSize = { 1920.0f, 1080.0f };

// The files and layers, from the widgets' parameters.
static constexpr const char* kFileName = "setting.tanda";
static constexpr const char* kBackFileName = "back.tanda";
static constexpr const char* kBookFileName = "menu.tanda";
static constexpr const char* kSettingRows = "select_txt_";
static constexpr const char* kGaugeLayer = "line_gauge";
static constexpr const char* kLanguageLayer = "language_txt";
static constexpr const char* kLanguagePictures[] = { "lan_01jp", "lan_02en", "lan_03fr", "lan_04de", "lan_05it",
                                                     "lan_06es", "lan_08cs", "lan_09ct", "lan_10ha" };

/** @brief Which of the lists in the file is for what. */
enum ListNumber : size_t
{
    ListNumber_First,
    ListNumber_Pages,
    ListNumber_Settings,
};

/** @brief What is different between the title's menu and the one from the home. */
struct OptionScreen::Look
{
    struct Place
    {
        const char* m_Page;      // the composition with the heading
        const char* m_List;      // in it
        const char* m_RowPrefix; // the rows, with two digits behind it
        const char* m_Heading;   // a text, or a composition with one
        const char* m_Marker;    // that brings the list
    };

    const char* m_Composition;
    const char* m_Back;
    const char* m_Help;     // the composition with the line below
    const char* m_RowMarker;
    const char* m_GaugeMarker;
    const char* m_LeftArrow;
    const char* m_RightArrow;
    const char* m_OtherLeftArrow; // of the other look, never seen
    const char* m_OtherRightArrow;
    const char* m_Cursor;
    const char* m_OtherCursor;
    Place m_Lists[3];
};

const OptionScreen::Look& OptionScreen::GetLook(bool IsFromHome) noexcept
{
    static constexpr const char* kList = "setting_select_scroll_list";

    static constexpr Look kTitle = { "system_option",
                                     "dark_back",
                                     "explanation_system",
                                     "system",
                                     "sys_",
                                     "arrow_outline_left",
                                     "arrow_outline_right",
                                     "arrow_black_left",
                                     "arrow_black_right",
                                     "decision_menu_line",
                                     "decision_talk_line",
                                     { { "setting", kList, kSettingRows, "title_w_txt_01", "open" },
                                       { "op_category", kList, kSettingRows, "title_w_txt_01", "cate_open" },
                                       { "op_list", kList, kSettingRows, "title_w_txt_01", "list_open" } } };

    static constexpr Look kHome = { "menu_setting",
                                    "menu_back",
                                    "explanation_book",
                                    "book",
                                    "book_",
                                    "arrow_black_left",
                                    "arrow_black_right",
                                    "arrow_outline_left",
                                    "arrow_outline_right",
                                    "decision_talk_line",
                                    "decision_menu_line",
                                    { { "menu_setting", "menu_select_list_01", "menu_select_txt_", "title_txt_01", "open" },
                                      { "menu_setting", "menu_select_list_01", "menu_select_txt_", "title_txt_01", "open" },
                                      { "menu_setting", kList, kSettingRows, "title_txt_02", "list_open" } } };

    return IsFromHome ? kHome : kTitle;
}

static void SetLayerShown(const CompositionNode& Owner, const char* Layer, bool IsShown)
{
    if (NodeBase* const pNode = Owner.Find(Layer))
    {
        pNode->SetVisible(IsShown);
    }
}

OptionScreen::OptionScreen(const InputManager& Input)
    : m_Input(Input), m_WindowWidget([](InfoWindowSound Sound) { TaskSound::GetInstance().PlaySe(static_cast<uint32_t>(Sound)); }),
      m_Window(m_WindowWidget)
{
}

// ---- Coming and going ------------------------------------------------------------------------------------------------------------

/** @brief What the lists go by. The flags of the weapons are those of 0x140493570 (read), whose meaning is inferred from what they show. */
static OptionProgress FindProgress(const SystemSaveData& Settings)
{
    static constexpr int32_t kSecondHalfFlag = 44;
    static constexpr int32_t kLaterFlag = 406; // bit 22 of the seventh word
    static constexpr uint32_t kFirstEndings = 0x7;

    GameProgress& Progress = GameProgress::GetInstance();
    OptionProgress Found;
    Found.m_bHasWeaponKinds =
        Progress.IsFlagOn(GameProgress::Set::Game, kSecondHalfFlag) || Progress.IsFlagOn(GameProgress::Set::Game, kLaterFlag);
    Found.m_bHasEnding = (Settings.m_Endings & kFirstEndings) != 0;

    return Found;
}

/** @brief Called every frame until the files are there. */
bool OptionScreen::OnInitialize(State)
{
    if (!m_Packs[Pack_Picture])
    {
        m_Font.m_Language = m_Language;

        const char* const Names[Pack_Count] = { kPackName,
                                                kBackPackName,
                                                kBookPackName,
                                                OptionSettingItemListParam::kPackName,
                                                RenderProcessDefault::kShaderPackName,
                                                GetFontPackName(m_Font.m_Language),
                                                CTextDataMan::kCommonPackName,
                                                InfoWindowTexts::kPackName,
                                                WindowInfoWidget::kPackName,
                                                WindowInfoWidget::kSelectPackName,
                                                WindowInfoWidget::kMarkPackName };

        std::transform(std::begin(Names), std::end(Names), m_Packs.begin(),
                       [](const char* pName) { return tp::fwk::ResourceManager::GetInstance().Load(pName); });
        HoldGame(m_bIsFromHome);
    }

    if (std::any_of(m_Packs.begin(), m_Packs.end(), [](const auto& Pack) { return Pack->IsLoading(); }))
    {
        return false;
    }

    m_bHasFailed = !CreatePicture();

    if (m_bHasFailed)
    {
        capgras::Log("the options cannot be shown");
        return true;
    }

    m_Back->PlayMarker("open", true);

    if (m_Book)
    {
        m_Book->PlayMarker("open", true);
    }

    m_Sequence = std::make_unique<OptionMenuRootSequence>(*this, m_bIsFromHome, FindProgress(GetSettings()));
    m_Sequence->Start();

    return true;
}

void OptionScreen::HoldGame(bool IsHeld)
{
    if (m_bHoldsGame != IsHeld)
    {
        m_bHoldsGame = IsHeld;
        UIManager::GetInstance().HoldGame(IsHeld);
    }
}

bool OptionScreen::FindList(const CompositionNode& Page, const char* ListLayer, const char* RowPrefix, List& Found) const
{
    static constexpr size_t kNameSize = 32;
    static constexpr int kLastRow = 10; // only while the list glides, which ours does not

    const CompositionNode* const pList = Page.FindComposition(ListLayer);
    Found.m_pPage = &Page;

    if (pList == nullptr)
    {
        return false;
    }

    char Name[kNameSize];

    for (size_t Row = 0; Row < kRows; ++Row)
    {
        snprintf(Name, sizeof(Name), "%s%02d", RowPrefix, static_cast<int>(Row) + 1);
        Found.m_Rows[Row] = pList->FindComposition(Name);

        if (Found.m_Rows[Row] == nullptr)
        {
            return false;
        }

        Found.m_Rows[Row]->PlayMarker(GetLook(m_bIsFromHome).m_RowMarker);
    }

    snprintf(Name, sizeof(Name), "%s%02d", RowPrefix, kLastRow);
    SetLayerShown(*pList, Name, false);

    return true;
}

bool OptionScreen::CreatePicture(void)
{
    static constexpr uint32_t kListMemorySize = 0x100000;
    static constexpr const char* kUnusedLayers[] = { "system_dialog_list", "menu_dialog_list", "arrow_outline_up", "arrow_outline_down",
                                                     "arrow_black_up",     "arrow_black_down" };
    static constexpr const char* kOtherPages[] = { "brightness", "key_config", "key_config_menu" };

    tp::rhi::Device& Device = GxRenderSystem::GetInstance().GetDevice();
    const bool HasAll = std::all_of(m_Packs.begin(), m_Packs.end(), [](const auto& Pack) { return Pack->IsReady(); });

    if (!HasAll || !m_Renderer.Initialize(Device, *m_Packs[Pack_Shaders]) ||
        !m_Texts.Load(*m_Packs[Pack_Texts], CTextDataMan::kCommonFileName, m_Font.m_Language) ||
        !m_WindowTexts.Load(*m_Packs[Pack_WindowTexts], m_Font.m_Language))
    {
        return false;
    }

    const Look& Chosen = GetLook(m_bIsFromHome);
    m_Font.m_pFont = tp::tanda::FindFont(*m_Packs[Pack_Font]);
    m_Font.m_pTextures = &*m_Packs[Pack_Font];
    m_Back = CompositionNode::Create(*m_Packs[Pack_Back], kBackFileName, Chosen.m_Back);
    m_Root = CompositionNode::Create(*m_Packs[Pack_Picture], kFileName, Chosen.m_Composition);
    m_Book = m_bIsFromHome ? CompositionNode::Create(*m_Packs[Pack_Book], kBookFileName, "base") : nullptr;

    if (!m_Back || !m_Root || (m_bIsFromHome && !m_Book))
    {
        return false;
    }

    for (const char* pLayer : kOtherPages)
    {
        SetLayerShown(*m_Root, pLayer, false);
    }

    if (CompositionNode* const pPage = m_Book ? m_Book->FindComposition("book_category") : nullptr)
    {
        pPage->PlayMarker("off");
    }

    for (size_t Number = 0; Number < m_Lists.size(); ++Number)
    {
        const Look::Place& Place = Chosen.m_Lists[Number];
        const CompositionNode* const pPage = m_Root->FindComposition(Place.m_Page);

        if (pPage == nullptr || !FindList(*pPage, Place.m_List, Place.m_RowPrefix, m_Lists[Number]))
        {
            return false;
        }

        for (const char* pLayer : kUnusedLayers)
        {
            SetLayerShown(*pPage, pLayer, false);
        }
    }

    if (CompositionNode* const pHelp = m_Root->FindComposition(Chosen.m_Help))
    {
        pHelp->PlayMarker("open", true);
    }

    WindowInfoWidget::Files Files;
    Files.m_pWindow = &*m_Packs[Pack_Window];
    Files.m_pSelect = &*m_Packs[Pack_Select];
    Files.m_pMark = &*m_Packs[Pack_Mark];
    Files.m_pFontTextures = m_Font.m_pTextures;
    Files.m_pFont = m_Font.m_pFont;
    m_WindowWidget.SetFiles(Files);

    for (tp::rhi::RefPtr<tp::rhi::CommandList>& List : m_CommandLists)
    {
        List = Device.CreateCommandList(kListMemorySize);
    }

    return true;
}

bool OptionScreen::OnFinalize(void)
{
    GxRenderSystem::GetInstance().GetDevice().WaitIdle(); // the last picture may still be drawn on the other thread

    for (tp::rhi::RefPtr<tp::rhi::CommandList>& List : m_CommandLists)
    {
        List.Reset();
    }

    HoldGame(false);
    m_Sequence.reset();
    m_Window.Reset();
    m_WindowWidget.HideWindow();
    m_Lists = {};
    m_Root.reset();
    m_Book.reset();
    m_Back.reset();
    m_Renderer.Finalize();
    m_Packs = {};
    m_SavingSeconds = 0.0f;
    m_ReportToOpen = 0;
    m_bHasFailed = false;

    return true;
}

void OptionScreen::Close(void)
{
    m_Root->PlayMarker("close");
    m_Back->PlayMarker("close");

    if (m_Book)
    {
        m_Book->PlayMarker("close");
    }
}

bool OptionScreen::IsGone(void) const
{
    return m_Root->IsAtMarker("hide");
}

// ---- What it shows ---------------------------------------------------------------------------------------------------------------

std::span<const OptionSettingItemListParam::Item> OptionScreen::GetList(const char* FileName) const
{
    const OptionSettingItemListParam* const pList = FindOptionList(*m_Packs[Pack_Lists], FileName);

    if (pList == nullptr)
    {
        capgras::Log("the options have no list %s", FileName);
        return {};
    }

    return pList->GetItems();
}

std::string OptionScreen::GetText(int32_t Number) const
{
    return Number > 0 ? m_Texts.Get(Number) : std::string();
}

/** @brief Where the home cannot change something it says so. 0x14048C950 (read). */
std::string OptionScreen::GetHelpText(const OptionRow& Row) const
{
    static constexpr int32_t kVoice = 30053300;
    static constexpr int32_t kVoiceInTitle = 30055700;
    static constexpr int32_t kText = 30053400;
    static constexpr int32_t kTextInTitle = 30055800;

    if (m_bIsFromHome)
    {
        return GetText(Row.m_HelpText);
    }

    return GetText(Row.m_HelpText == kVoice ? kVoiceInTitle : Row.m_HelpText == kText ? kTextInTitle : Row.m_HelpText);
}

/** @brief The heading of a page: the name of what was chosen before it. */
static int32_t GetHeading(const OptionView::Page& Shown) noexcept
{
    static constexpr int32_t kFirst = 6700000;
    static constexpr int32_t kPages = 30050000;
    static constexpr int32_t kHowToChange = 6700100;
    static constexpr int32_t kDifficulty = 6700400;

    if (Shown.m_bIsFirst)
    {
        return kFirst;
    }

    return Shown.m_Which == OptionPage::Settings ? kPages : Shown.m_Which == OptionPage::Difficulty ? kDifficulty : kHowToChange;
}

void OptionScreen::ShowPage(const Page& Shown)
{
    const Look& Chosen = GetLook(m_bIsFromHome);
    const size_t Number = Shown.m_bIsFirst ? ListNumber_First : Shown.m_Which == OptionPage::Settings ? ListNumber_Pages : ListNumber_Settings;
    const Look::Place& Place = Chosen.m_Lists[Number];
    const List& Rows = m_Lists[Number];

    for (size_t Row = 0; Row < kRows; ++Row)
    {
        const size_t Index = static_cast<size_t>(Shown.m_FirstRow) + Row;
        ShowRow(*Rows.m_Rows[Row], Index < Shown.m_Rows.size() ? &Shown.m_Rows[Index] : nullptr, Index == static_cast<size_t>(Shown.m_Chosen));
    }

    const std::string Heading = GetText(GetHeading(Shown));

    if (const CompositionNode* const pHeading = Rows.m_pPage->FindComposition(Place.m_Heading))
    {
        m_Font.SetText(*pHeading, "txt", Heading);
    }
    else
    {
        m_Font.SetText(*Rows.m_pPage, Place.m_Heading, Heading);
    }

    SetLayerShown(*Rows.m_pPage, "scroll_bar", Shown.m_Rows.size() > kRows);

    if (const CompositionNode* const pHelp = m_Root->FindComposition(Chosen.m_Help))
    {
        const bool HasRow = !Shown.m_Rows.empty();
        m_Font.SetText(*pHelp, "explanation_txt", HasRow ? GetHelpText(Shown.m_Rows[static_cast<size_t>(Shown.m_Chosen)]) : std::string());
    }

    if (m_ShownList != Number || !m_Sequence)
    {
        m_Root->PlayMarker(Place.m_Marker, true);
        m_ShownList = Number;
    }
}

void OptionScreen::ShowRow(CompositionNode& Place, const OptionRow* pRow, bool IsChosen) const
{
    static constexpr const char* kNeverShown[] = { "notice_icon_b", "notice_icon_w", "new_icon" };

    const Look& Chosen = GetLook(m_bIsFromHome);
    const bool IsThere = pRow != nullptr && pRow->m_Kind != OptionSettingItemListParam::Kind::Space;
    Place.SetVisible(IsThere);

    if (!IsThere)
    {
        return;
    }

    const bool IsIndented = pRow->m_bIsIndented;
    const std::string Name = GetText(pRow->m_NameText);
    m_Font.SetText(Place, "txt_01", !IsIndented ? Name : std::string());
    m_Font.SetText(Place, "ind_txt_01", IsIndented ? Name : std::string());
    SetLayerShown(Place, "line_01", !IsIndented);
    SetLayerShown(Place, "ind_line_01", IsIndented);

    const std::string Cursor = Chosen.m_Cursor;
    const std::string OtherCursor = Chosen.m_OtherCursor;
    SetLayerShown(Place, Cursor.c_str(), IsChosen && !IsIndented);
    SetLayerShown(Place, ("ind_" + Cursor).c_str(), IsChosen && IsIndented);
    SetLayerShown(Place, OtherCursor.c_str(), false);
    SetLayerShown(Place, ("ind_" + OtherCursor).c_str(), false);

    SetLayerShown(Place, Chosen.m_LeftArrow, IsChosen && pRow->m_bCanGoLeft);
    SetLayerShown(Place, Chosen.m_RightArrow, IsChosen && pRow->m_bCanGoRight);
    SetLayerShown(Place, Chosen.m_OtherLeftArrow, false);
    SetLayerShown(Place, Chosen.m_OtherRightArrow, false);
    SetLayerShown(Place, "check_icon", pRow->m_bIsMarked);

    for (const char* pLayer : kNeverShown)
    {
        SetLayerShown(Place, pLayer, false);
    }

    ShowValue(Place, *pRow);
}

/** @brief 0x1404A2900 for a bar, 0x1404A2CB0 for a language and 0x1404A3070 for a text (inferred from what 0x140496170 gives them). */
void OptionScreen::ShowValue(const CompositionNode& Place, const OptionRow& Row) const
{
    const bool HasValue = Row.m_pField != nullptr && Row.m_Kind != OptionSettingItemListParam::Kind::Button;
    const bool IsBar = HasValue && Row.m_pField->m_Form == OptionForm::Bar;
    const bool IsLanguage = HasValue && Row.m_pField->m_Form == OptionForm::Language;

    m_Font.SetText(Place, "txt_02", HasValue && !IsBar && !IsLanguage ? GetText(Row.m_Value) : std::string());
    SetLayerShown(Place, kGaugeLayer, IsBar);
    SetLayerShown(Place, "volume_icon_01", IsBar);
    SetLayerShown(Place, "volume_icon_02", IsBar);
    SetLayerShown(Place, kLanguageLayer, IsLanguage);

    if (IsBar)
    {
        Place.FindComposition(kGaugeLayer)->PlayMarker((GetLook(m_bIsFromHome).m_GaugeMarker + std::to_string(Row.m_Value)).c_str());
    }

    const CompositionNode* const pLanguage = IsLanguage ? Place.FindComposition(kLanguageLayer) : nullptr;

    for (size_t Picture = 0; pLanguage != nullptr && Picture < std::size(kLanguagePictures); ++Picture)
    {
        SetLayerShown(*pLanguage, kLanguagePictures[Picture], static_cast<int32_t>(Picture) == Row.m_Value);
    }
}

int32_t OptionScreen::FindRowAt(float X, float Y) const
{
    const tp::tanda::Vector2 Point = { X * kCanvasSize.m_X, Y * kCanvasSize.m_Y };
    const auto& Rows = m_Lists[m_ShownList].m_Rows;
    const auto Found = std::find_if(Rows.begin(), Rows.end(),
                                    [&Point](const CompositionNode* pRow) { return pRow->IsVisible() && pRow->Contains(Point); });

    return Found != Rows.end() ? static_cast<int32_t>(Found - Rows.begin()) : -1;
}

/** @brief Retail has two areas on each row for it, hit_left and hit_right, which share its right part. */
bool OptionScreen::IsRightHalf(float X, float) const
{
    static constexpr float kMiddleOfValue = 0.72f; // between the arrows, measured in the picture

    return X > kMiddleOfValue;
}

// ---- Windows and settings --------------------------------------------------------------------------------------------------------

void OptionScreen::OpenWindow(uint32_t Number)
{
    m_bHasSaidYes = false;
    m_Window.Open(m_WindowTexts.Find(Number).value_or(InfoWindowText()));
}

void OptionScreen::PlaySe(OptionSound Sound)
{
    TaskSound::GetInstance().PlaySe(static_cast<uint32_t>(Sound));
}

const SystemSaveData& OptionScreen::GetSettings(void) const
{
    return GameSaveDataManager::GetInstance().ChangeSettings(static_cast<uint32_t>(m_Language));
}

void OptionScreen::PreviewVolumes(const SystemSaveData& Settings)
{
    SystemSettings::GetInstance().ApplyVolumes(Settings);
}

/**
 * @brief 0x140495180 and the menu number 8, which writes the file: 0x1404BEB30 (read). It says "saving" for 0.75 seconds and then what came
 * of it.
 */
void OptionScreen::Store(const SystemSaveData& Settings)
{
    static constexpr float kSavingSeconds = 0.75f;
    static constexpr uint32_t kSaved = 2149;
    static constexpr uint32_t kFailed = 2182;

    GameSaveDataManager& Saves = GameSaveDataManager::GetInstance();
    SystemSaveData& Now = Saves.ChangeSettings(static_cast<uint32_t>(m_Language));
    const bool HasOtherLanguage = Now.m_TextLanguage != Settings.m_TextLanguage;

    Now = Settings;
    SystemSettings::GetInstance().Apply(Now);
    SystemSettings::GetInstance().ApplyDifficulty(Now);

    const GameSaveDataManager::WriteResult Written = Saves.Write();
    const bool IsWritten = Written == GameSaveDataManager::WriteResult::Written;
    capgras::Log(IsWritten ? "the settings are saved" : "the settings count, but they are not saved (%d)", static_cast<int>(Written));

    if (HasOtherLanguage)
    {
        SystemSettings::GetInstance().ApplyTextLanguage(Now);
    }

    m_SavingSeconds = kSavingSeconds;
    m_ReportToOpen = IsWritten ? kSaved : kFailed;
}

// ---- A frame ---------------------------------------------------------------------------------------------------------------------

void OptionScreen::OnUpdate(const tp::fwk::FrameInfo& Frame)
{
    if (m_bHasFailed || !m_Sequence)
    {
        return;
    }

    const bool WasOpen = IsWindowOpen();

    if (m_SavingSeconds > 0.0f)
    {
        m_SavingSeconds -= Frame.m_DeltaSeconds;
    }
    else if (m_ReportToOpen != 0)
    {
        OpenWindow(m_ReportToOpen);
        m_ReportToOpen = 0;
    }

    m_Window.Update(m_Input.GetMenuInput(), Frame.m_DeltaSeconds);
    m_bHasSaidYes |= m_Window.GetChoice() == 0;

    // What closes a window shall not count for the menu in the same frame.
    m_Sequence->Update(WasOpen ? MenuInput() : m_Input.GetMenuInput(), Frame.m_DeltaSeconds);

    for (CompositionNode* const pRoot : { m_Back.get(), m_Book.get(), m_Root.get(), m_WindowWidget.GetRoot() })
    {
        if (pRoot != nullptr)
        {
            pRoot->UpdateTree(Frame.m_DeltaSeconds);
        }
    }
}

void OptionScreen::OnDrawUpdate(const tp::fwk::FrameInfo& Frame)
{
    if (m_bHasFailed || !m_Root)
    {
        return;
    }

    GxRenderSystem& Graphics = GxRenderSystem::GetInstance();
    const tp::rhi::SwapchainDesc& Window = Graphics.GetSwapchain().GetDesc();
    const D3D11_VIEWPORT Viewport = { 0.0f, 0.0f, static_cast<float>(Window.m_Width), static_cast<float>(Window.m_Height), 0.0f, 1.0f };
    tp::rhi::CommandList& List = *m_CommandLists[Frame.m_Index % kFramesInFlight];

    m_Renderer.BeginFrame(Frame.m_Index);

    for (const CompositionNode* const pRoot : { m_Back.get(), m_Book.get(), m_Root.get(), m_WindowWidget.GetRoot() })
    {
        if (pRoot != nullptr)
        {
            m_Renderer.Add(*pRoot);
        }
    }

    List.Reset();
    tp::gx::GxCentral::GetInstance().RecordInitCommands(List);
    m_Renderer.RecordUploads(List);
    List.BeginRenderPass(Graphics.GetLinearBackBufferTargets());
    List.SetViewports({ &Viewport, 1 });
    m_Renderer.Record(List, kCanvasSize);
    List.EndRenderPass();

    Graphics.GetDevice().ExecuteCommandList(List);
    ++m_DrawnFrames;
}
