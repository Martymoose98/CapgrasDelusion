#include "game/GameWindows.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <vector>

#include "capgras/Log.h"
#include "game/ActionHelp.h"
#include "game/ActionMarkerRings.h"
#include "game/BattleGauges.h"
#include "game/ButtonSigns.h"
#include "game/CCaptionText.h"
#include "game/CItemDatabase.h"
#include "game/CMovieMan.h"
#include "game/CTalkWindow.h"
#include "game/EventCards.h"
#include "game/GameMenus.h"
#include "game/InputManager.h"
#include "game/ItemNotes.h"
#include "game/LevelUpNotice.h"
#include "game/MapInfoWindow.h"
#include "game/MenuParams.h"
#include "game/MenuParts.h"
#include "game/MiniMap.h"
#include "game/PeopleTalks.h"
#include "game/QuestTable.h"
#include "game/RadioWindow.h"
#include "game/ShopRegister.h"
#include "game/SystemSettings.h"
#include "game/TargetMarker.h"
#include "game/UIManager.h"
#include "game/WordDatabase.h"
#include "libtp/fwk/ResourceManager.h"
#include "libtp/gx/GxRenderSystem.h"
#include "libtp/tanda/ResFontSdf.h"

using tp::fwk::tanda::RenderProcessDefault;

static constexpr const char* kTalkersFileName = "talker_name.tnd";

/** @brief The canvas of all compositions. */
static constexpr tp::tanda::Vector2 kCanvas = { 1920.0f, 1080.0f };
static constexpr std::array<float, 4> kBlack = { 0.0f, 0.0f, 0.0f, 1.0f };

GameWindows& GameWindows::GetInstance(void)
{
    static GameWindows s_Instance;

    return s_Instance;
}

// ---- Files -----------------------------------------------------------------------------------------------------------------------

void GameWindows::Load(TextLanguage Language)
{
    m_Font.m_Language = Language;

    const char* const Names[Pack_Count] = { RenderProcessDefault::kShaderPackName, GetFontPackName(Language), TalkTexts::kPackName,
                                            RadioTexts::kPackName, WindowRadioWidget::kPackName,
                                            WindowTalkWidget::kPackName, WindowTalkWidget::kSelectPackName,
                                            WindowTalkWidget::kLinePackName, WindowTalkWidget::kArrowPackName, InfoWindowTexts::kPackName,
                                            WindowInfoWidget::kPackName, WindowInfoWidget::kMarkPackName,
                                            CTextDataMan::kCommonPackName, CItemDatabase::kPackName, QuestTable::kPackName,
                                            QuestTable::kSnowPackName, WordDatabase::kPackName, MenuParams::kTutorialsPackName,
                                            MenuParams::kDocumentsPackName, MenuParams::kFishPackName,
                                            CaptionTexts::kPackName, CaptionWidget::kPackName, EventCaptionBoardWidget::kPackName,
                                            BattleGaugeWidget::kPackName, AreaPicture::kIconPackName, ButtonSigns::kPackName,
                                            ButtonSigns::kKeysPackName, LevelUpNotice::kPackName, ItemNotes::kPackName,
                                            menu_parts::kIconPackName };

    for (size_t Index = 0; Index < Pack_Count; ++Index)
    {
        m_Packs[Index] = tp::fwk::ResourceManager::GetInstance().Load(Names[Index]);
    }
}

bool GameWindows::IsLoading(void) const noexcept
{
    return std::any_of(m_Packs.begin(), m_Packs.end(), [](const auto& Pack) { return Pack && Pack->IsLoading(); });
}

