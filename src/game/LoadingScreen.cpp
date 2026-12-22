#include "game/LoadingScreen.h"

#include <algorithm>
#include <cstdio>
#include <iterator>
#include <string>

#include "capgras/Log.h"
#include "game/GameRandom.h"
#include "game/ScreenFade.h"
#include "game/TextDataMan.h"
#include "game/UiFont.h"
#include "libtp/fwk/ResourceManager.h"
#include "libtp/gx/GxCentral.h"
#include "libtp/gx/GxRenderSystem.h"

using tp::fwk::tanda::RenderProcessDefault;
using tp::gx::GxRenderSystem;
using tp::tanda::CompositionNode;
using tp::tanda::NodeBase;

static constexpr const char* kSystemPackName = "ui/system";
static constexpr const char* kFileName = "load.tanda";
static constexpr const char* kComposition = "load";
static constexpr const char* kBlackLayer = "bg_b"; // BG_BLACK and BG_WHITE in the widget's parameters
static constexpr const char* kWhiteLayer = "bg_w";

/**
 * @brief Who is seen: Yona, as long as nobody goes with the player. Later in the story it is one of those who do, and on the way to ending
 * E somebody else again (0x1400C4410, read).
 */
static constexpr const char* kCharacter = "ani_yona";
static constexpr const char* kMotionLayers[] = { "yo_stand", "yo_walk", "yo_run", "yo_stumble" };

/** @brief Every layer of the composition that is not part of this page. */
static constexpr const char* kOtherLayers[] = { "progress_bar", "progress_bar_book", "book_01",   "book_02",  "ani_dlc",
                                                "ani_eend",     "ani_emil",          "ani_caine", "wait_dlc", "wait_eend",
                                                "wait_caine",   "wait_emil",         "wait_icon" };

/** @brief Where the letters are: each way to move has a composition in this one. The second has another one in it. */
static constexpr const char* kLetterSet = "txt_anim_set";
static constexpr const char* kLetterMoves[] = { "txt_anim01", "txt_anim02", "txt_anim03" };
static constexpr const char* kInnerLetters = "txt_anim02_spin";
static constexpr const char* kWhiteLetter = "alphabet_w";
static constexpr const char* kBlackLetter = "alphabet_b";

/** @brief A text of one letter each. 0x140BD69B0; the files have a place for a twelfth. */
static constexpr int32_t kLetterTexts[] = { 11800500, 11800600, 11800700, 11800800, 11800900, 11801000,
                                            11801100, 11801200, 11801300, 11801400, 11801500 };

/** @brief The composition of a place for a letter, 1 to 12; null when there is none. */
static CompositionNode* FindLetter(const CompositionNode& Move, size_t Number)
{
    const CompositionNode* const pInner = Move.FindComposition(kInnerLetters);
    char Name[sizeof("txt_00")];
    snprintf(Name, sizeof(Name), "txt_%02u", static_cast<uint32_t>(Number));

    return (pInner != nullptr ? *pInner : Move).FindComposition(Name);
}

LoadingScreen& LoadingScreen::GetInstance(void)
{
    static LoadingScreen s_Instance;

    return s_Instance;
}

void LoadingScreen::Show(void) noexcept
{
    m_bIsShowAsked = true;
    m_bIsHideAsked = false;
}

void LoadingScreen::Hide(void) noexcept
{
    m_bIsShowAsked = false;
    m_bIsHideAsked = true;
}

void LoadingScreen::Prepare(void)
{
    if (m_bIsPrepared)
    {
        return;
    }

    if (!m_Packs[Pack_Picture])
    {
        const char* const Names[Pack_Count] = { kPackName, kSystemPackName, RenderProcessDefault::kShaderPackName,
                                                GetFontPackName(m_Language), CTextDataMan::kCommonPackName };

        std::transform(std::begin(Names), std::end(Names), m_Packs.begin(),
                       [](const char* pName) { return tp::fwk::ResourceManager::GetInstance().Load(pName); });
    }

    if (std::any_of(m_Packs.begin(), m_Packs.end(), [](const auto& Pack) { return Pack->IsLoading(); }))
    {
        return;
    }

    m_bIsPrepared = true;
    const bool HasAll = std::all_of(m_Packs.begin(), m_Packs.end(), [](const auto& Pack) { return Pack->IsReady(); });

    if (!HasAll || !m_Renderer.Initialize(GxRenderSystem::GetInstance().GetDevice(), *m_Packs[Pack_Shaders]))
    {
        capgras::Log("the loading screen has no picture: a file is missing");
        return;
    }

    tp::tanda::SetCommonPack(&*m_Packs[Pack_System]);
    std::unique_ptr<CompositionNode> Root = CompositionNode::Create(*m_Packs[Pack_Picture], kFileName, kComposition);
    m_pCharacter = Root ? Root->FindComposition(kCharacter) : nullptr;

    if (m_pCharacter == nullptr)
    {
        capgras::Log("the loading screen has no layer %s", kCharacter);
        return;
    }

    for (const char* Layer : kOtherLayers)
    {
        if (NodeBase* const pNode = Root->Find(Layer))
        {
            pNode->SetVisible(false);
        }
    }

    for (size_t Index = 0; Index < m_Motions.size(); ++Index)
    {
        m_Motions[Index] = m_pCharacter->FindComposition(kMotionLayers[Index]);
    }

    SetLetters(*Root);
    m_Root = std::move(Root);
}

