#include "game/TitleScreen.h"

#include <cstring>
#include <optional>

#include "capgras/Log.h"
#include "game/TaskSound.h"
#include "libtp/fwk/ResourceManager.h"
#include "libtp/gx/GxCentral.h"
#include "libtp/gx/GxRenderSystem.h"

using tp::fwk::tanda::RenderProcessDefault;
using tp::gx::GxRenderSystem;
using tp::tanda::CompositionNode;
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

static constexpr TitleNode kAllNodes[] = {
    TitleNode::Title,   TitleNode::MenuList, TitleNode::Button1,    TitleNode::Button2,  TitleNode::Button3,        TitleNode::Button4,
    TitleNode::Warning, TitleNode::Warning2, TitleNode::SquareEnix, TitleNode::Toylogic, TitleNode::LogoBackground, TitleNode::Fade,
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

/** @brief The PACK that brings a language's font with it: the table at 0x140AC6180 (read). */
static const char* GetLanguagePackName(TextLanguage Language)
{
    switch (Language)
    {
    case TextLanguage::Japanese:
        return "ui/lang/lang_jp";
    case TextLanguage::SimplifiedChinese:
        return "ui/lang/lang_cn_s";
    case TextLanguage::TraditionalChinese:
        return "ui/lang/lang_cn_o";
    case TextLanguage::Korean:
        return "ui/lang/lang_kr";
    default:
        return "ui/lang/lang_en";
    }
}

/** @brief The first font among the packs that Pack depends on; null when there is none. 0x1408392A0 (read). */
static const ResFontSdf* FindFont(const tp::res::ResourcePack& Pack)
{
    for (const auto& Entry : Pack.GetDepends())
    {
        if (!Entry.m_Pack)
        {
            continue;
        }

        for (const auto& File : Entry.m_Pack->GetResources())
        {
            if (const auto* Font = dynamic_cast<const ResFontSdf*>(File.get()))
            {
                return Font;
            }
        }
    }

    return nullptr;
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
        m_Packs[GetLanguagePackName(m_Language)] = {};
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

    for (const TitleNode Node : kAllNodes)
    {
        const TitleNodePath Path = GetTitleNodePath(Node);
        const char* Rest = Path.m_Layer;
        TakeFirst(Rest);
        m_Nodes[Node] = dynamic_cast<CompositionNode*>(FindByPath(m_Roots[Path.m_Pack].get(), Rest));

        if (m_Nodes[Node] == nullptr)
        {
            capgras::Log("%s has no composition %s", Path.m_Pack, Path.m_Layer);
            return false;
        }
    }

    return true;
}

/**
 * @brief What TitleMenuBaseWidget does when it is made, 0x1404F1C00 (read). The other text of the title, tag_txt, is for a player's name
 * that the PC version never sets, so it stays empty.
 */
void TitleScreen::SetTexts(void)
{
    const tp::res::ResourcePack& LanguagePack = *m_Packs[GetLanguagePackName(m_Language)];
    const ResFontSdf* Font = FindFont(LanguagePack);
    auto* Copyright = dynamic_cast<TextNode*>(FindByPath(FindNode(TitleNode::Title), "txt_all/copyright_txt"));

    if (Font == nullptr || Copyright == nullptr ||
        !m_Texts.Load(*m_Packs[CTextDataMan::kCommonPackName], CTextDataMan::kCommonFileName, m_Language))
    {
        capgras::Log("the title screen has no copyright line: a font, a text or its layer is missing");
        return;
    }

    Copyright->SetText(m_Texts.Get(kCopyrightText), *Font, LanguagePack);
}

void TitleScreen::SetWindowFiles(void)
{
    const tp::res::ResourcePack& LanguagePack = *m_Packs[GetLanguagePackName(m_Language)];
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

    m_SceneView.Finalize();
    m_Scene.Finalize();
    m_Menu.reset();
    m_WindowWidget.HideWindow();
    m_Nodes.clear();
    m_Roots.clear();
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
    static constexpr TitleNode kButtons[] = { TitleNode::Button1, TitleNode::Button2, TitleNode::Button3, TitleNode::Button4 };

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

    if (m_WindowWidget.GetRoot() != nullptr)
    {
        m_WindowWidget.GetRoot()->UpdateTree(Frame.m_DeltaSeconds);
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

    // Above everything else.
    if (m_WindowWidget.GetRoot() != nullptr)
    {
        m_Renderer.Add(*m_WindowWidget.GetRoot());
    }

    List.Reset();
    List.BeginEvent(L"TitleScreen");
    tp::gx::GxCentral::GetInstance().RecordInitCommands(List);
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
