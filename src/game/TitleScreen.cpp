#include "game/TitleScreen.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <optional>
#include <utility>

#include "capgras/Log.h"
#include "game/CMovieMan.h"
#include "game/GameSaveDataManager.h"
#include "game/TaskSound.h"
#include "libtp/fwk/ResourceManager.h"
#include "libtp/gx/GxCentral.h"
#include "libtp/gx/GxRenderSystem.h"

using tp::fwk::tanda::RenderProcessDefault;
using tp::gx::GxRenderSystem;
using tp::tanda::CompositionNode;
using tp::tanda::FindFont;
using tp::tanda::NodeBase;
using tp::tanda::ResFontSdf;
using tp::tanda::TextNode;

static constexpr uint32_t kListMemorySize = 0x100000;
static constexpr float kBlack[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
static constexpr char kPathSeparator = '/';
static constexpr int32_t kCopyrightText = 30300000; // 0x1404F1C00

/** @brief The files of the yes/no windows. Retail has them all the time; here they come with the title. */
static constexpr const char* kWindowPacks[] = { InfoWindowTexts::kPackName, WindowInfoWidget::kPackName, WindowInfoWidget::kSelectPackName,
                                                WindowInfoWidget::kMarkPackName };

/** @brief One node of every file the title shows, in the order of drawing: the black picture, the logos, the title. */
static constexpr TitleNode kDrawOrder[] = { TitleNode::Fade, TitleNode::LogoBackground, TitleNode::Title };

/** @brief The buttons of the menu, from the top. */
static constexpr TitleNode kButtons[] = { TitleNode::Button1, TitleNode::Button2, TitleNode::Button3, TitleNode::Button4,
                                          TitleNode::Button5 };

static constexpr const char* kMenuListLayer = "menu_list";

static constexpr TitleNode kAllNodes[] = {
    TitleNode::Title,   TitleNode::MenuList, TitleNode::Button1,    TitleNode::Button2,  TitleNode::Button3,        TitleNode::Button4,
    TitleNode::Warning, TitleNode::Warning2, TitleNode::SquareEnix, TitleNode::Toylogic, TitleNode::LogoBackground, TitleNode::Fade,
    TitleNode::Button5,
};

/** @brief The part of a path before the first separator, which is then taken off. */
static std::string TakeFirst(const char*& Path)
{
    const char* End = strchr(Path, kPathSeparator);
    const std::string First = End != nullptr ? std::string(Path, End) : std::string(Path);
    Path = End != nullptr ? End + 1 : Path + strlen(Path);

    return First;
}

/** @brief The node at the end of a path below Root; Root itself for an empty path, null when there is none. */
static NodeBase* FindByPath(NodeBase* Root, const char* Path)
{
    NodeBase* Found = Root;

    while (Found != nullptr && *Path != '\0')
    {
        const std::string Name = TakeFirst(Path);
        const auto* Parent = dynamic_cast<const CompositionNode*>(Found);
        Found = Parent != nullptr ? Parent->Find(Name.c_str()) : nullptr;
    }

    return Found;
}

TitleScreen::TitleScreen(const InputManager& Input, TitleMenuRootSequence::StartMode Mode, TextLanguage Language,
                         const TitleSaveInfo& Saves)
    : m_Input(Input), m_StartMode(Mode), m_Language(Language), m_Saves(Saves),
      m_WindowWidget([this](InfoWindowSound Sound) { PlaySe(static_cast<TitleSound>(Sound)); }), m_Window(m_WindowWidget)
{
}

bool TitleScreen::FailWith(const std::string& Reason)
{
    capgras::Log("the title screen: %s", Reason.c_str());
    m_bFailed = true;

    return true; // there is nothing to wait for
}

/** @brief Called every frame until the files are there. */
bool TitleScreen::OnInitialize(State)
{
    if (m_Packs.empty())
    {
        m_Packs[RenderProcessDefault::kShaderPackName] = {};
        m_Packs[GetFontPackName(m_Language)] = {};
        m_Packs[CTextDataMan::kCommonPackName] = {};

        for (const TitleNode Node : kDrawOrder)
        {
            m_Packs[GetTitleNodePath(Node).m_Pack] = {};
        }

        for (const char* Name : kWindowPacks)
        {
            m_Packs[Name] = {};
        }

        for (auto& [Name, Pack] : m_Packs)
        {
            Pack = tp::fwk::ResourceManager::GetInstance().Load(Name.c_str());
        }

        if (HasScene() && (!m_Scene.Initialize(m_Saves.m_Endings) || !m_SceneView.Initialize(m_Scene)))
        {
            return FailWith("its 3D scene cannot be drawn");
        }
    }

    m_Scene.Update(0.0f); // takes the level in as its PACKs come

    if (HasScene() && m_Scene.HasFailed())
    {
        return FailWith("its 3D scene cannot be loaded");
    }

    if (m_Scene.IsLoading() || m_SceneView.IsLoading())
    {
        return false;
    }

    for (const auto& [Name, Pack] : m_Packs)
    {
        if (Pack && Pack->IsLoading())
        {
            return false;
        }
    }

    for (const auto& [Name, Pack] : m_Packs)
    {
        if (!Pack || !Pack->IsReady())
        {
            return FailWith(Name + " cannot be loaded");
        }
    }

    tp::rhi::Device& Device = GxRenderSystem::GetInstance().GetDevice();

    if (!m_Renderer.Initialize(Device, *m_Packs[RenderProcessDefault::kShaderPackName]) || !CreateNodes())
    {
        return FailWith("it cannot be drawn");
    }

    SetTexts();
    SetWindowFiles();

    for (tp::rhi::RefPtr<tp::rhi::CommandList>& List : m_Lists)
    {
        List = Device.CreateCommandList(kListMemorySize);
    }

    m_Menu = std::make_unique<TitleMenuRootSequence>(*this, m_Language, m_Saves);
    m_Menu->Start(m_StartMode);

    return true;
}

bool TitleScreen::CreateNodes(void)
{
    for (const TitleNode Node : kDrawOrder)
    {
        const TitleNodePath Path = GetTitleNodePath(Node);
        const char* Rest = Path.m_Layer;
        const std::string Composition = TakeFirst(Rest);

        // The menu's file is not called like its PACK, title_menu, but title.tanda, as its composition.
        std::unique_ptr<CompositionNode> Root = CompositionNode::Create(*m_Packs[Path.m_Pack], (Composition + ".tanda").c_str(),
                                                                        Composition.c_str());

        if (!Root)
        {
            return false;
        }

        m_Roots[Path.m_Pack] = std::move(Root);
    }

    if (!CreateFifthButton())
    {
        return false;
    }

    for (const TitleNode Node : kAllNodes)
    {
        const TitleNodePath Path = GetTitleNodePath(Node);
        const char* Rest = Path.m_Layer;
        TakeFirst(Rest);
        CompositionNode* const pRoot = Node == TitleNode::Button5 ? m_FifthButton.get() : m_Roots[Path.m_Pack].get();
        m_Nodes[Node] = dynamic_cast<CompositionNode*>(FindByPath(pRoot, Rest));

        if (m_Nodes[Node] == nullptr)
        {
            capgras::Log("%s has no composition %s", Path.m_Pack, Path.m_Layer);
            return false;
        }
    }

    return true;
}

bool TitleScreen::CreateFifthButton(void)
{
    static constexpr const char* kLastButtonLayer = "menu_btn_04";
    static constexpr float kRowHeight = 50.0f; // from the third button to the fourth

    const TitleNodePath Path = GetTitleNodePath(TitleNode::Title);
    const std::string FileName = std::string(Path.m_Layer) + ".tanda";
    m_FifthButton = CompositionNode::Create(*m_Packs[Path.m_Pack], FileName.c_str(), Path.m_Layer);

    CompositionNode* const pList = m_FifthButton ? m_FifthButton->FindComposition(kMenuListLayer) : nullptr;
    CompositionNode* const pButton = pList != nullptr ? pList->FindComposition(kLastButtonLayer) : nullptr;

    if (pButton == nullptr)
    {
        return false;
    }

    for (const std::unique_ptr<NodeBase>& Child : m_FifthButton->GetChildren())
    {
        Child->SetVisible(Child.get() == pList);
    }

    for (const std::unique_ptr<NodeBase>& Child : pList->GetChildren())
    {
        Child->SetVisible(Child.get() == pButton);
    }

    pButton->SetOffset({ 0.0f, kRowHeight });

    return true;
}

/**
 * @brief What TitleMenuBaseWidget does when it is made, 0x1404F1C00 (read). The other text of the title, tag_txt, is for a player's name
 * that the PC version never sets, so it stays empty.
 */
void TitleScreen::SetTexts(void)
{
    const tp::res::ResourcePack& LanguagePack = *m_Packs[GetFontPackName(m_Language)];
    const ResFontSdf* Font = FindFont(LanguagePack);
    auto* Copyright = dynamic_cast<TextNode*>(FindByPath(FindNode(TitleNode::Title), "txt_all/copyright_txt"));

    if (Font == nullptr || Copyright == nullptr ||
        !m_Texts.Load(*m_Packs[CTextDataMan::kCommonPackName], CTextDataMan::kCommonFileName, m_Language))
    {
        capgras::Log("the title screen has no copyright line: a font, a text or its layer is missing");
        return;
    }

    m_pFont = Font;
    Copyright->SetText(m_Texts.Get(kCopyrightText), *Font, LanguagePack);
}

void TitleScreen::SetWindowFiles(void)
{
    const tp::res::ResourcePack& LanguagePack = *m_Packs[GetFontPackName(m_Language)];
    m_WindowTexts.Load(*m_Packs[InfoWindowTexts::kPackName], m_Language);

    WindowInfoWidget::Files Files;
    Files.m_pWindow = &*m_Packs[WindowInfoWidget::kPackName];
    Files.m_pSelect = &*m_Packs[WindowInfoWidget::kSelectPackName];
    Files.m_pMark = &*m_Packs[WindowInfoWidget::kMarkPackName];
    Files.m_pFontTextures = &LanguagePack;
    Files.m_pFont = FindFont(LanguagePack);
    m_WindowWidget.SetFiles(Files);
}

bool TitleScreen::OnFinalize(void)
{
    GxRenderSystem::GetInstance().GetDevice().WaitIdle(); // the last picture may still be drawn on the other thread

    for (tp::rhi::RefPtr<tp::rhi::CommandList>& List : m_Lists)
    {
        List.Reset();
    }

    CMovieMan::GetInstance().Finalize();
    m_SceneView.Finalize();
    m_Scene.Finalize();
    m_Menu.reset();
    m_WindowWidget.HideWindow();
    m_Nodes.clear();
    m_Roots.clear();
    m_FifthButton.reset();
    m_pFont = nullptr;
    m_Renderer.Finalize();
    m_Packs.clear();

    return true;
}

CompositionNode* TitleScreen::FindNode(TitleNode Node) const
{
    const auto Found = m_Nodes.find(Node);

    return Found != m_Nodes.end() ? Found->second : nullptr;
}

void TitleScreen::PlayMarker(TitleNode Node, TitleMarker Marker, bool IsForced)
{
    if (!FindNode(Node)->PlayMarker(GetTitleMarkerName(Marker), IsForced))
    {
        capgras::Log("%s has no marker %s", GetTitleNodePath(Node).m_Layer, GetTitleMarkerName(Marker));
    }

    // The fifth button comes and goes with the four.
    if (Node == TitleNode::Title)
    {
        m_FifthButton->PlayMarker(GetTitleMarkerName(Marker), IsForced);
    }
    else if (Node == TitleNode::MenuList)
    {
        m_FifthButton->FindComposition(kMenuListLayer)->PlayMarker(GetTitleMarkerName(Marker), IsForced);
    }
}

bool TitleScreen::IsAtMarker(TitleNode Node, TitleMarker Marker) const
{
    return FindNode(Node)->IsAtMarker(GetTitleMarkerName(Marker));
}

void TitleScreen::SetLayerVisible(TitleNode Node, const char* Layer, bool IsVisible)
{
    NodeBase* Found = FindByPath(FindNode(Node), Layer);

    if (Found == nullptr)
    {
        capgras::Log("%s has no layer %s", GetTitleNodePath(Node).m_Layer, Layer);
        return;
    }

    Found->SetVisible(IsVisible);
}

/** @brief The whole area of a button's composition. Retail has hit layers for this (0x140089DF0), which are not read yet. */
int32_t TitleScreen::FindButtonAt(float X, float Y) const
{
    for (int32_t Index = 0; Index < static_cast<int32_t>(std::size(kButtons)); ++Index)
    {
        if (FindNode(kButtons[Index])->Contains({ X * kCanvasSize.m_X, Y * kCanvasSize.m_Y }))
        {
            return Index;
        }
    }

    return -1;
}

void TitleScreen::PlaySe(TitleSound Sound)
{
    TaskSound::GetInstance().PlaySe(static_cast<uint32_t>(Sound));
}

void TitleScreen::PlayBgm(uint32_t Number)
{
    TaskSound::GetInstance().PlayBgm(Number);
}

void TitleScreen::StopBgm(float Seconds)
{
    TaskSound::GetInstance().StopBgm(Seconds);
}

void TitleScreen::OpenWindow(uint32_t TextNumber)
{
    const std::optional<InfoWindowText> Text = m_WindowTexts.Find(TextNumber);

    if (Text.has_value())
    {
        m_Window.Open(*Text);
        return;
    }

    capgras::Log("the information window %u has no text", TextNumber);
}

void TitleScreen::OpenDialog(TitleDialog Dialog)
{
    m_bShowsMessage = false;
    OpenWindow(static_cast<uint32_t>(Dialog));
}

void TitleScreen::OpenMessage(TitleMessage Message)
{
    m_bShowsMessage = true;
    OpenWindow(static_cast<uint32_t>(Message));
}

/** @brief 0x1404EF770 (read). A window that cannot be shown is answered as the player mostly would. */
DialogAnswer TitleScreen::GetDialogAnswer(TitleDialog Dialog)
{
    if (m_Window.GetChoice() != InfoWindow::kNoChoice)
    {
        return static_cast<DialogAnswer>(m_Window.GetChoice());
    }

    return m_Window.IsOpen() ? DialogAnswer::Pending : TitleMenuView::GetDialogAnswer(Dialog);
}

void TitleScreen::StartMovie(const char* pName)
{
    m_bHasMovie = CMovieMan::GetInstance().Load(pName);
}

/** @brief Without the cover that a film in the game gets: here nothing would take it away again. */
void TitleScreen::SkipMovie(void)
{
    CMovieMan::GetInstance().Stop();
    m_bHasMovie = false;
}

void TitleScreen::UpdateMovie(float DeltaSeconds)
{
    CMovieMan& Movies = CMovieMan::GetInstance();

    if (!m_bHasMovie || !Movies.IsReady())
    {
        return;
    }

    if (!Movies.IsPlaying())
    {
        Movies.Play();
    }

    Movies.Update(DeltaSeconds);

    if (Movies.IsAtEnd())
    {
        SkipMovie();
    }
}

void TitleScreen::OnUpdate(const tp::fwk::FrameInfo& Frame)
{
    if (m_bFailed)
    {
        return;
    }

    m_Menu->Update(m_Input.GetMenuInput(), Frame.m_DeltaSeconds);
    m_Window.Update(m_Input.GetMenuInput(), Frame.m_DeltaSeconds);
    m_Scene.Update(Frame.m_DeltaSeconds);
    m_SceneSeconds += Frame.m_DeltaSeconds;

    for (const auto& [Name, Root] : m_Roots)
    {
        Root->UpdateTree(Frame.m_DeltaSeconds);
    }

    m_FifthButton->UpdateTree(Frame.m_DeltaSeconds);
    UpdateMovie(Frame.m_DeltaSeconds);

    if (m_WindowWidget.GetRoot() != nullptr)
    {
        m_WindowWidget.GetRoot()->UpdateTree(Frame.m_DeltaSeconds);
    }
}

void TitleScreen::AddLine(const std::string& Text, float Left, float Baseline, uint8_t Size, Look How, bool IsCentred)
{
    static constexpr std::array<float, 3> kColors[] = { { 0.90f, 0.88f, 0.84f }, { 0.01f, 0.01f, 0.01f }, { 0.42f, 0.41f, 0.39f } };

    if (m_pFont == nullptr)
    {
        return;
    }

    tp::tanda::TextSource Style = {};
    std::ranges::copy(kColors[static_cast<size_t>(How)], Style.m_Color);
    Style.m_ScaleX = 1.0f;
    Style.m_ScaleY = 1.0f;
    Style.m_Size = Size;
    Style.m_AlignX = IsCentred ? tp::tanda::TextAlignX::Center : tp::tanda::TextAlignX::Left;
    m_Renderer.AddText(Text, Style, *m_pFont, *m_Packs[GetFontPackName(m_Language)], { Left, Baseline });
}

void TitleScreen::AddChapterButton(void)
{
    static constexpr const char* kText = "Chapters";
    static constexpr uint8_t kSize = 28;
    static constexpr int16_t kTracking = 220;
    static constexpr float kBaselineShare = 0.36f; // of the size, below the middle

    /** @brief The pictures that the others have, for the place and how much of them is seen, and how bright they are. */
    struct Picture
    {
        const char* m_Path;
        float m_Brightness;
        bool m_bGlows;
    };

    static constexpr Picture kPictures[] = { { "off_txtimg/off_setting_02en", 0.085f, false },
                                             { "on_txtimg/on_setting_02en", 0.69f, true },
                                             { "enter_txtimg/on_setting_02en", 0.69f, true } };

    // The glow is in the others' pictures; here the word is drawn some times more around itself, hardly seen each time.
    static constexpr float kGlowPixels = 3.0f;
    static constexpr float kGlowOpacity = 0.10f;
    static constexpr int32_t kGlowSide = 1;

    if (m_pFont == nullptr)
    {
        return;
    }

    for (int32_t Button = 0; Button < TitleMenuRootSequence::kButtonCount; ++Button)
    {
        if (m_Menu->GetButtonText(Button) != TitleText::Chapters)
        {
            continue;
        }

        for (const Picture& Next : kPictures)
        {
            const NodeBase* const pLike = FindByPath(FindNode(kButtons[Button]), Next.m_Path);

            if (pLike == nullptr || !pLike->GetOwner()->IsDrawn() || pLike->GetOpacity() <= 0.0f)
            {
                continue;
            }

            const tp::tanda::Vector2 Size = pLike->GetSize();
            const tp::tanda::Vector2 Middle = pLike->GetWorld().Apply({ Size.m_X / 2.0f, Size.m_Y / 2.0f });

            tp::tanda::TextSource Style = {};
            std::ranges::fill(Style.m_Color, Next.m_Brightness);
            Style.m_ScaleX = 1.0f;
            Style.m_ScaleY = 1.0f;
            Style.m_Size = kSize;
            Style.m_Tracking = kTracking;
            Style.m_AlignX = tp::tanda::TextAlignX::Center;

            const tp::res::ResourcePack& Pack = *m_Packs[GetFontPackName(m_Language)];
            const tp::tanda::Vector2 Place = { Middle.m_X, Middle.m_Y + kBaselineShare * kSize };

            for (int32_t Row = -kGlowSide; Next.m_bGlows && Row <= kGlowSide; ++Row)
            {
                for (int32_t Column = -kGlowSide; Column <= kGlowSide; ++Column)
                {
                    const tp::tanda::Vector2 Around = { Place.m_X + static_cast<float>(Column) * kGlowPixels,
                                                        Place.m_Y + static_cast<float>(Row) * kGlowPixels };
                    m_Renderer.AddText(kText, Style, *m_pFont, Pack, Around, pLike->GetOpacity() * kGlowOpacity);
                }
            }

            m_Renderer.AddText(kText, Style, *m_pFont, Pack, Place, pLike->GetOpacity());
        }
    }
}

void TitleScreen::AddRow(const std::string& Text, const std::string& State, const ChapterMenu::Box& Place, Look How)
{
    static constexpr std::array<float, 4> kChosenRow = { 0.86f, 0.84f, 0.78f, 1.0f };
    static constexpr float kIndent = 20.0f;
    static constexpr float kStateLeft = 560.0f; // from the left of the row
    static constexpr float kLetters = 34.0f;    // from the top of the row to the line
    static constexpr uint8_t kSize = 28;

    if (How == Look::Chosen)
    {
        m_Renderer.AddRectangle({ Place.m_Left, Place.m_Top }, { Place.m_Right, Place.m_Bottom }, kChosenRow);
    }

    AddLine(Text, Place.m_Left + kIndent, Place.m_Top + kLetters, kSize, How);
    AddLine(State, Place.m_Left + kStateLeft, Place.m_Top + kLetters, kSize, How);
}

/** @brief A place as the game calls it, in the language of the texts. */
std::string TitleScreen::GetPlaceName(int32_t Text) const
{
    static constexpr std::string_view kNameTag = "<NIER>";
    static constexpr const char* kUsualName = "NIER";

    if (Text == 0)
    {
        return "The end";
    }

    std::string Name = m_Texts.Get(Text);

    if (const size_t Tag = Name.find(kNameTag); Tag != std::string::npos)
    {
        const std::string Player = GameSaveDataManager::GetInstance().FindNewestName();
        Name.replace(Tag, kNameTag.size(), Player.empty() ? kUsualName : Player);
    }

    return Name;
}

/** @brief With its number: the title that the game has for it, or else the place. */
std::string TitleScreen::GetChapterName(int32_t Number) const
{
    const Chapter& Which = Chapters::GetAll()[static_cast<size_t>(Number)];

    return std::to_string(Number + 1) + ".  " + GetPlaceName(Which.m_TitleText != 0 ? Which.m_TitleText : Which.m_PlaceText);
}

static constexpr float kHeadingLine = 140.0f;
static constexpr float kColumnLine = 236.0f;
static constexpr uint8_t kHeadingSize = 48;
static constexpr uint8_t kColumnSize = 28;

void TitleScreen::AddChapters(void)
{
    static constexpr std::array<float, 4> kBehind = { 0.0f, 0.0f, 0.0f, 1.0f };
    static constexpr float kKeysLine = 1000.0f;
    static constexpr uint8_t kKeysSize = 22;

    const ChapterMenu& Chapters = m_Menu->GetChapters();
    const bool IsList = Chapters.GetPage() == ChapterMenu::Page::Chapters;
    m_Renderer.AddRectangle({ 0.0f, 0.0f }, kCanvasSize, kBehind);

    if (IsList)
    {
        AddLine("Chapters", kCanvasSize.m_X / 2.0f, kHeadingLine, kHeadingSize, Look::Usual, true);

        for (int32_t Number = 0; Number < static_cast<int32_t>(Chapters::GetAll().size()); ++Number)
        {
            const Chapter& Next = Chapters::GetAll()[static_cast<size_t>(Number)];
            const ChapterMenu::Box Place = ChapterMenu::GetChapterBox(Number);
            AddRow(GetChapterName(Number), "", Place, Number == Chapters.GetSelection() ? Look::Chosen : Look::Usual);

            if (Number == 0 || Next.m_bIsSecondHalf != Chapters::GetAll()[static_cast<size_t>(Number) - 1].m_bIsSecondHalf)
            {
                // The game has no names for its halves; these are what the Japanese cast list calls them (shounenki, seinenki).
                AddLine(Next.m_bIsSecondHalf ? "Young Adulthood" : "Boyhood", Place.m_Left, kColumnLine, kColumnSize, Look::Unusable);
            }
        }
    }
    else
    {
        AddTasks();
    }

    const bool HasPad = m_Input.IsPadInUse();
    AddLine(HasPad ? (IsList ? "A: begin    B: back" : "A: change, begin    B: back")
                   : (IsList ? "Enter, click: begin    Esc: back" : "Enter, click: change, begin    Esc: back"),
            kCanvasSize.m_X / 2.0f, kKeysLine, kKeysSize, Look::Unusable, true);
}

/** @brief The name of the place that a task leads to, and whether it is the second time there. */
static std::pair<int32_t, bool> FindTaskPlace(StoryTask Task) noexcept
{
    const std::span<const Chapter> All = Chapters::GetAll();
    const auto Mine = std::ranges::find(All, Task, &Chapter::m_Task);

    const bool IsAgain = std::any_of(All.begin(), Mine, [Mine](const Chapter& Before)
                                     { return Before.m_Task != StoryTask_None && Before.m_PlaceText == Mine->m_PlaceText; });

    return { Mine->m_PlaceText, IsAgain };
}

void TitleScreen::AddTasks(void)
{
    const ChapterMenu& Chapters = m_Menu->GetChapters();
    AddLine(GetChapterName(Chapters.GetChapterNumber()), kCanvasSize.m_X / 2.0f, kHeadingLine, kHeadingSize, Look::Usual, true);
    AddLine("What is done before it", ChapterMenu::GetTaskBox(0).m_Left, kColumnLine, kColumnSize, Look::Unusable);

    for (int32_t Row = 0; Row < ChapterMenu::kTaskRowCount; ++Row)
    {
        const ChapterMenu::TaskRow Next = Chapters.GetTaskRow(Row);
        const Look How = Row == Chapters.GetSelection() ? Look::Chosen : Next.m_bCanChange ? Look::Usual : Look::Unusable;

        if (Next.m_Task == StoryTask_None)
        {
            AddRow("Begin", "", ChapterMenu::GetTaskBox(Row), How);
            continue;
        }

        const auto [PlaceText, IsAgain] = FindTaskPlace(Next.m_Task);
        AddRow(GetPlaceName(PlaceText) + (IsAgain ? ", again" : ""), Next.m_bIsDone ? "done" : "not yet", ChapterMenu::GetTaskBox(Row), How);
    }
}

void TitleScreen::OnDrawUpdate(const tp::fwk::FrameInfo& Frame)
{
    if (m_bFailed)
    {
        return;
    }

    GxRenderSystem& Graphics = GxRenderSystem::GetInstance();
    const tp::rhi::SwapchainDesc& Window = Graphics.GetSwapchain().GetDesc();
    const D3D11_VIEWPORT Viewport = { 0.0f, 0.0f, static_cast<float>(Window.m_Width), static_cast<float>(Window.m_Height), 0.0f, 1.0f };
    tp::rhi::CommandList& List = *m_Lists[Frame.m_Index % kFramesInFlight];

    m_Renderer.BeginFrame(Frame.m_Index);

    for (const TitleNode Node : kDrawOrder)
    {
        m_Renderer.Add(*m_Roots[GetTitleNodePath(Node).m_Pack]);
    }

    m_Renderer.Add(*m_FifthButton);
    AddChapterButton();

    if (m_Menu->GetState() == TitleMenuRootSequence::State::Chapters)
    {
        AddChapters();
    }

    if (m_bHasMovie && CMovieMan::GetInstance().IsPlaying())
    {
        m_Renderer.AddRectangle({ 0.0f, 0.0f }, kCanvasSize, { 0.0f, 0.0f, 0.0f, 1.0f });
    }

    if (m_bHasMovie && CMovieMan::GetInstance().HasPicture())
    {
        m_Renderer.Add(CMovieMan::GetInstance().GetQuad(kCanvasSize));
    }

    // Above everything else.
    if (m_WindowWidget.GetRoot() != nullptr)
    {
        m_Renderer.Add(*m_WindowWidget.GetRoot());
    }

    List.Reset();
    List.BeginEvent(L"TitleScreen");
    tp::gx::GxCentral::GetInstance().RecordInitCommands(List);
    CMovieMan::GetInstance().RecordUploads(List);
    m_Renderer.RecordUploads(List);

    List.ClearTarget(Graphics.GetLinearBackBufferTargets(), kBlack);
    m_SceneView.Record(List, m_SceneSeconds, Window.m_Width, Window.m_Height);
    List.BeginRenderPass(Graphics.GetLinearBackBufferTargets());
    List.SetViewports({ &Viewport, 1 });
    m_Renderer.Record(List, kCanvasSize);
    List.EndRenderPass();
    List.EndEvent();

    Graphics.GetDevice().ExecuteCommandList(List);
    ++m_DrawnFrames;
}
