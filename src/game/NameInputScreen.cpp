#include "game/NameInputScreen.h"

#include <algorithm>
#include <iterator>

#include <Windows.h>

#include "capgras/Log.h"
#include "game/TaskSound.h"
#include "game/TextInput.h"
#include "libtp/fwk/ResourceManager.h"
#include "libtp/gx/GxCentral.h"
#include "libtp/gx/GxRenderSystem.h"

using tp::fwk::tanda::RenderProcessDefault;
using tp::gx::GxRenderSystem;
using tp::tanda::CompositionNode;
using tp::tanda::NodeBase;

static constexpr const char* kFileName = "input_name.tanda";
static constexpr const char* kComposition = "input_name";
static constexpr const char* kWindowLayer = "window_name";  // NAME_INPUT_PARTS in the widget's parameters
static constexpr const char* kHeadingLayer = "info_txt";    // TITLE_TEXT, a text in a composition of the same name
static constexpr const char* kFieldLayer = "input_txt";
static constexpr const char* kNameLayer = "name_txt";       // INPUT_TEXT
static constexpr const char* kLetterCountLayer = "num_01";  // NUMERATOR
static constexpr const char* kMostLettersLayer = "num_02";  // DENOMINATOR
static constexpr const char* kSlashLayer = "slash";
static constexpr const char* kMaskLayer = "txt_mask"; // it is there to cut something else out, which is not built
static constexpr const char* kOtherLayers[] = { "window_yesno", "window_rename", "savedata" };
static constexpr const char* kOtherWindowLayers[] = { "window_conversion_all", "wait_icon" };
static constexpr int32_t kYesText = 6102500;
static constexpr int32_t kNoText = 6102600;

static void HideLayer(const CompositionNode& Owner, const char* Layer)
{
    if (NodeBase* const pNode = Owner.Find(Layer))
    {
        pNode->SetVisible(false);
    }
}

NameInputScreen::NameInputScreen(const InputManager& Input)
    : m_Input(Input), m_QuestionWidget([](InfoWindowSound Sound) { TaskSound::GetInstance().PlaySe(static_cast<uint32_t>(Sound)); }),
      m_Question(m_QuestionWidget)
{
}