/** @brief Once, when all PACKs are there. */
void GameWindows::TakeFiles(void)
{
    const bool HasAll = std::all_of(m_Packs.begin(), m_Packs.end(), [](const auto& Pack) { return Pack && Pack->IsReady(); });

    const auto Initialize = [this](RenderProcessDefault& Renderer)
    { return Renderer.Initialize(tp::gx::GxRenderSystem::GetInstance().GetDevice(), *m_Packs[Pack_Shaders]); };

    if (!HasAll || !std::ranges::all_of(m_Renderers, Initialize))
    {
        capgras::Log("the windows over a map cannot be drawn: a file is missing");
        m_bHasFailed = true;

        return;
    }

    m_Font.m_pFont = tp::tanda::FindFont(*m_Packs[Pack_Font]);
    m_Font.m_pTextures = &*m_Packs[Pack_Font];
    m_Talkers.Load(*m_Packs[Pack_TalkTexts], kTalkersFileName, m_Font.m_Language);
    RadioWindow::GetInstance().SetFiles(*m_Packs[Pack_RadioPicture], *m_Packs[Pack_RadioTexts], m_Font, m_Talkers);

    WindowTalkWidget::Files Talk;
    Talk.m_pWindow = &*m_Packs[Pack_TalkPicture];
    Talk.m_pSelect = &*m_Packs[Pack_Select];
    Talk.m_pLine = &*m_Packs[Pack_Line];
    Talk.m_pArrow = &*m_Packs[Pack_Arrow];
    CTalkWindow::GetInstance().SetFiles(Talk, *m_Packs[Pack_TalkTexts], m_Font, m_Talkers);

    CTextDataMan::GetInstance().Load(*m_Packs[Pack_CommonTexts], CTextDataMan::kCommonFileName, m_Font.m_Language);
    CItemDatabase::GetInstance().Load(*m_Packs[Pack_Items]);
    QuestTable::GetInstance().Load(*m_Packs[Pack_Quests]);
    QuestTable::GetInstance().LoadSnowQuests(*m_Packs[Pack_SnowQuests]);
    WordDatabase::GetInstance().Load(*m_Packs[Pack_Words]);
    MenuParams::GetInstance().Load(*m_Packs[Pack_Tutorials], *m_Packs[Pack_Documents], *m_Packs[Pack_Fish]);

    ScriptCaptions::GetInstance().SetFiles(*m_Packs[Pack_CaptionPicture], *m_Packs[Pack_CaptionBoard], *m_Packs[Pack_CaptionTexts],
                                           m_Font);

    BattleGauges::GetInstance().SetFiles(*m_Packs[Pack_Battle]);
    ActionMarkerRings::GetInstance().SetFiles(*m_Packs[Pack_Battle]);
    TargetMarker::GetInstance().SetFiles(*m_Packs[Pack_Battle]);
    ActionHelp::GetInstance().SetFiles(*m_Packs[Pack_Battle], m_Font);
    MiniMap::GetInstance().SetFiles(*m_Packs[Pack_Battle], *m_Packs[Pack_MapIcons], m_Font);
    ButtonSigns::GetInstance().SetFiles(*m_Packs[Pack_Signs], *m_Packs[Pack_Keys]);
    LevelUpNotice::GetInstance().SetFiles(*m_Packs[Pack_LevelUp], m_Font);
    ItemNotes::GetInstance().SetFiles(*m_Packs[Pack_ItemNotes], *m_Packs[Pack_MenuIcon], m_Font);

    WindowInfoWidget::Files Info;
    Info.m_pWindow = &*m_Packs[Pack_InfoPicture];
    Info.m_pSelect = &*m_Packs[Pack_Select];
    Info.m_pMark = &*m_Packs[Pack_Mark];
    Info.m_pFontTextures = m_Font.m_pTextures;
    Info.m_pFont = m_Font.m_pFont;
    MapInfoWindow::GetInstance().SetFiles(Info, *m_Packs[Pack_InfoTexts], m_Font.m_Language);
    m_bIsReady = true;
}

/**
 * @brief 0x14041A6F0 and 0x140419660 (read): C has the texts of A and D those of B; X brings nothing new, and for E there is no file, so
 * that what was there stays (inferred). Ours begins with B when the first map is one of those.
 */