void LoadingScreen::SetLetters(CompositionNode& Root) const
{
    CTextDataMan Texts;
    const UiFont Font = { m_Language, tp::tanda::FindFont(*m_Packs[Pack_Font]), &*m_Packs[Pack_Font] };
    const CompositionNode* const pSet = Root.FindComposition(kLetterSet);

    if (pSet == nullptr || !Texts.Load(*m_Packs[Pack_Texts], CTextDataMan::kCommonFileName, m_Language))
    {
        capgras::Log("the loading screen has no letters");
        return;
    }

    for (const char* pMove : kLetterMoves)
    {
        for (size_t Index = 0; Index < std::size(kLetterTexts); ++Index)
        {
            if (const CompositionNode* const pLetter = FindLetter(*pSet->FindComposition(pMove), Index + 1))
            {
                Font.SetText(*pLetter, kWhiteLetter, Texts.Get(kLetterTexts[Index]));
                Font.SetText(*pLetter, kBlackLetter, Texts.Get(kLetterTexts[Index]));
            }
        }
    }
}

void LoadingScreen::ChooseLetters(bool IsWhite)
{
    CompositionNode* const pSet = m_Root->FindComposition(kLetterSet);
    const size_t Chosen = static_cast<size_t>(GameRandom::Get()) % std::size(kLetterMoves);

    if (pSet == nullptr)
    {
        return;
    }

    pSet->PlayMarker("open", true);

    for (size_t Move = 0; Move < std::size(kLetterMoves); ++Move)
    {
        CompositionNode& Letters = *pSet->FindComposition(kLetterMoves[Move]);
        Letters.SetVisible(Move == Chosen);
        Letters.PlayMarker("show", true);

        for (size_t Index = 0; Index < std::size(kLetterTexts); ++Index)
        {
            if (const CompositionNode* const pLetter = FindLetter(Letters, Index + 1))
            {
                pLetter->Find(kWhiteLetter)->SetVisible(!IsWhite);
                pLetter->Find(kBlackLetter)->SetVisible(IsWhite);
            }
        }
    }
}

void LoadingScreen::Play(Motion Wanted)
{
    for (size_t Index = 0; Index < m_Motions.size(); ++Index)
    {
        if (m_Motions[Index] != nullptr)
        {
            m_Motions[Index]->SetVisible(Index == static_cast<size_t>(Wanted));
        }
    }

    if (CompositionNode* const pMotion = m_Motions[static_cast<size_t>(Wanted)])
    {
        pMotion->PlayMarker(Wanted == Motion::Stand ? "in" : "show", true);
    }

    // Who stumbles is not faded in again.
    m_pCharacter->PlayMarker(Wanted == Motion::Stumble ? "show" : "open", true);
    m_Motion = Wanted;
}

void LoadingScreen::Choose(void)
{
    static constexpr int32_t kHundred = 101; // 0 to 100
    static constexpr int32_t kStandsBelow = 30;

    capgras::NotBuilt(0x1400C4720, "the loading screen's page of a diary, and its bar");
    const bool IsWhite = ScreenFade::GetInstance().IsWhite();
    m_ClearColour = IsWhite ? 1.0f : 0.0f;

    if (!m_Root)
    {
        return;
    }

    m_Root->Find(kWhiteLayer)->SetVisible(IsWhite);
    m_Root->Find(kBlackLayer)->SetVisible(!IsWhite);
    m_Root->PlayMarker("open", true);
    ChooseLetters(IsWhite);
    m_bStands = GameRandom::Get() % kHundred < kStandsBelow;
    m_MotionSeconds = 0.0f;
    Play(m_bStands ? Motion::Stand : Motion::Stumble);
}

/** @brief Whether a motion has played to its end, or once more: the markers behind its own say so. After 0x1404718E0 (read in part). */
bool LoadingScreen::IsAtEnd(Motion Playing) const noexcept
{
    const CompositionNode* const pMotion = m_Motions[static_cast<size_t>(Playing)];

    return pMotion == nullptr || !pMotion->IsAtMarker("show");
}

/**
 * Who moves walks or runs for 3 to 50 seconds, stumbles, and goes on. Who stands does so all the time. Retail lets a step or a run end
 * first, and has a second picture for who has stood for a while.
 */
