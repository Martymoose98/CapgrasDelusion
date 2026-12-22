#include "game/GameOverScreen.h"

#include <algorithm>
#include <iterator>
#include <string>

#include "capgras/Log.h"
#include "game/TaskSound.h"
#include "libtp/fwk/ResourceManager.h"
#include "libtp/gx/GxCentral.h"
#include "libtp/gx/GxRenderSystem.h"

using tp::fwk::tanda::RenderProcessDefault;
using tp::gx::GxRenderSystem;
using tp::tanda::CompositionNode;
using tp::tanda::NodeBase;

static constexpr tp::tanda::Vector2 kCanvasSize = { 1920.0f, 1080.0f };
static constexpr const char* kFileName = "game_over.tanda";
static constexpr const char* kComposition = "game_over";
static constexpr const char* kHeadingLayer = "game_over_txt";
static constexpr const char* kButtonLayers[] = { "menu_btn_01", "menu_btn_02" };
static constexpr const char* kWordLayers[] = { "on_txtimg", "off_txtimg", "enter_txtimg" };
static constexpr const char* kAgainWord = "continue"; // each as a picture, with the language behind it
static constexpr const char* kTitleWord = "exit";

/** @brief The end of a picture's name in each language, by TextLanguage. In 0x140453B70 (read) with the widget's parameters. */
static const char* GetWordEnding(TextLanguage Language) noexcept
{
    switch (Language)
    {
    case TextLanguage::English:
        return "_02en";
    case TextLanguage::French:
        return "_03fr";
    case TextLanguage::German:
        return "_04de";
    case TextLanguage::Italian:
        return "_05it";
    case TextLanguage::Spanish:
        return "_06es";
    case TextLanguage::SimplifiedChinese:
        return "_08cs";
    case TextLanguage::TraditionalChinese:
        return "_09ct";
    case TextLanguage::Korean:
        return "_10ha";
    default:
        return "";
    }
}

GameOverScreen::GameOverScreen(const InputManager& Input)
    : m_Input(Input), m_QuestionWidget([](InfoWindowSound Sound) { TaskSound::GetInstance().PlaySe(static_cast<uint32_t>(Sound)); }),
      m_Question(m_QuestionWidget)
{
}

GameOverRootSequence::Result GameOverScreen::GetResult(void) const noexcept
{
    if (m_bHasFailed)
    {
        return GameOverRootSequence::Result::Again;
    }

    return m_Sequence != nullptr ? m_Sequence->GetResult() : GameOverRootSequence::Result::None;
}

/** @brief Called every frame until the files are there. */
bool GameOverScreen::OnInitialize(State)
{
    if (!m_Packs[Pack_Picture])
    {
        const char* const Names[Pack_Count] = { kPackName,
                                                RenderProcessDefault::kShaderPackName,
                                                GetFontPackName(m_Font.m_Language),
                                                InfoWindowTexts::kPackName,
                                                WindowInfoWidget::kPackName,
                                                WindowInfoWidget::kSelectPackName,
                                                WindowInfoWidget::kMarkPackName };

        std::transform(std::begin(Names), std::end(Names), m_Packs.begin(),
                       [](const char* pName) { return tp::fwk::ResourceManager::GetInstance().Load(pName); });
    }

    if (std::any_of(m_Packs.begin(), m_Packs.end(), [](const auto& Pack) { return Pack->IsLoading(); }))
    {
        return false;
    }

    m_bHasFailed = !CreatePicture();

    if (m_bHasFailed)
    {
        capgras::Log("the menu after the player's death cannot be shown: the game goes on");
        return true;
    }

    m_Sequence = std::make_unique<GameOverRootSequence>(*this);
    m_Sequence->Start();
    m_Root->PlayMarker("open", true);

    return true;
}

bool GameOverScreen::CreatePicture(void)
{
    static constexpr uint32_t kListMemorySize = 0x100000;

    tp::rhi::Device& Device = GxRenderSystem::GetInstance().GetDevice();
    const bool HasAll = std::all_of(m_Packs.begin(), m_Packs.end(), [](const auto& Pack) { return Pack->IsReady(); });

    if (!HasAll || !m_Renderer.Initialize(Device, *m_Packs[Pack_Shaders]) ||
        !m_WindowTexts.Load(*m_Packs[Pack_WindowTexts], m_Font.m_Language))
    {
        return false;
    }

    m_Font.m_pFont = tp::tanda::FindFont(*m_Packs[Pack_Font]);
    m_Font.m_pTextures = &*m_Packs[Pack_Font];
    m_Root = CompositionNode::Create(*m_Packs[Pack_Picture], kFileName, kComposition);

    if (!m_Root)
    {
        return false;
    }

    for (size_t Button = 0; Button < kButtonCount; ++Button)
    {
        m_Buttons[Button] = m_Root->FindComposition(kButtonLayers[Button]);

        if (m_Buttons[Button] == nullptr)
        {
            return false;
        }

        ShowWord(*m_Buttons[Button], Button != 0);
    }

    // The words of the heading are the file's own, the same in every language.
    if (const auto* const pHeading = dynamic_cast<const tp::tanda::TextNode*>(m_Root->Find(kHeadingLayer)))
    {
        const char* const pText = pHeading->GetLayer()->GetSource<tp::tanda::TextSource>().m_Text.Get();
        m_Font.SetText(*m_Root, kHeadingLayer, pText != nullptr ? pText : "");
    }

    WindowInfoWidget::Files Files;
    Files.m_pWindow = &*m_Packs[Pack_Window];
    Files.m_pSelect = &*m_Packs[Pack_Select];
    Files.m_pMark = &*m_Packs[Pack_Mark];
    Files.m_pFontTextures = m_Font.m_pTextures;
    Files.m_pFont = m_Font.m_pFont;
    m_QuestionWidget.SetFiles(Files);

    for (tp::rhi::RefPtr<tp::rhi::CommandList>& List : m_Lists)
    {
        List = Device.CreateCommandList(kListMemorySize);
    }

    return true;
}

