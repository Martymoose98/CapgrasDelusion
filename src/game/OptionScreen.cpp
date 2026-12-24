#include "game/OptionScreen.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <utility>

#include "capgras/Log.h"
#include "game/ButtonSigns.h"
#include "game/CTitleTask.h"
#include "game/GameProgress.h"
#include "game/MenuParts.h"
#include "game/StaffRollScreen.h"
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
static constexpr const char* kBackComposition = "menu_back";
static constexpr const char* kBookFileName = "menu.tanda";
static constexpr const char* kBookComposition = "base";
static constexpr const char* kSettingList = "setting_select_scroll_list";
static constexpr const char* kSettingRows = "select_txt_";
static constexpr const char* kHitList = "hit_select_scroll_list";
static constexpr const char* kHitRows = "hit_line_";
static constexpr const char* kGaugeLayer = "line_gauge";
static constexpr const char* kLanguageLayer = "language_txt";
static constexpr const char* kLanguagePictures[] = { "lan_01jp", "lan_02en", "lan_03fr", "lan_04de", "lan_05it",
                                                     "lan_06es", "lan_08cs", "lan_09ct", "lan_10ha" };

/** @brief 0x1400C0880 (read). */
static constexpr ButtonHelp::Entry kHelp[] = {
    { ButtonHelp::Button::UpDown, ButtonHelp::Words::Select },
    { ButtonHelp::Button::Decide, ButtonHelp::Words::Confirm },
    { ButtonHelp::Button::Back, ButtonHelp::Words::Back },
};

/** @brief Which of the lists in the file is for what. */
enum ListNumber : size_t
{
    ListNumber_First, // only from the title
    ListNumber_Pages,
    ListNumber_Settings,
    ListNumber_Keys, // behind the controls; from the title in the same place as the settings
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
        const char* m_Line;      // behind the chosen row; the other look has a layer of its own, which its marker makes transparent
    };

    const char* m_Composition;
    const char* m_Help; // the composition with the line below
    const char* m_RowMarker;
    const char* m_GaugeMarker;
    const char* m_LeftArrow;
    const char* m_RightArrow;
    const char* m_UpArrow;
    const char* m_DownArrow;
    const char* m_OtherScrollBase; // of the bar beside the list, for the other look
    const char* m_Grey;
    menu_parts::Part m_LinePart;
    menu_parts::Part m_LeftPart;
    menu_parts::Part m_RightPart;
    menu_parts::Part m_UpPart;
    menu_parts::Part m_DownPart;
    const char* m_NoticeIcon;
    menu_parts::Part m_NoticePart;
    const char* m_SizeDialog; // in the page of the settings
    const char* m_SizeLine;   // behind its chosen row
    const char* m_PadPage;
    const char* m_PadList;    // with a letter behind it: l, m or r
    const char* m_PadText;    // in its rows
    const char* m_PadTemplate;
    const char* m_PadHeading;
    const char* m_PadPicture;
    const char* m_OtherPad;   // of another maker
    const char* m_PadDialog;
    Place m_Lists[4];
};

const OptionScreen::Look& OptionScreen::GetLook(bool IsFromHome) noexcept
{
    // The upper half of a tall page has the first list; the pages and their settings take turns in the lower one.
    static constexpr const char* kPage = "menu_setting";

    static constexpr Look kTitle = { "menu_setting",
                                     "explanation_book",
                                     "book",
                                     "book_",
                                     "arrow_black_left",
                                     "arrow_black_right",
                                     "arrow_black_up",
                                     "arrow_black_down",
                                     "base_system",
                                     ui_colors::kGreyOnPaper,
                                     menu_parts::kMenuLine,
                                     menu_parts::kBlackArrowLeft,
                                     menu_parts::kBlackArrowRight,
                                     menu_parts::kBlackArrowUp,
                                     menu_parts::kBlackArrowDown,
                                     "notice_icon_b",
                                     menu_parts::kNoticeBlack,
                                     "menu_dialog_list",
                                     "decision_menu_line",
                                     "key_config_menu",
                                     "key_menu_list_",
                                     "txt_01",
                                     "key_menu_select_side_txt",
                                     "title_txt_01",
                                     "img_con_xbox_b",
                                     "img_con_ps_b",
                                     "dialog_list",
                                     { { kPage, "menu_select_list_01", "menu_select_txt_", "title_txt_01", "decision_menu_line" },
                                       { kPage, "menu_select_list_02", "menu_select_txt_", "title_txt_02", "decision_menu_line" },
                                       { kPage, kSettingList, kSettingRows, "title_txt_02", "decision_talk_line" },
                                       { kPage, kSettingList, kSettingRows, "title_txt_02", "decision_talk_line" } } };

    static constexpr Look kHome = { "system_option",
                                    "explanation_system",
                                    "system",
                                    "sys_",
                                    "arrow_outline_left",
                                    "arrow_outline_right",
                                    "arrow_outline_up",
                                    "arrow_outline_down",
                                    "base",
                                    ui_colors::kGreyOnDark,
                                    menu_parts::kTalkLine,
                                    menu_parts::kArrowLeft,
                                    menu_parts::kArrowRight,
                                    menu_parts::kArrowUp,
                                    menu_parts::kArrowDown,
                                    "notice_icon_w",
                                    menu_parts::kNoticeWhite,
                                    "system_dialog_list",
                                    "decision_talk_line",
                                    "key_config",
                                    "key_system_list_",
                                    "txt",
                                    "key_system_select_side_txt",
                                    "title_w_txt_01",
                                    "img_con_xbox_w",
                                    "img_con_ps_w",
                                    "key_system_dialog_list",
                                    { { "setting", kSettingList, kSettingRows, "title_w_txt_01", "decision_menu_line" },
                                      { "setting", kSettingList, kSettingRows, "title_w_txt_01", "decision_menu_line" },
                                      { "op_category", kSettingList, kSettingRows, "title_w_txt_01", "decision_menu_line" },
                                      { "op_list", kSettingList, kSettingRows, "title_w_txt_01", "decision_menu_line" } } };

    return IsFromHome ? kHome : kTitle;
}