void GameWindows::ChooseTexts(const char* pPhase)
{
    char Part = static_cast<char>(toupper(static_cast<unsigned char>(pPhase[0])));

    if (Part == '\0')
    {
        return;
    }

    Part = Part == 'C' ? 'A' : Part == 'D' ? 'B' : Part;

    if (Part != 'A' && Part != 'B')
    {
        Part = m_StoryPart != '\0' ? m_StoryPart : 'B';
    }

    if (Part != m_StoryPart)
    {
        m_StoryPart = Part;
        RadioWindow::GetInstance().SetStoryPart(Part);
        CTalkWindow::GetInstance().SetStoryPart(Part);
    }
}

void GameWindows::Finalize(void)
{
    if (m_bIsReady)
    {
        BattleGauges::GetInstance().Finalize();
        ActionMarkerRings::GetInstance().Finalize();
        TargetMarker::GetInstance().Finalize();
        ActionHelp::GetInstance().Finalize();
        MiniMap::GetInstance().Finalize();
        ButtonSigns::GetInstance().Finalize();
        LevelUpNotice::GetInstance().Finalize();
        ItemNotes::GetInstance().Finalize();
        CMovieMan::GetInstance().Finalize();
        ScriptCaptions::GetInstance().Finalize();
        MapInfoWindow::GetInstance().Finalize();
        CTextDataMan::GetInstance().Clear();
        CItemDatabase::GetInstance().Clear();
        QuestTable::GetInstance().Clear();
        WordDatabase::GetInstance().Clear();
        MenuParams::GetInstance().Clear();
        CTalkWindow::GetInstance().Finalize();
        RadioWindow::GetInstance().Finalize();

        for (RenderProcessDefault& Renderer : m_Renderers)
        {
            Renderer.Finalize();
        }
    }

    m_Packs = {};
    m_StoryPart = '\0';
    m_bIsReady = false;
    m_bHasFailed = false;
}

// ---- A frame ---------------------------------------------------------------------------------------------------------------------

void GameWindows::Update(float DeltaSeconds, const char* pPhase)
{
    if (!m_bIsReady && !m_bHasFailed && m_Packs[Pack_Shaders] && !IsLoading())
    {
        TakeFiles();
    }

    if (!m_bIsReady)
    {
        return;
    }

    ChooseTexts(pPhase);
    const MenuInput& Input = InputManager::GetInstance().GetMenuInput();
    const bool HasInfo = MapInfoWindow::GetInstance().IsOpen();
    MapInfoWindow::GetInstance().Update(Input, DeltaSeconds);

    // The information window lies over a talk and takes its buttons; that the talk waits meanwhile is inferred.
    if (!HasInfo)
    {
        PeopleTalks::GetInstance().Update();
        CTalkWindow::GetInstance().Update(Input, DeltaSeconds);
    }

    BattleGauges::GetInstance().Update(DeltaSeconds);
    ActionMarkerRings::GetInstance().Update(DeltaSeconds);
    TargetMarker::GetInstance().Update(DeltaSeconds);
    ActionHelp::GetInstance().Update(DeltaSeconds);
    MiniMap::GetInstance().Update(DeltaSeconds);
    LevelUpNotice::GetInstance().Update(DeltaSeconds);
    ItemNotes::GetInstance().Update(DeltaSeconds);
    EventCards::GetInstance().Update(DeltaSeconds);

    // Its voice goes on, but its time stands still (0x1404AAB90, read).
    if (!HasInfo && !CTalkWindow::GetInstance().IsOpen())
    {
        RadioWindow::GetInstance().Update(DeltaSeconds);
    }

    CMovieMan::GetInstance().Update(DeltaSeconds);

    // Like the radio it stands still under an information window, but not under a talk (0x1400CCAA0, read).
    if (!HasInfo)
    {
        ScriptCaptions::GetInstance().Update(DeltaSeconds);
    }
}