void LoadingScreen::Move(float DeltaSeconds)
{
    static constexpr int32_t kHundred = 101;
    static constexpr int32_t kRunsUpTo = 50;
    static constexpr float kLeastSeconds = 3.0f;
    static constexpr int32_t kMostMoreSeconds = 47;

    if (!m_Root || m_bStands)
    {
        return;
    }

    if (m_Motion == Motion::Stumble)
    {
        if (IsAtEnd(Motion::Stumble))
        {
            Play(GameRandom::Get() % kHundred <= kRunsUpTo ? Motion::Run : Motion::Walk);
            m_MotionSeconds = kLeastSeconds + static_cast<float>(GameRandom::Get() % (kMostMoreSeconds + 1));
        }

        return;
    }

    m_MotionSeconds -= DeltaSeconds;

    if (m_MotionSeconds <= 0.0f)
    {
        Play(Motion::Stumble);
    }
}

void LoadingScreen::OnUpdate(const tp::fwk::FrameInfo& Frame)
{
    const bool HadPicture = m_Root != nullptr;
    Prepare();

    // The first screen of all may be asked for before its files are there.
    if (!HadPicture && m_Root && m_Phase == Phase::Shown)
    {
        Choose();
    }

    if (m_bIsShowAsked)
    {
        m_bIsShowAsked = false;

        if (m_Phase != Phase::Shown)
        {
            m_Phase = Phase::Shown;
            m_FirstFrame = m_DrawnFrames;
            m_ShownSeconds = 0.0f;
            Choose();
        }
    }

    // It fades in to the end before it goes: retail's bar has to be full first, and gets its value only then (0x1400C3CE0, 0x1400C5960).
    if (m_bIsHideAsked && !(m_Phase == Phase::Shown && m_Root && m_Root->IsAtMarker("open")))
    {
        m_bIsHideAsked = false;

        if (m_Phase == Phase::Shown)
        {
            m_Phase = m_Root ? Phase::Closes : Phase::Off;

            if (m_Root)
            {
                m_Root->PlayMarker("close");
            }
        }
    }

    m_ShownSeconds += Frame.m_DeltaSeconds;

    if (m_Phase == Phase::Off || !m_Root)
    {
        return;
    }

    Move(Frame.m_DeltaSeconds);
    m_Root->UpdateTree(Frame.m_DeltaSeconds);

    if (m_Phase == Phase::Closes && m_Root->IsAtMarker("hide"))
    {
        m_Phase = Phase::Off;
        capgras::Log("the loading screen was there for %.1f seconds, %llu pictures", m_ShownSeconds, m_DrawnFrames - m_FirstFrame);
    }
}

void LoadingScreen::OnDrawUpdate(const tp::fwk::FrameInfo& Frame)
{
    static constexpr uint32_t kListMemorySize = 0x100000; // the frame's first list also gets what the renderer has to set up
    static constexpr tp::tanda::Vector2 kCanvasSize = { 1920.0f, 1080.0f };

    if (m_Phase == Phase::Off)
    {
        return;
    }

    GxRenderSystem& Graphics = GxRenderSystem::GetInstance();
    const tp::rhi::SwapchainDesc& Window = Graphics.GetSwapchain().GetDesc();
    const D3D11_VIEWPORT Viewport = { 0.0f, 0.0f, static_cast<float>(Window.m_Width), static_cast<float>(Window.m_Height), 0.0f, 1.0f };
    const float Colour[4] = { m_ClearColour, m_ClearColour, m_ClearColour, 1.0f };
    tp::rhi::RefPtr<tp::rhi::CommandList>& List = m_Lists[Frame.m_Index % kFramesInFlight];

    if (!List)
    {
        List = Graphics.GetDevice().CreateCommandList(kListMemorySize);
    }

    List->Reset();
    tp::gx::GxCentral::GetInstance().RecordInitCommands(*List);

    if (m_Root)
    {
        m_Renderer.BeginFrame(Frame.m_Index);
        m_Renderer.Add(*m_Root);
        m_Renderer.RecordUploads(*List);
    }

    List->ClearTarget(Graphics.GetLinearBackBufferTargets(), Colour);

    if (m_Root)
    {
        List->BeginRenderPass(Graphics.GetLinearBackBufferTargets());
        List->SetViewports({ &Viewport, 1 });
        m_Renderer.Record(*List, kCanvasSize);
        List->EndRenderPass();
    }

    Graphics.GetDevice().ExecuteCommandList(*List);
    ++m_DrawnFrames;
}

/** @brief The render system is idle by now, so nothing recorded is still in use. */
bool LoadingScreen::OnFinalize(void)
{
    for (tp::rhi::RefPtr<tp::rhi::CommandList>& List : m_Lists)
    {
        List.Reset();
    }

    m_Motions = {};
    m_pCharacter = nullptr;
    m_Root.reset();
    m_Renderer.Finalize();
    tp::tanda::SetCommonPack(nullptr);
    m_Packs = {};
    m_bIsPrepared = false;

    return true;
}