/** @brief The name of a row or of its area for the pointer, counted from 0 here and from 1 in the file. */
static std::string GetRowLayer(const char* Prefix, size_t Row)
{
    static constexpr size_t kNameSize = 32;

    char Name[kNameSize];
    snprintf(Name, sizeof(Name), "%s%02d", Prefix, static_cast<int>(Row) + 1);

    return Name;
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
    static constexpr uint32_t kFirstEnding = 0x1;
    static constexpr uint32_t kWithoutSaves = 0x8;  // the one that takes them away
    static constexpr uint32_t kLastEnding = 0x20;

    GameProgress& Progress = GameProgress::GetInstance();
    OptionProgress Found;
    Found.m_bHasWeaponKinds =
        Progress.IsFlagOn(GameProgress::Set::Game, kSecondHalfFlag) || Progress.IsFlagOn(GameProgress::Set::Game, kLaterFlag);
    Found.m_bHasEnding = (Settings.m_Endings & kFirstEndings) != 0;
    Found.m_bHasGreeting = (Settings.m_Endings & kLastEnding) != 0;

    // 0x140498A80 (read): after the first ending they are always there, else once there is something to choose.
    const auto& Has = Settings.m_HasClothes;
    const bool HasOfDlc = Has[Clothes_Android] != 0 && Has[Clothes_OtherAndroid] != 0;
    const bool HasOther = Has[Clothes_Kabuki] != 0 || Has[Clothes_Samurai] != 0 || HasOfDlc;
    Found.m_bHasClothes = (Settings.m_Endings & kWithoutSaves) != 0  ? HasOther
                          : (Settings.m_Endings & kFirstEnding) != 0 ? true
                                                                     : HasOfDlc;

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
                                                WindowInfoWidget::kMarkPackName,
                                                ButtonHelp::kPackName,
                                                ui_colors::kPackName,
                                                menu_parts::kLinePackName,
                                                menu_parts::kArrowPackName,
                                                menu_parts::kCheckPackName,
                                                menu_parts::kIconPackName,
                                                menu_parts::kTitleIconPackName,
                                                menu_parts::kNoticePackName };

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

    m_Help.Show(kHelp);
    SystemSettings::FillButtons(GameSaveDataManager::GetInstance().ChangeSettings(static_cast<uint32_t>(m_Language)));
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

/** @brief The rows of a list, with the parts that lie in files of their own. */
bool OptionScreen::FindList(size_t Number)
{
    const Look& Chosen = GetLook(m_bIsFromHome);
    const Look::Place& Place = Chosen.m_Lists[Number];
    List& Found = m_Lists[Number];
    Found.m_pPage = m_Root->FindComposition(Place.m_Page);
    Found.m_pList = Found.m_pPage != nullptr ? Found.m_pPage->FindComposition(Place.m_List) : nullptr;

    if (Found.m_pList == nullptr)
    {
        return false;
    }

    // From the home the first two are the same one, from the title the last two.
    if (Number > 0 && Found.m_pList == m_Lists[Number - 1].m_pList)
    {
        Found = m_Lists[Number - 1];
        return true;
    }

    for (size_t Row = 0; Row < kRows; ++Row)
    {
        CompositionNode* const pNode = Found.m_pList->FindComposition(GetRowLayer(Place.m_RowPrefix, Row).c_str());

        if (pNode == nullptr)
        {
            return false;
        }

        pNode->PlayMarker(Chosen.m_RowMarker);
        menu_parts::Attach(*pNode, Chosen.m_LeftArrow, *m_Packs[Pack_Arrow], Chosen.m_LeftPart);
        menu_parts::Attach(*pNode, Chosen.m_RightArrow, *m_Packs[Pack_Arrow], Chosen.m_RightPart);

        if (CompositionNode* const pCheck = menu_parts::Attach(*pNode, "check_icon", *m_Packs[Pack_Check], menu_parts::kCheck))
        {
            pCheck->PlayMarker("show");
        }

        List::Row& New = Found.m_Rows[Row];
        New.m_pNode = pNode;
        New.m_pLine = menu_parts::Attach(*pNode, Place.m_Line, *m_Packs[Pack_Line], Chosen.m_LinePart);
        New.m_pIndentedLine =
            menu_parts::Attach(*pNode, (std::string("ind_") + Place.m_Line).c_str(), *m_Packs[Pack_Line], Chosen.m_LinePart);
        New.m_pIcon = menu_parts::Attach(*pNode, "menu_icon", *m_Packs[Pack_Icon], menu_parts::kIcon);

        if (CompositionNode* const pNotice = menu_parts::Attach(*pNode, Chosen.m_NoticeIcon, *m_Packs[Pack_Notice], Chosen.m_NoticePart))
        {
            pNotice->PlayMarker("show");
        }
    }

    SetLayerShown(*Found.m_pList, GetRowLayer(Place.m_RowPrefix, kRows).c_str(), false); // only while the list glides, which ours does not

    return true;
}

/** @brief The rows of a small list, with the line behind the chosen one. */
bool OptionScreen::FindDialog(DialogView& Found, const char* PageName, const char* DialogName, const char* RowPrefix, const char* LineLayer)
{
    const CompositionNode* const pPage = m_Root->FindComposition(PageName);
    Found.m_pNode = pPage != nullptr ? pPage->FindComposition(DialogName) : nullptr;
    const CompositionNode* const pList = Found.m_pNode != nullptr ? Found.m_pNode->FindComposition("scroll_list") : nullptr;

    if (pList == nullptr)
    {
        return false;
    }

    for (size_t Row = 0; Row < Found.m_Rows.size(); ++Row)
    {
        CompositionNode* const pNode = pList->FindComposition(GetRowLayer(RowPrefix, Row).c_str());

        if (pNode == nullptr)
        {
            return false;
        }

        if (CompositionNode* const pCheck = menu_parts::Attach(*pNode, "check_icon", *m_Packs[Pack_Check], menu_parts::kCheck))
        {
            pCheck->PlayMarker("show");
        }

        Found.m_Rows[Row] = { pNode, menu_parts::Attach(*pNode, LineLayer, *m_Packs[Pack_Line], GetLook(m_bIsFromHome).m_LinePart) };
    }

    // Behind them the file has two more, for a list that glides, which ours does not.
    for (const size_t Row : { Found.m_Rows.size(), Found.m_Rows.size() + 1 })
    {
        SetLayerShown(*pList, GetRowLayer(RowPrefix, Row).c_str(), false);
    }

    Found.m_pNode->SetVisible(false);

    return true;
}