/** @brief Called every frame until the files are there. */
bool NameInputScreen::OnInitialize(State)
{
    if (!m_Packs[Pack_Picture])
    {
        const char* const Names[Pack_Count] = { kPackName,
                                                RenderProcessDefault::kShaderPackName,
                                                GetFontPackName(m_Font.m_Language),
                                                CTextDataMan::kCommonPackName,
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
        capgras::Log("the question for the name cannot be shown");
        return true;
    }

    TextInput::GetInstance().Start();
    m_Sequence = std::make_unique<NameInputRootSequence>(*this, m_Font.m_Language, m_ForbiddenName);
    m_Sequence->SetAnswerJudged(m_bIsJudged);
    m_Sequence->Start();
    m_Root->PlayMarker("open", true);
    m_pWindow->PlayMarker("open", true);

    return true;
}

bool NameInputScreen::CreatePicture(void)
{
    static constexpr uint32_t kListMemorySize = 0x100000;

    tp::rhi::Device& Device = GxRenderSystem::GetInstance().GetDevice();
    const bool HasAll = std::all_of(m_Packs.begin(), m_Packs.end(), [](const auto& Pack) { return Pack->IsReady(); });

    if (!HasAll || !m_Renderer.Initialize(Device, *m_Packs[Pack_Shaders]) ||
        !m_Texts.Load(*m_Packs[Pack_Texts], CTextDataMan::kCommonFileName, m_Font.m_Language))
    {
        return false;
    }

    m_Font.m_pFont = tp::tanda::FindFont(*m_Packs[Pack_Font]);
    m_Font.m_pTextures = &*m_Packs[Pack_Font];

    m_Root = CompositionNode::Create(*m_Packs[Pack_Picture], kFileName, kComposition);
    m_pWindow = m_Root ? m_Root->FindComposition(kWindowLayer) : nullptr;
    m_pField = m_pWindow != nullptr ? m_pWindow->FindComposition(kFieldLayer) : nullptr;
    const CompositionNode* const pHeading = m_pWindow != nullptr ? m_pWindow->FindComposition(kHeadingLayer) : nullptr;

    const std::string Heading = m_HeadingText != 0 ? m_Texts.Get(m_HeadingText) : GetText(NameText::Heading);

    if (m_pField == nullptr || pHeading == nullptr || !m_Font.SetText(*pHeading, kHeadingLayer, Heading))
    {
        return false;
    }

    for (const char* pLayer : kOtherLayers)
    {
        HideLayer(*m_Root, pLayer);
    }

    for (const char* pLayer : kOtherWindowLayers)
    {
        HideLayer(*m_pWindow, pLayer);
    }

    HideLayer(*m_pField, kMaskLayer);
    m_Font.SetText(*m_pField, kSlashLayer, "/");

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

bool NameInputScreen::OnFinalize(void)
{
    GxRenderSystem::GetInstance().GetDevice().WaitIdle(); // the last picture may still be drawn on the other thread
    TextInput::GetInstance().Stop();

    for (tp::rhi::RefPtr<tp::rhi::CommandList>& List : m_Lists)
    {
        List.Reset();
    }

    m_Sequence.reset();
    m_QuestionWidget.HideWindow();
    m_pField = nullptr;
    m_pWindow = nullptr;
    m_Root.reset();
    m_Renderer.Finalize();
    m_Packs = {};

    return true;
}

void NameInputScreen::ShowName(const std::string& Name, int32_t Letters, int32_t MostLetters)
{
    m_Font.SetText(*m_pField, kNameLayer, Name);
    m_Font.SetText(*m_pField, kLetterCountLayer, std::to_string(Letters));
    m_Font.SetText(*m_pField, kMostLettersLayer, std::to_string(MostLetters));
}

/** @brief 0x14047FCA0 (read). */
bool NameInputScreen::HasLetters(const std::string& Name) const
{
    const auto Length = static_cast<int>(Name.size());
    std::wstring Letters(static_cast<size_t>(MultiByteToWideChar(CP_UTF8, 0, Name.data(), Length, nullptr, 0)), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, Name.data(), Length, Letters.data(), static_cast<int>(Letters.size()));

    const auto HasLetter = [this](wchar_t Letter)
    { return Letter == L' ' || m_Font.m_pFont->FindGlyph(static_cast<uint32_t>(Letter)) != nullptr; };

    return std::all_of(Letters.begin(), Letters.end(), HasLetter);
}

void NameInputScreen::OpenWindow(const std::string& Text, bool HasChoices)
{
    static constexpr int32_t kLinesOfMessage = 2;
    static constexpr int32_t kLinesOfQuestion = 3; // with one for the answers

    InfoWindowText Shown;
    Shown.m_Text = Text;
    Shown.m_LineCount = HasChoices ? kLinesOfQuestion : kLinesOfMessage;

    if (HasChoices)
    {
        Shown.m_Choices = { m_Texts.Get(kYesText), m_Texts.Get(kNoText) };
    }

    m_bHasChoices = HasChoices;
    m_pWindow->PlayMarker("close");
    m_Question.Open(Shown);
}

void NameInputScreen::ShowField(void)
{
    m_pWindow->PlayMarker("open", true);
}

NameInputView::Answer NameInputScreen::GetAnswer(void) const
{
    if (m_Question.IsOpen())
    {
        return Answer::Pending;
    }

    return m_bHasChoices && m_Question.GetChoice() == 0 ? Answer::Yes : Answer::No;
}

void NameInputScreen::Close(void)
{
    TextInput::GetInstance().Stop();
    m_Root->PlayMarker("close");
}

bool NameInputScreen::IsGone(void) const
{
    return m_Root->IsAtMarker("hide");
}

bool NameInputScreen::IsListening(void) const noexcept
{
    const bool IsFieldActive = m_Sequence != nullptr && m_Sequence->IsTyping() && !m_Question.IsOpen() && m_TypedText.empty();

    return IsFieldActive || m_Question.IsWaiting();
}

void NameInputScreen::OnUpdate(const tp::fwk::FrameInfo& Frame)
{
    if (m_bHasFailed || !m_Sequence)
    {
        return;
    }

    if (m_Sequence->IsTyping() && !m_TypedText.empty())
    {
        TextInput::GetInstance().Add(std::exchange(m_TypedText, {}));
    }

    // The window is asked first: what closes it shall not count for the field in the same frame.
    const bool WasOpen = m_Question.IsOpen();
    m_Question.Update(m_Input.GetMenuInput(), Frame.m_DeltaSeconds);
    m_Sequence->Type(TextInput::GetInstance().Take());
    m_Sequence->Update(WasOpen ? MenuInput() : m_Input.GetMenuInput(), Frame.m_DeltaSeconds);

    m_Root->UpdateTree(Frame.m_DeltaSeconds);

    if (m_QuestionWidget.GetRoot() != nullptr)
    {
        m_QuestionWidget.GetRoot()->UpdateTree(Frame.m_DeltaSeconds);
    }
}

void NameInputScreen::OnDrawUpdate(const tp::fwk::FrameInfo& Frame)
{
    static constexpr float kBlack[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
    static constexpr tp::tanda::Vector2 kCanvasSize = { 1920.0f, 1080.0f };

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
    List.ClearTarget(Graphics.GetLinearBackBufferTargets(), kBlack);
    List.BeginRenderPass(Graphics.GetLinearBackBufferTargets());
    List.SetViewports({ &Viewport, 1 });
    m_Renderer.Record(List, kCanvasSize);
    List.EndRenderPass();

    Graphics.GetDevice().ExecuteCommandList(List);
    ++m_DrawnFrames;
}