/** @brief Of the 18 pictures in each of a button's three looks one is left. 0x140453B70 (read). */
void GameOverScreen::ShowWord(const CompositionNode& Button, bool IsTitle) const
{
    const std::string Word = std::string(IsTitle ? kTitleWord : kAgainWord) + GetWordEnding(m_Font.m_Language);

    for (const char* pLayer : kWordLayers)
    {
        const CompositionNode* const pLook = Button.FindComposition(pLayer);

        if (pLook == nullptr)
        {
            continue;
        }

        const NodeBase* const pWanted = pLook->Find(Word.c_str());

        for (const std::unique_ptr<NodeBase>& Picture : pLook->GetChildren())
        {
            Picture->SetVisible(Picture.get() == pWanted);
        }
    }
}

bool GameOverScreen::OnFinalize(void)
{
    GxRenderSystem::GetInstance().GetDevice().WaitIdle(); // the last picture may still be drawn on the other thread

    for (tp::rhi::RefPtr<tp::rhi::CommandList>& List : m_Lists)
    {
        List.Reset();
    }

    m_Sequence.reset();
    m_QuestionWidget.HideWindow();
    m_Buttons = {};
    m_Root.reset();
    m_Renderer.Finalize();
    m_Packs = {};
    m_bHasFailed = false;

    return true;
}

void GameOverScreen::SetChosen(int32_t Button, bool IsChosen)
{
    m_Buttons[static_cast<size_t>(Button)]->PlayMarker(IsChosen ? "select" : "normal");
}

void GameOverScreen::PlayEnter(int32_t Button)
{
    m_Buttons[static_cast<size_t>(Button)]->PlayMarker("enter", true);
}

int32_t GameOverScreen::FindButtonAt(float X, float Y) const
{
    const tp::tanda::Vector2 Point = { X * kCanvasSize.m_X, Y * kCanvasSize.m_Y };
    const auto Found =
        std::find_if(m_Buttons.begin(), m_Buttons.end(), [&Point](const CompositionNode* pButton) { return pButton->Contains(Point); });

    return Found != m_Buttons.end() ? static_cast<int32_t>(Found - m_Buttons.begin()) : -1;
}

void GameOverScreen::OpenQuestion(void)
{
    static constexpr uint32_t kReallyLeave = 2264; // of the information windows

    m_Question.Open(m_WindowTexts.Find(kReallyLeave).value_or(InfoWindowText()));
}

void GameOverScreen::PlaySe(GameOverSound Sound)
{
    TaskSound::GetInstance().PlaySe(static_cast<uint32_t>(Sound));
}

void GameOverScreen::Close(void)
{
    m_Root->PlayMarker("close");
}

bool GameOverScreen::IsGone(void) const
{
    return m_Root->IsAtMarker("hide");
}

bool GameOverScreen::IsListening(void) const noexcept
{
    const bool IsMenuActive = m_Sequence != nullptr && m_Sequence->IsChoosing() && !m_Question.IsOpen() && m_Root->IsAtMarker("show");

    return IsMenuActive || m_Question.IsWaiting();
}

void GameOverScreen::OnUpdate(const tp::fwk::FrameInfo& Frame)
{
    if (m_bHasFailed || !m_Sequence)
    {
        return;
    }

    // The question is asked first: what closes it shall not count for the menu in the same frame.
    const bool WasOpen = m_Question.IsOpen();
    m_Question.Update(m_Input.GetMenuInput(), Frame.m_DeltaSeconds);
    m_Sequence->Update(WasOpen ? MenuInput() : m_Input.GetMenuInput(), Frame.m_DeltaSeconds);
    m_Root->UpdateTree(Frame.m_DeltaSeconds);

    if (m_QuestionWidget.GetRoot() != nullptr)
    {
        m_QuestionWidget.GetRoot()->UpdateTree(Frame.m_DeltaSeconds);
    }
}

void GameOverScreen::OnDrawUpdate(const tp::fwk::FrameInfo& Frame)
{
    if (m_bHasFailed || !m_Root)
    {
        return;
    }

    GxRenderSystem& Graphics = GxRenderSystem::GetInstance();
    const tp::rhi::SwapchainDesc& Window = Graphics.GetSwapchain().GetDesc();
    const D3D11_VIEWPORT Viewport = { 0.0f, 0.0f, static_cast<float>(Window.m_Width), static_cast<float>(Window.m_Height), 0.0f, 1.0f };
    tp::rhi::CommandList& List = *m_Lists[Frame.m_Index % kFramesInFlight];

    m_Renderer.BeginFrame(Frame.m_Index);
    m_Renderer.Add(*m_Root);

    if (m_QuestionWidget.GetRoot() != nullptr)
    {
        m_Renderer.Add(*m_QuestionWidget.GetRoot());
    }

    List.Reset();
    tp::gx::GxCentral::GetInstance().RecordInitCommands(List);
    m_Renderer.RecordUploads(List);
    List.BeginRenderPass(Graphics.GetLinearBackBufferTargets());
    List.SetViewports({ &Viewport, 1 });
    m_Renderer.Record(List, kCanvasSize);
    List.EndRenderPass();

    Graphics.GetDevice().ExecuteCommandList(List);
}