/** @brief The page with the pad, its three lists and its small one. 0x140486710 and 0x140487C50 (read) say what is where. */
bool OptionScreen::FindPad(void)
{
    static constexpr const char* kLetters[OptionPadPage::kColumns] = { "l", "m", "r" };
    static constexpr const char* kStrayLines[] = { "decision_menu_line", "decision_talk_line" };

    const Look& Chosen = GetLook(m_bIsFromHome);
    m_Pad.m_pPage = m_Root->FindComposition(Chosen.m_PadPage);

    if (m_Pad.m_pPage == nullptr || !FindDialog(m_ButtonDialog, Chosen.m_PadPage, Chosen.m_PadDialog, "key_", "decision_menu_line"))
    {
        return false;
    }

    m_ButtonDialog.m_TextLayer = Chosen.m_PadText;

    for (size_t Column = 0; Column < m_Pad.m_Lists.size(); ++Column)
    {
        const std::string Letter = kLetters[Column];
        CompositionNode* const pList = m_Pad.m_pPage->FindComposition((Chosen.m_PadList + Letter).c_str());
        m_Pad.m_Lists[Column] = pList;

        for (size_t Row = 0; pList != nullptr && Row < OptionPadPage::kRows; ++Row)
        {
            CompositionNode* const pNode = pList->FindComposition(GetRowLayer(("key_" + Letter + "_").c_str(), Row).c_str());

            if (pNode != nullptr)
            {
                SetLayerShown(*pNode, Chosen.m_NoticeIcon, false);
                m_Pad.m_Rows[Column][Row] = { pNode,
                                              menu_parts::Attach(*pNode, "decision_menu_line", *m_Packs[Pack_Line], Chosen.m_LinePart) };
            }
        }
    }

    for (const char* pLayer : kStrayLines)
    {
        SetLayerShown(*m_Pad.m_pPage, pLayer, false);
    }

    SetLayerShown(*m_Pad.m_pPage, Chosen.m_OtherPad, false);
    m_Pad.m_pTemplate = m_Pad.m_pPage->FindComposition(Chosen.m_PadTemplate);

    if (m_Pad.m_pTemplate != nullptr)
    {
        menu_parts::Attach(*m_Pad.m_pTemplate, Chosen.m_LeftArrow, *m_Packs[Pack_Arrow], Chosen.m_LeftPart);
        menu_parts::Attach(*m_Pad.m_pTemplate, Chosen.m_RightArrow, *m_Packs[Pack_Arrow], Chosen.m_RightPart);
    }

    if (const CompositionNode* const pHeading = m_Pad.m_pPage->FindComposition(Chosen.m_PadHeading))
    {
        if (CompositionNode* const pIcon = menu_parts::Attach(*pHeading, "title_icon", *m_Packs[Pack_TitleIcon], menu_parts::kTitleIcon))
        {
            pIcon->PlayMarker("active");
        }
    }

    return true;
}

/** @brief All texts of a language; what was there before goes. */
bool OptionScreen::LoadTexts(void)
{
    m_Font.m_Language = m_Language;
    m_Font.m_pFont = tp::tanda::FindFont(*m_Packs[Pack_Font]);
    m_Font.m_pTextures = &*m_Packs[Pack_Font];
    m_Texts.Clear();
    m_WindowTexts = InfoWindowTexts();

    return m_Texts.Load(*m_Packs[Pack_Texts], CTextDataMan::kCommonFileName, m_Language) &&
           m_WindowTexts.Load(*m_Packs[Pack_WindowTexts], m_Language);
}

void OptionScreen::SetWindowFiles(void)
{
    WindowInfoWidget::Files Files;
    Files.m_pWindow = &*m_Packs[Pack_Window];
    Files.m_pSelect = &*m_Packs[Pack_Select];
    Files.m_pMark = &*m_Packs[Pack_Mark];
    Files.m_pFontTextures = m_Font.m_pTextures;
    Files.m_pFont = m_Font.m_pFont;
    m_WindowWidget.SetFiles(Files);
}

/**
 * @brief After another language was chosen everything is written anew. 0x140496EF8 and what follows (read).
 * DELIBERATE DIFFERENCE: retail turns the picture dark meanwhile and fades it in again.
 * @return whether it still waits for the letters
 */
bool OptionScreen::UpdateLanguage(void)
{
    if (m_Language == m_Font.m_Language || IsWindowOpen())
    {
        return false;
    }

    if (!m_NewFont)
    {
        m_NewFont = tp::fwk::ResourceManager::GetInstance().Load(GetFontPackName(m_Language));
    }

    if (m_NewFont->IsLoading())
    {
        return true;
    }

    if (m_NewFont->IsReady())
    {
        m_OldFonts.push_back(m_Packs[Pack_Font]);
        m_Packs[Pack_Font] = m_NewFont;
    }

    m_NewFont = {};

    if (!LoadTexts())
    {
        capgras::Log("the options have no texts in the new language");
    }

    SetWindowFiles();
    m_Help.Clear();
    m_Help.Create(*m_Packs[Pack_Help], m_Font, m_Texts);
    m_Help.Show(kHelp);
    m_Sequence->Refresh();

    return false;
}

bool OptionScreen::CreatePicture(void)
{
    static constexpr uint32_t kListMemorySize = 0x100000;
    static constexpr const char* kOtherPages[] = { "brightness", "key_config", "key_config_menu", "op_list" };
    static constexpr const char* kHeadings[] = { "title_txt_01", "title_txt_02" };

    tp::rhi::Device& Device = GxRenderSystem::GetInstance().GetDevice();
    const bool HasAll = std::all_of(m_Packs.begin(), m_Packs.end(), [](const auto& Pack) { return Pack->IsReady(); });

    if (!HasAll || !m_Renderer.Initialize(Device, *m_Packs[Pack_Shaders]) || !LoadTexts())
    {
        return false;
    }

    const Look& Chosen = GetLook(m_bIsFromHome);
    m_Grey = ui_colors::Find(*m_Packs[Pack_Colors], Chosen.m_Grey);
    m_Root = CompositionNode::Create(*m_Packs[Pack_Picture], kFileName, Chosen.m_Composition);
    m_Back = !m_bIsFromHome ? CompositionNode::Create(*m_Packs[Pack_Back], kBackFileName, kBackComposition) : nullptr;
    m_Book = !m_bIsFromHome ? CompositionNode::Create(*m_Packs[Pack_Book], kBookFileName, kBookComposition) : nullptr;

    if (!m_Root || (!m_bIsFromHome && (!m_Back || !m_Book)))
    {
        return false;
    }

    for (const char* pLayer : kOtherPages)
    {
        SetLayerShown(*m_Root, pLayer, false);
    }

    if (CompositionNode* const pPage = m_Book ? m_Book->FindComposition("book_category") : nullptr)
    {
        pPage->PlayMarker("off"); // without the marks of the book's own pages
    }

    for (size_t Number = 0; Number < m_Lists.size(); ++Number)
    {
        if (!FindList(Number))
        {
            return false;
        }

        const CompositionNode& Page = *m_Lists[Number].m_pPage;

        // Twice in the same page they would lie twice in the same place.
        if (Number > 0 && &Page == m_Lists[Number - 1].m_pPage)
        {
            continue;
        }

        menu_parts::Attach(Page, Chosen.m_UpArrow, *m_Packs[Pack_Arrow], Chosen.m_UpPart);
        menu_parts::Attach(Page, Chosen.m_DownArrow, *m_Packs[Pack_Arrow], Chosen.m_DownPart);

        for (const char* pLayer : kHeadings)
        {
            const CompositionNode* const pHeading = Page.FindComposition(pLayer);

            if (pHeading == nullptr)
            {
                continue;
            }

            if (CompositionNode* const pIcon =
                    menu_parts::Attach(*pHeading, "title_icon", *m_Packs[Pack_TitleIcon], menu_parts::kTitleIcon))
            {
                pIcon->PlayMarker("active");
            }
        }
    }

    // Each page has a small list, but only the settings use theirs.
    for (const List& Any : m_Lists)
    {
        SetLayerShown(*Any.m_pPage, Chosen.m_SizeDialog, false);
    }

    const Look::Place& Settings = Chosen.m_Lists[ListNumber_Settings];

    if (!FindDialog(m_SizeDialog, Settings.m_Page, Chosen.m_SizeDialog, "menu_", Chosen.m_SizeLine) || !FindPad())
    {
        return false;
    }

    m_SizeDialog.m_TextLayer = "txt_01";
    m_pBrightness = m_Root->FindComposition("brightness");

    if (m_pBrightness == nullptr)
    {
        return false;
    }

    menu_parts::Attach(*m_pBrightness, "arrow_outline_left", *m_Packs[Pack_Arrow], menu_parts::kArrowLeft);
    menu_parts::Attach(*m_pBrightness, "arrow_outline_right", *m_Packs[Pack_Arrow], menu_parts::kArrowRight);

    m_Help.Create(*m_Packs[Pack_Help], m_Font, m_Texts);
    SetWindowFiles();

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
    m_SizeDialog = {};
    m_ButtonDialog = {};
    m_Pad = {};
    m_pBrightness = nullptr;
    m_bIsBrightnessOpen = false;
    m_KeyWindow.reset();
    m_ShownList.reset();
    m_Help.Clear();
    m_Root.reset();
    m_Book.reset();
    m_Back.reset();
    m_Renderer.Finalize();
    m_Packs = {};
    m_NewFont = {};
    m_OldFonts.clear();
    m_SavingSeconds = 0.0f;
    m_ReportToOpen = 0;
    m_bHasFailed = false;

    return true;
}