void GameWindows::CloseAll(void)
{
    ShopRegister::GetInstance().Clear();
    ScriptCaptions::GetInstance().Close(true);
    MapInfoWindow::GetInstance().Close();
    CTalkWindow::GetInstance().Close(true);
    RadioWindow::GetInstance().CloseAll();
    MiniMap::GetInstance().Clear();
    LevelUpNotice::GetInstance().Close();
    ItemNotes::GetInstance().Clear();
}

void GameWindows::Record(tp::rhi::CommandList& Commands, const tp::gx::PictureTarget& Picture, uint64_t Frame, Side Which)
{
    if (!m_bIsReady)
    {
        return;
    }

    std::vector<const tp::tanda::CompositionNode*> Roots; // from the lowest up; inside a layer the order is inferred

    if (Which == Side::BelowFade)
    {
        const SystemSettings& Settings = SystemSettings::GetInstance();
        const auto Gauges = BattleGauges::GetInstance().GetRoots();
        const bool ShowsPlayer = Settings.ShowsPlayerGauges() && !GameMenus::GetInstance().HidesGauges();
        Roots = { ShowsPlayer ? Gauges[0] : nullptr,
                  ShowsPlayer ? Gauges[1] : nullptr,
                  Settings.ShowsBossGauge() ? Gauges[2] : nullptr,
                  Settings.ShowsSmallMap() ? MiniMap::GetInstance().GetRoot() : nullptr,
                  Settings.ShowsHud() ? ActionHelp::GetInstance().GetRoot() : nullptr,
                  LevelUpNotice::GetInstance().GetRoot(),
                  RadioWindow::GetInstance().GetRoot(),
                  EventCards::GetInstance().GetRoot() };

        const auto Notes = ItemNotes::GetInstance().GetRoots();
        Roots.insert(Roots.end(), Notes.begin(), Notes.end());

        const auto Rings = ActionMarkerRings::GetInstance().GetRoots();
        Roots.insert(Roots.begin(), Rings.begin(), Rings.end());
        Roots.insert(Roots.begin(), Settings.ShowsHud() ? TargetMarker::GetInstance().GetRoot() : nullptr);
    }
    else
    {
        // Shops and the book show the information window themselves, for they are drawn over all of these.
        const UIManager& Menus = UIManager::GetInstance();
        const bool HasOwn = Menus.IsOpen(UIManager::Menu::Shop) || Menus.IsOpen(UIManager::Menu::Book);
        ScriptCaptions& Captions = ScriptCaptions::GetInstance();
        Roots = { m_bShowsCaptions ? Captions.GetBoard().GetRoot() : nullptr, m_bShowsCaptions ? Captions.GetRoot() : nullptr,
                  CTalkWindow::GetInstance().GetRoot(), HasOwn ? nullptr : MapInfoWindow::GetInstance().GetRoot() };
    }

    std::erase(Roots, nullptr);

    // A film covers all that is below the fade.
    CMovieMan& Movies = CMovieMan::GetInstance();
    const bool HasMovie = Which == Side::BelowFade && Movies.IsPlaying();

    if (Roots.empty() && !HasMovie)
    {
        return;
    }

    tp::fwk::tanda::RenderProcessDefault& Renderer = m_Renderers[static_cast<size_t>(Which)];
    Commands.BeginEvent(L"GameWindows");
    Renderer.BeginFrame(Frame);

    for (const tp::tanda::CompositionNode* const pRoot : Roots)
    {
        Renderer.Add(*pRoot);
    }

    if (HasMovie)
    {
        Movies.RecordUploads(Commands);
        Renderer.AddRectangle({ 0.0f, 0.0f }, kCanvas, kBlack);
    }

    if (HasMovie && Movies.HasPicture())
    {
        Renderer.Add(Movies.GetQuad(kCanvas));
    }

    Renderer.RecordUploads(Commands);
    Picture.Begin(Commands);
    Renderer.Record(Commands, kCanvas);
    Commands.EndRenderPass();
    Commands.EndEvent();
}