/** @brief From the title the lower half of the page has markers of its own for it (inferred from their names). */
void OptionScreen::Close(void)
{
    const bool IsBelow = !m_bIsFromHome && m_ShownList.value_or(ListNumber_First) != ListNumber_First;
    m_Root->PlayMarker(IsBelow ? "list_close" : "close");
    m_Help.Hide();

    if (CompositionNode* const pHelp = m_Root->FindComposition(GetLook(m_bIsFromHome).m_Help))
    {
        pHelp->PlayMarker("close");
    }

    if (m_Back)
    {
        m_Back->PlayMarker("close");
        m_Book->PlayMarker(IsBelow ? "down_close" : "close");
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
    if (const char* const pOwn = GetOwnOptionText(Number))
    {
        return pOwn;
    }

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
    static constexpr int32_t kWhichAction = 30079800;
    static constexpr int32_t kWhichCredits = 1504400;

    if (Shown.m_bIsKeys)
    {
        return kWhichAction; // inferred: the text is there, and nothing that was read uses it
    }

    if (Shown.m_bIsFirst)
    {
        return kFirst;
    }

    switch (Shown.m_Which)
    {
    case OptionPage::Settings:
        return kPages;
    case OptionPage::Difficulty:
        return kDifficulty;
    case OptionPage::Credits:
        return kWhichCredits;
    default:
        return kHowToChange;
    }
}

/**
 * @brief Goes to a list. From the title the page and the book glide up and down together (0x14049FEF0, read), and the two lists below take
 * turns in one place (0x1404A1C70, read); from the home the settings lie below their pages (0x1404A4E40, read).
 */
void OptionScreen::Turn(size_t Number)
{
    const std::optional<size_t> Before = std::exchange(m_ShownList, Number);

    if (Before == Number)
    {
        return;
    }

    const bool IsBelow = Number != ListNumber_First;
    const bool WasBelow = Before.value_or(ListNumber_First) != ListNumber_First;

    if (!Before)
    {
        m_Root->PlayMarker("open", true);
    }
    else if (m_bIsFromHome && (Number == ListNumber_Keys || Before == ListNumber_Keys))
    {
        SetLayerShown(*m_Root, "op_list", true);
        SetLayerShown(*m_Root, GetLook(m_bIsFromHome).m_PadPage, false);
        m_Root->PlayMarker(Number == ListNumber_Keys ? "list_open" : "list_close", true);
    }
    else if (m_bIsFromHome)
    {
        m_Root->PlayMarker(Number == ListNumber_Settings ? "cate_open" : "cate_close", true);
    }
    else if (IsBelow != WasBelow)
    {
        m_Root->PlayMarker(IsBelow ? "down" : "up", true);
        m_Book->PlayMarker(IsBelow ? "down" : "up", true);
    }

    if (!Before && m_Back)
    {
        m_Back->PlayMarker("open", true);
        m_Book->PlayMarker("open", true);
    }

    if (!m_bIsFromHome && IsBelow)
    {
        m_Lists[ListNumber_Pages].m_pList->SetVisible(Number == ListNumber_Pages);
        m_Lists[ListNumber_Settings].m_pList->SetVisible(Number == ListNumber_Settings || Number == ListNumber_Keys);
    }

    SetHelpShown(true);
}

/** @brief The line below: 0x14049F520 and 0x14049F610 (read) close it for the pages that have no room for it. */
void OptionScreen::SetHelpShown(bool IsShown) const
{
    if (CompositionNode* const pHelp = m_Root->FindComposition(GetLook(m_bIsFromHome).m_Help))
    {
        pHelp->PlayMarker(IsShown ? "open" : "close", true);
    }
}

/** @brief Only beside a list that has more rows than are seen. */
void OptionScreen::ShowScrollBar(const List& Shown, size_t First, size_t Count) const
{
    static constexpr const char* kBar = "scroll_bar";
    static constexpr const char* kEnds[] = { "scroll_top", "scroll_bottom" };

    const Look& Chosen = GetLook(m_bIsFromHome);
    const CompositionNode& Page = *Shown.m_pPage;
    const bool HasMore = Count > kRows;
    SetLayerShown(Page, kBar, HasMore);
    SetLayerShown(Page, Chosen.m_UpArrow, First > 0);
    SetLayerShown(Page, Chosen.m_DownArrow, First + kRows < Count);

    for (const char* const pEnd : kEnds)
    {
        SetLayerShown(Page, pEnd, HasMore);
    }

    CompositionNode* const pBar = HasMore ? Page.FindComposition(kBar) : nullptr;

    if (pBar == nullptr)
    {
        return;
    }

    SetScrollBar(*pBar, First, kRows, Count);
}

void OptionScreen::SetScrollBar(CompositionNode& Bar, size_t First, size_t Shown, size_t Count) const
{
    SetLayerShown(Bar, GetLook(m_bIsFromHome).m_OtherScrollBase, false);
    menu_parts::MoveScrollBar(Bar, First, Shown, Count);
}

void OptionScreen::ShowPage(const Page& Shown)
{
    const Look& Chosen = GetLook(m_bIsFromHome);
    const size_t Below = Shown.m_Which == OptionPage::Settings ? ListNumber_Pages : ListNumber_Settings;
    const size_t Number = Shown.m_bIsFirst ? ListNumber_First : Shown.m_bIsKeys ? ListNumber_Keys : Below;
    const Look::Place& Place = Chosen.m_Lists[Number];
    const List& Rows = m_Lists[Number];
    const size_t First = static_cast<size_t>(Shown.m_FirstRow);
    const size_t Selected = static_cast<size_t>(Shown.m_Chosen);
    Turn(Number);

    for (size_t Row = 0; Row < kRows; ++Row)
    {
        const size_t Index = First + Row;
        ShowRow(Rows.m_Rows[Row], Index < Shown.m_Rows.size() ? &Shown.m_Rows[Index] : nullptr, Index == Selected);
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

    ShowScrollBar(Rows, First, Shown.m_Rows.size());

    if (const CompositionNode* const pHelp = m_Root->FindComposition(Chosen.m_Help))
    {
        const bool HasRow = !Shown.m_Rows.empty();
        m_Font.SetText(*pHelp, "explanation_txt", HasRow ? GetHelpText(Shown.m_Rows[Selected]) : std::string());
    }
}

/** @brief A text of a row, grey if nothing can be done there: 0x1404A2340 (read). */
void OptionScreen::SetRowText(const CompositionNode& Place, const char* Layer, const std::string& Text, bool IsUsable) const
{
    m_Font.SetText(Place, Layer, Text);

    if (auto* const pText = dynamic_cast<tp::tanda::TextNode*>(Place.Find(Layer)))
    {
        const bool IsGrey = !IsUsable && m_Grey;
        pText->SetColor(IsGrey ? std::optional(m_Grey->m_Letters) : std::nullopt, IsGrey ? std::optional(m_Grey->m_Shadow) : std::nullopt);
    }
}

void OptionScreen::ShowRow(const List::Row& Place, const OptionRow* pRow, bool IsChosen) const
{
    static constexpr const char* kIcons[] = { "notice_icon_b", "notice_icon_w", "new_icon" };

    const Look& Chosen = GetLook(m_bIsFromHome);
    const bool IsThere = pRow != nullptr && pRow->m_Kind != OptionSettingItemListParam::Kind::Space;
    CompositionNode& Node = *Place.m_pNode;
    Node.SetVisible(IsThere);

    if (!IsThere)
    {
        return;
    }

    const bool IsIndented = pRow->m_bIsIndented;
    const std::string Name = GetText(pRow->m_NameText);
    SetRowText(Node, "txt_01", !IsIndented ? Name : std::string(), pRow->m_bIsUsable);
    SetRowText(Node, "ind_txt_01", IsIndented ? Name : std::string(), pRow->m_bIsUsable);
    SetLayerShown(Node, "line_01", !IsIndented);
    SetLayerShown(Node, "ind_line_01", IsIndented);

    // 0x1404A2E20 (read): each row has the line twice, once for a name that begins further in.
    for (const auto& [pLine, IsShown] :
         { std::pair(Place.m_pLine, IsChosen && !IsIndented), std::pair(Place.m_pIndentedLine, IsChosen && IsIndented) })
    {
        if (pLine != nullptr)
        {
            pLine->SetVisible(IsShown);
            pLine->PlayMarker(IsShown ? "open" : "hide");
        }
    }

    if (Place.m_pIcon != nullptr)
    {
        Place.m_pIcon->PlayMarker(IsChosen ? "select_in" : "normal"); // which one is for the chosen row is inferred from the names
    }

    SetLayerShown(Node, Chosen.m_LeftArrow, IsChosen && pRow->m_bCanGoLeft);
    SetLayerShown(Node, Chosen.m_RightArrow, IsChosen && pRow->m_bCanGoRight);
    SetLayerShown(Node, "check_icon", pRow->m_bIsMarked);

    // 0x1404A22C0 (read at its caller) marks a key that is there twice.
    for (const char* pLayer : kIcons)
    {
        SetLayerShown(Node, pLayer, pRow->m_bIsNoticed && strcmp(pLayer, Chosen.m_NoticeIcon) == 0);
    }

    ShowValue(Node, *pRow);
}

static std::string GetSizeText(const OptionWindowSize& Size)
{
    return std::to_string(Size.m_Width) + " x " + std::to_string(Size.m_Height);
}

/** @brief 0x1404A2900 for a bar, 0x1404A2CB0 for a language and 0x1404A3070 for a text (inferred from what 0x140496170 gives them). */
void OptionScreen::ShowValue(const CompositionNode& Place, const OptionRow& Row) const
{
    const bool HasField = Row.m_pField != nullptr && Row.m_Kind != OptionSettingItemListParam::Kind::Button;
    const bool IsBar = HasField && Row.m_pField->m_Form == OptionForm::Bar;
    const bool IsLanguage = HasField && Row.m_pField->m_Form == OptionForm::Language;

    std::string Text = !IsBar && !IsLanguage ? GetText(Row.m_Value) : std::string();

    if (Row.m_Size.m_Width != 0)
    {
        Text = GetSizeText(Row.m_Size);
    }
    else if (Row.m_Sign)
    {
        Text.clear();
        ButtonSigns::Append(Text, *Row.m_Sign);
    }

    SetRowText(Place, "txt_02", Text, Row.m_bIsUsable);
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
    const auto& Rows = m_Lists[m_ShownList.value_or(ListNumber_First)].m_Rows;
    const auto Found = std::ranges::find_if(Rows, [&Point](const List::Row& Row)
                                            { return Row.m_pNode != nullptr && Row.m_pNode->IsVisible() && Row.m_pNode->Contains(Point); });

    return Found != Rows.end() ? static_cast<int32_t>(Found - Rows.begin()) : -1;
}

/** @brief The areas of option_hit_list, two on each row. */
OptionArrow OptionScreen::FindArrowAt(float X, float Y) const
{
    const tp::tanda::Vector2 Point = { X * kCanvasSize.m_X, Y * kCanvasSize.m_Y };
    const CompositionNode* const pPage = m_Lists[m_ShownList.value_or(ListNumber_First)].m_pPage;
    const CompositionNode* const pAreas = pPage != nullptr ? pPage->FindComposition(kHitList) : nullptr;

    const auto IsHit = [&Point](const CompositionNode& Line, const char* Layer)
    {
        const CompositionNode* const pArea = Line.FindComposition(Layer);
        return pArea != nullptr && pArea->Contains(Point);
    };

    // The pages over the list have their arrows themselves.
    if (m_bIsBrightnessOpen || m_Pad.m_bIsOpen)
    {
        const Look& Chosen = GetLook(m_bIsFromHome);
        const CompositionNode& Owner = m_bIsBrightnessOpen || m_Pad.m_pTemplate == nullptr ? *m_pBrightness : *m_Pad.m_pTemplate;

        if (IsHit(Owner, m_bIsBrightnessOpen ? "arrow_outline_left" : Chosen.m_LeftArrow))
        {
            return OptionArrow::Left;
        }

        return IsHit(Owner, m_bIsBrightnessOpen ? "arrow_outline_right" : Chosen.m_RightArrow) ? OptionArrow::Right : OptionArrow::None;
    }

    for (size_t Row = 0; pAreas != nullptr && Row < kRows; ++Row)
    {
        const CompositionNode* const pLine = pAreas->FindComposition(GetRowLayer(kHitRows, Row).c_str());

        if (pLine != nullptr && IsHit(*pLine, "hit_left"))
        {
            return OptionArrow::Left;
        }

        if (pLine != nullptr && IsHit(*pLine, "hit_right"))
        {
            return OptionArrow::Right;
        }
    }

    return OptionArrow::None;
}

// ---- What lies over a page -------------------------------------------------------------------------------------------------------

void OptionScreen::ShowDialog(std::span<const OptionDialogRow> Rows, int32_t FirstRow, int32_t Chosen)
{
    DialogView& Shown = m_Pad.m_bIsOpen ? m_ButtonDialog : m_SizeDialog;
    const bool IsOpen = !Rows.empty();

    if (std::exchange(Shown.m_bIsOpen, IsOpen) != IsOpen)
    {
        Shown.m_pNode->SetVisible(true);
        Shown.m_pNode->PlayMarker(IsOpen ? "open" : "close", true);
    }

    if (!IsOpen)
    {
        return;
    }

    for (size_t Place = 0; Place < Shown.m_Rows.size(); ++Place)
    {
        const DialogView::Row& Row = Shown.m_Rows[Place];
        const size_t Index = static_cast<size_t>(FirstRow) + Place;
        const bool IsChosen = Index == static_cast<size_t>(Chosen);
        Row.m_pNode->SetVisible(Index < Rows.size());

        if (Index >= Rows.size())
        {
            continue;
        }

        const OptionDialogRow& Source = Rows[Index];
        SetRowText(*Row.m_pNode, Shown.m_TextLayer, Source.m_Size.m_Width != 0 ? GetSizeText(Source.m_Size) : GetText(Source.m_NameText),
                   !Source.m_bIsGrey);
        SetLayerShown(*Row.m_pNode, "check_icon", Source.m_bIsMarked);
        SetLayerShown(*Row.m_pNode, "line_01", false);
        SetLayerShown(*Row.m_pNode, GetLook(m_bIsFromHome).m_NoticeIcon, false);

        if (Row.m_pLine != nullptr)
        {
            Row.m_pLine->SetVisible(IsChosen);
            Row.m_pLine->PlayMarker(IsChosen ? "open" : "hide");
        }
    }

    const bool HasMore = Rows.size() > Shown.m_Rows.size();
    SetLayerShown(*Shown.m_pNode, "scroll", HasMore);

    if (CompositionNode* const pBar = HasMore ? Shown.m_pNode->FindComposition("scroll") : nullptr)
    {
        SetScrollBar(*pBar, static_cast<size_t>(FirstRow), Shown.m_Rows.size(), Rows.size());
    }
}

int32_t OptionScreen::FindDialogRowAt(float X, float Y) const
{
    const tp::tanda::Vector2 Point = { X * kCanvasSize.m_X, Y * kCanvasSize.m_Y };
    const auto& Rows = (m_Pad.m_bIsOpen ? m_ButtonDialog : m_SizeDialog).m_Rows;
    const auto Found = std::ranges::find_if(Rows, [&Point](const DialogView::Row& Row)
                                            { return Row.m_pNode != nullptr && Row.m_pNode->IsVisible() && Row.m_pNode->Contains(Point); });

    return Found != Rows.end() ? static_cast<int32_t>(Found - Rows.begin()) : -1;
}

/**
 * @brief 0x1404A1EA0 and 0x1404A4DB0 (read).
 *
 * DELIBERATE DEVIATION: the setting is a gamma for the picture of the map (0x1407EDD40, read), and how the two books on this page get it
 * was not found. Ours makes them brighter by what that gamma does to a dark grey, so that the page shows what it asks for.
 */
void OptionScreen::ShowBrightness(std::optional<int32_t> Value)
{
    static constexpr int32_t kHowTo = 30069200;
    static constexpr int32_t kMost = 10;
    static constexpr float kDarkGrey = 0.1f;
    static constexpr const char* kBooks[] = { "brightness_b", "brightness_w" };

    if (std::exchange(m_bIsBrightnessOpen, Value.has_value()) != Value.has_value())
    {
        m_pBrightness->SetVisible(true);
        m_pBrightness->PlayMarker(Value ? "open" : "close", true);
    }

    if (!Value)
    {
        return;
    }

    const float Light = std::pow(kDarkGrey, SystemSettings::GetGamma(*Value) - 1.0f);

    for (const char* const pBook : kBooks)
    {
        const CompositionNode* const pOwner = m_pBrightness->FindComposition(pBook);

        if (auto* const pPicture = pOwner != nullptr ? dynamic_cast<tp::tanda::SpriteNode*>(pOwner->Find("img")) : nullptr)
        {
            pPicture->SetLight(Light);
        }
    }

    m_Font.SetText(*m_pBrightness, "title_w_txt_01", GetText(kHowTo));
    SetLayerShown(*m_pBrightness, "arrow_outline_left", *Value > 0);
    SetLayerShown(*m_pBrightness, "arrow_outline_right", *Value < kMost);

    if (CompositionNode* const pGauge = m_pBrightness->FindComposition(kGaugeLayer))
    {
        pGauge->PlayMarker(("sys_" + std::to_string(*Value)).c_str());
    }
}

void OptionScreen::PreviewBrightness(int32_t Value)
{
    SystemSettings::GetInstance().ApplyBrightness(Value);
}

/** @brief The button and what it is for: 0x14048B2B0; without a button a text alone, 0x14048B110 (read). */
void OptionScreen::ShowPadRow(const PadView::Row& Place, const char* TextLayer, const OptionPadPage::Row& Row, bool IsChosen) const
{
    static constexpr int32_t kNothing = 30078500;

    if (Place.m_pNode == nullptr)
    {
        return;
    }

    Place.m_pNode->SetVisible(Row.m_bIsShown);

    if (!Row.m_bIsShown)
    {
        return;
    }

    std::string Text;

    if (Row.m_Button >= 0)
    {
        ButtonSigns::Append(Text, ButtonSigns::GetSignOfButton(static_cast<uint8_t>(Row.m_Button)));
        Text += ' ';
    }

    Text += GetText(Row.m_Text >= 0 ? Row.m_Text : kNothing);
    SetRowText(*Place.m_pNode, TextLayer, Text, Row.m_Text >= 0);

    if (Place.m_pLine != nullptr)
    {
        Place.m_pLine->SetVisible(IsChosen);
        Place.m_pLine->PlayMarker(IsChosen ? "open" : "hide");
    }
}

/** @brief 0x14048B800 (read) has which side of the pad is dark. */
void OptionScreen::ShowPad(const OptionPadPage* pPage)
{
    static constexpr int32_t kLastOfLeftHand = 3;
    static constexpr int32_t kLastOfRightHand = 6;
    static constexpr int32_t kWhichWay = 30078400;
    static constexpr int32_t kOwnWay = 30079500;

    const Look& Chosen = GetLook(m_bIsFromHome);
    const List& Behind = m_Lists[ListNumber_Settings];

    if (std::exchange(m_Pad.m_bIsOpen, pPage != nullptr) != (pPage != nullptr))
    {
        SetHelpShown(pPage == nullptr);
        m_Pad.m_pPage->SetVisible(true);

        if (m_bIsFromHome)
        {
            SetLayerShown(*m_Root, "op_list", false);
            m_Root->PlayMarker(pPage != nullptr ? "list_open" : "list_close", true);
        }
        else
        {
            m_Pad.m_pPage->SetVisible(pPage != nullptr);
            SetLayerShown(*m_Root, Chosen.m_Lists[ListNumber_Settings].m_Page, pPage == nullptr); // 0x14049DBA0 (read)
        }
    }

    if (pPage == nullptr || Behind.m_pPage == nullptr)
    {
        return;
    }

    const bool IsOwn = pPage->m_Layout > kLastOfRightHand;
    const bool HasLeftOnly = pPage->m_Layout > 0 && pPage->m_Layout <= kLastOfLeftHand;
    const char* const pPicture = IsOwn ? "off_lr" : pPage->m_Layout == 0 ? "full" : HasLeftOnly ? "off_r" : "off_l";

    if (CompositionNode* const pPad = m_Pad.m_pPage->FindComposition(Chosen.m_PadPicture))
    {
        pPad->PlayMarker(pPicture);
    }

    const std::string Heading = GetText(IsOwn ? kOwnWay : kWhichWay);

    if (const CompositionNode* const pHeading = m_Pad.m_pPage->FindComposition(Chosen.m_PadHeading))
    {
        m_Font.SetText(*pHeading, "txt", Heading);
    }
    else
    {
        m_Font.SetText(*m_Pad.m_pPage, Chosen.m_PadHeading, Heading);
    }

    SetLayerShown(*m_Pad.m_pPage, "line_01", !IsOwn); // the heading of the own way has two lines

    if (m_Pad.m_pTemplate != nullptr)
    {
        m_Pad.m_pTemplate->SetVisible(!IsOwn);
        m_Font.SetText(*m_Pad.m_pTemplate, "txt_01", GetText(GetPadLayoutName(pPage->m_Layout)));
    }

    for (size_t Column = 0; Column < OptionPadPage::kColumns; ++Column)
    {
        if (m_Pad.m_Lists[Column] != nullptr)
        {
            m_Pad.m_Lists[Column]->PlayMarker(IsOwn ? "default" : "full");
        }

        for (size_t Row = 0; Row < OptionPadPage::kRows; ++Row)
        {
            const bool IsChosen = pPage->m_Column == static_cast<int32_t>(Column) && pPage->m_Row == static_cast<int32_t>(Row);
            ShowPadRow(m_Pad.m_Rows[Column][Row], Chosen.m_PadText, pPage->m_Columns[Column][Row], IsChosen);
        }
    }
}

OptionView::PadPlace OptionScreen::FindPadPlaceAt(float X, float Y) const
{
    const tp::tanda::Vector2 Point = { X * kCanvasSize.m_X, Y * kCanvasSize.m_Y };

    for (size_t Column = 0; Column < OptionPadPage::kColumns; ++Column)
    {
        for (size_t Row = 0; Row < OptionPadPage::kRows; ++Row)
        {
            const CompositionNode* const pNode = m_Pad.m_Rows[Column][Row].m_pNode;

            if (pNode != nullptr && pNode->IsVisible() && pNode->Contains(Point))
            {
                return { static_cast<int32_t>(Column), static_cast<int32_t>(Row) };
            }
        }
    }

    return {};
}

/** @brief The window of key_config_custom_keyboard_dialog: 0x140489280 and 0x14048B600 (read). */
void OptionScreen::ShowKeyQuestion(std::optional<uint8_t> Key)
{
    static constexpr const char* kWindowFileName = "info.tanda";
    static constexpr const char* kWindowName = "info_key_config";
    static constexpr const char* kOtherTexts[] = { "digi_title_txt", "digi_info_txt", "info_txt" };
    static constexpr int32_t kChooseKey = 30079700;
    static constexpr uint32_t kFirstKeySign = 244;

    if (!Key)
    {
        if (m_KeyWindow)
        {
            m_KeyWindow->PlayMarker("close");
        }

        return;
    }

    m_KeyWindow = CompositionNode::Create(*m_Packs[Pack_Window], kWindowFileName, kWindowName);

    if (!m_KeyWindow)
    {
        return;
    }

    std::string Sign;

    if (*Key != InputBindings::kNothing)
    {
        ButtonSigns::Append(Sign, kFirstKeySign + *Key);
    }

    SetLayerShown(*m_KeyWindow, "wait_icon", false);

    if (const CompositionNode* const pTexts = m_KeyWindow->FindComposition("info_txt_b"))
    {
        m_Font.SetText(*pTexts, "title_txt", GetText(kChooseKey));

        for (const char* pLayer : kOtherTexts)
        {
            SetLayerShown(*pTexts, pLayer, false);
        }
    }

    if (const CompositionNode* const pKey = m_KeyWindow->FindComposition("select_key"))
    {
        m_Font.SetText(*pKey, "txt", Sign);
    }

    m_KeyWindow->PlayMarker("open", true);
}

std::optional<uint8_t> OptionScreen::FindPressedKey(void) const
{
    const tp::hid::Keyboard& Keys = m_Input.GetKeyboard();

    for (uint32_t Key = 1; Key <= tp::hid::kLastKeyCode; ++Key)
    {
        if (Keys.IsPressed(static_cast<tp::hid::KeyCode>(Key)))
        {
            return static_cast<uint8_t>(Key);
        }
    }

    return std::nullopt;
}

std::vector<OptionWindowSize> OptionScreen::GetWindowSizes(void) const
{
    return SystemSettings::FindWindowSizes();
}

std::array<uint8_t, InputBindings::kActions> OptionScreen::GetPadLayout(int32_t Layout) const
{
    return ButtonSigns::GetInstance().GetLayout(static_cast<size_t>(Layout));
}

void OptionScreen::FillButtons(SystemSaveData& Settings) const
{
    SystemSettings::FillButtons(Settings);
}

// ---- Windows and settings --------------------------------------------------------------------------------------------------------

void OptionScreen::OpenWindow(uint32_t Number)
{
    m_bHasSaidYes = false;
    m_Window.Open(m_WindowTexts.Find(Number).value_or(InfoWindowText()));
}

/** @brief The three tags of the texts about buttons, which the table at 0x1410F0E80 has besides the others. */
void OptionScreen::OpenButtonWindow(uint32_t Number, int32_t ActionText, uint8_t Button, uint8_t NewButton)
{
    const auto GetSign = [](uint8_t Which)
    {
        std::string Sign;
        ButtonSigns::Append(Sign, ButtonSigns::GetSignOfButton(Which));

        return Sign;
    };

    const std::pair<std::string_view, std::string> Tags[] = { { "<KEYCONF_ACT>", GetText(ActionText) },
                                                              { "<KEYCONF_PREV>", GetSign(Button) },
                                                              { "<KEYCONF_NEXT>", GetSign(NewButton) } };
    InfoWindowText Text = m_WindowTexts.Find(Number).value_or(InfoWindowText());

    for (const auto& [Tag, New] : Tags)
    {
        const size_t Place = Text.m_Text.find(Tag);

        if (Place != std::string::npos)
        {
            Text.m_Text.replace(Place, Tag.size(), New);
        }
    }

    m_bHasSaidYes = false;
    m_Window.Open(Text);
}

bool OptionScreen::IsWindowOpen(void) const
{
    const UIManager& Menus = UIManager::GetInstance();

    return m_Window.IsOpen() || m_SavingSeconds > 0.0f || m_ReportToOpen != 0 || Menus.IsOpen(UIManager::Menu::Licences) ||
           Menus.IsOpen(UIManager::Menu::Credits);
}

/**
 * @brief The options go for as long. In 0x140498A80 (read), where they are another sequence of the same menu; ours is a menu of its own.
 */
void OptionScreen::ShowLicences(void)
{
    Close();
    UIManager::GetInstance().Open(UIManager::Menu::Licences);
}

/** @brief After the licences, which only the first list opens. */
void OptionScreen::Reopen(void)
{
    m_ShownList.reset();
    Turn(ListNumber_First);
    m_Help.Show(kHelp);
}

/** @brief 0x140498A80 (read): the picture goes dark for it, and comes back at the end. */
void OptionScreen::PlayGreeting(void)
{
    capgras::NotBuilt(0x1403CB220, "the parting greeting in the options: a voice while the picture is dark");
}

/** @brief In 0x140493570 and 0x140496820 (read): how long they take goes with the music. */
bool OptionScreen::ShowCredits(int32_t Ending)
{
    /** @brief The tables at 0x140BE4348, by the last ending that was seen: A to D, and E. */
    struct Music
    {
        uint32_t m_Number;
        float m_Seconds;
    };

    static constexpr size_t kEndings = 5;
    static constexpr Music kOwn[kEndings] = {
        { 101001, 374.0f }, { 101002, 343.0f }, { 101003, 342.0f }, { 101005, 342.0f }, { 101004, 366.0f }
    };
    static constexpr Music kOther[kEndings] = {
        { 130120, 340.0f }, { 130130, 339.0f }, { 130140, 340.0f }, { 150400, 340.0f }, { 130150, 333.0f }
    };
    static constexpr Music kOlder[kEndings] = {
        { 150210, 375.0f }, { 150220, 344.0f }, { 150230, 342.0f }, { 150240, 379.0f }, { 150240, 379.0f }
    };
    static constexpr uint32_t kFlags[] = { kEndingE, kEndingD, kEndingC_maybe, kEndingB_maybe };

    UIManager& Menus = UIManager::GetInstance();
    auto* const pCredits = dynamic_cast<StaffRollScreen*>(Menus.GetScreen(UIManager::Menu::Credits));

    if (pCredits == nullptr)
    {
        return false;
    }

    const uint32_t* const pLast =
        std::ranges::find_if(kFlags, [Seen = GetSettings().m_Endings](uint32_t Flag) { return (Seen & Flag) != 0; });
    const size_t Row = static_cast<size_t>(std::end(kFlags) - pLast);
    const bool IsOlder = Ending < 0;
    const Music& Chosen = IsOlder ? kOlder[Row] : GetSettings().m_HasTitleMusic != 0 ? kOther[Row] : kOwn[Row];

    pCredits->SetOrder({ .m_List = IsOlder ? StaffRoll::List::OlderGame : static_cast<StaffRoll::List>(Ending),
                         .m_Seconds = Chosen.m_Seconds,
                         .m_bIsForOptions = true,
                         .m_bUpdatesSkip = !m_bIsFromHome,
                         .m_Music = Chosen.m_Number });
    Menus.Open(UIManager::Menu::Credits);

    return true;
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
    const bool HasOtherWindow = Now.m_WindowWidth != Settings.m_WindowWidth || Now.m_WindowHeight != Settings.m_WindowHeight ||
                                Now.m_WindowMode != Settings.m_WindowMode;

    Now = Settings;

    if (HasOtherWindow)
    {
        Now.m_HasOwnWindow = OptionValue_OwnWindow;
        SystemSettings::GetInstance().ApplyWindow(Now);
    }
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

    if (UIManager& Menus = UIManager::GetInstance(); Menus.IsOpen(UIManager::Menu::Licences) && Menus.IsDone(UIManager::Menu::Licences))
    {
        Menus.Close(UIManager::Menu::Licences);
        Reopen();
    }

    if (UIManager& Menus = UIManager::GetInstance(); Menus.IsOpen(UIManager::Menu::Credits) && Menus.IsDone(UIManager::Menu::Credits))
    {
        Menus.Close(UIManager::Menu::Credits);
    }

    m_Window.Update(m_Input.GetMenuInput(), Frame.m_DeltaSeconds);
    m_bHasSaidYes |= m_Window.GetChoice() == 0;

    // What closes a window shall not count for the menu in the same frame.
    if (!UpdateLanguage())
    {
        m_Sequence->Update(WasOpen ? MenuInput() : m_Input.GetMenuInput(), Frame.m_DeltaSeconds);
    }

    m_Help.Update(Frame.m_DeltaSeconds);

    for (CompositionNode* const pRoot : { m_Back.get(), m_Book.get(), m_Root.get(), m_KeyWindow.get(), m_WindowWidget.GetRoot() })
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

    static constexpr float kBlack[4] = { 0.0f, 0.0f, 0.0f, 1.0f };

    GxRenderSystem& Graphics = GxRenderSystem::GetInstance();
    const tp::rhi::SwapchainDesc& Window = Graphics.GetSwapchain().GetDesc();
    const D3D11_VIEWPORT Viewport = { 0.0f, 0.0f, static_cast<float>(Window.m_Width), static_cast<float>(Window.m_Height), 0.0f, 1.0f };
    tp::rhi::CommandList& List = *m_CommandLists[Frame.m_Index % kFramesInFlight];

    m_Renderer.BeginFrame(Frame.m_Index);

    const CompositionNode* const Roots[] = { m_Back.get(), m_Book.get(),      m_Root.get(),
                                             m_Help.GetRoot(), m_KeyWindow.get(), m_WindowWidget.GetRoot() };

    for (const CompositionNode* const pRoot : Roots)
    {
        if (pRoot != nullptr)
        {
            m_Renderer.Add(*pRoot);
        }
    }

    List.Reset();
    tp::gx::GxCentral::GetInstance().RecordInitCommands(List);
    m_Renderer.RecordUploads(List);

    if (!m_bIsFromHome)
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
