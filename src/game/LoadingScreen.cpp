#include "game/LoadingScreen.h"

#include <algorithm>
#include <cstdio>
#include <iterator>
#include <numbers>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "capgras/Log.h"
#include "game/GameProgress.h"
#include "game/GameRandom.h"
#include "game/InputManager.h"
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
static constexpr const char* kOtherLayers[] = { "ani_dlc",  "ani_eend",  "ani_emil",   "ani_caine",
                                                "wait_dlc", "wait_eend", "wait_caine", "wait_emil" };

static constexpr const char* kSignLayer = "wait_icon"; // WAIT_ICON, the one that goes with Yona
static constexpr const char* kCharacterBar = "progress_bar";
static constexpr const char* kBookBar = "progress_bar_book";
static constexpr const char* kBarLayer = "bar";
static constexpr const char* kBookLayers[] = { "book_01", "book_02" };
static constexpr const char* kBookTexts[] = { "book_txt_all_01", "book_txt_all_02" };
static constexpr const char* kLineLayers[] = { "txt_01", "txt_02", "txt_03", "txt_04", "txt_05", "txt_06", "txt_07", "txt_08" };

/** @brief How the pages lie: 0x140473A30 and 0x1404738B0 (read), with the points at 0x1412E67C0. */
static constexpr tp::tanda::Vector2 kPageTargets[] = { { 1200.0f, 536.0f }, { 960.0f, 522.0f } };
static constexpr float kPagePitch = -10.0f * std::numbers::pi_v<float> / 180.0f;

/** @brief The texts of the diary, in the order of the bits in GameSaveData::m_LoadingMessages. In 0x1400C4720 (read), as the next two. */
static constexpr int32_t kStoryTexts[] = { 11921100, 11920200, 11920400, 11920600, 11920700, 11920100, 11921000, 11920800,
                                           11920000, 11920900, 11920300, 11920500, 11930000, 11930200, 11930600, 11930700,
                                           11930300, 11930400, 11930500, 11930100, 11930800, 11930900, 11931000 };

/** @brief Those of the new version, by GameSaveData::m_SnowLoadingMessages: the first, then two rows of numbers a thousand apart. */
static constexpr int32_t kFirstSnowText = 11931100;
static constexpr int32_t kSnowTexts[][2] = { { 40039000, 12 }, { 50039000, 36 } };
static constexpr int32_t kSnowTextStep = 1000;

/** @brief Before there is a game. */
static constexpr int32_t kEarlyTexts[] = { 11950000, 11950100, 11950200, 11950300, 11950400, 11950500,
                                           11950600, 11950700, 11950800, 11950900, 11951000 };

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

void LoadingScreen::ShowForTitle(void) noexcept
{
    m_bIsForTitle = true;
    Show();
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

    if (!HasAll || !m_Renderer.Initialize(GxRenderSystem::GetInstance().GetDevice(), *m_Packs[Pack_Shaders]) ||
        !m_Texts.Load(*m_Packs[Pack_Texts], CTextDataMan::kCommonFileName, m_Language))
    {
        capgras::Log("the loading screen has no picture: a file is missing");
        return;
    }

    tp::tanda::SetCommonPack(&*m_Packs[Pack_System]);
    std::unique_ptr<CompositionNode> Root = CompositionNode::Create(*m_Packs[Pack_Picture], kFileName, kComposition);
    m_pCharacter = Root ? Root->FindComposition(kCharacter) : nullptr;

    if (m_pCharacter == nullptr || !CreateBooks())
    {
        capgras::Log("the loading screen has no picture: a layer is missing");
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

bool LoadingScreen::CreateBooks(void)
{
    for (size_t Index = 0; Index < kBookCount; ++Index)
    {
        m_Books[Index].m_Texts = CompositionNode::Create(*m_Packs[Pack_Picture], kFileName, kBookTexts[Index]);
        m_Books[Index].m_Camera = { kPageTargets[Index], kPagePitch };

        if (!m_Books[Index].m_Texts)
        {
            return false;
        }
    }

    return true;
}

void LoadingScreen::ShowLayer(const char* Layer, bool IsShown) const
{
    if (NodeBase* const pNode = m_Root->Find(Layer))
    {
        pNode->SetVisible(IsShown);
    }
}

void LoadingScreen::SetLetters(CompositionNode& Root) const
{
    const UiFont Font = { m_Language, tp::tanda::FindFont(*m_Packs[Pack_Font]), &*m_Packs[Pack_Font] };
    const CompositionNode* const pSet = Root.FindComposition(kLetterSet);

    if (pSet == nullptr)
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
                Font.SetText(*pLetter, kWhiteLetter, m_Texts.Get(kLetterTexts[Index]));
                Font.SetText(*pLetter, kBlackLetter, m_Texts.Get(kLetterTexts[Index]));
            }
        }
    }
}

void LoadingScreen::ChooseLetters(bool IsWhite)
{
    CompositionNode* const pSet = m_Root->FindComposition(kLetterSet);
    const size_t Chosen = m_bHasStarted ? static_cast<size_t>(GameRandom::Get()) % std::size(kLetterMoves) : 0;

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

/** @brief What a script asks for comes once and does not count for the change. */
LoadingScreen::Page LoadingScreen::ChoosePage(void) noexcept
{
    if (m_bIsForTitle)
    {
        m_bWasDiary = false;
        m_bHasPageBefore = true;

        return Page::Character;
    }

    if (std::exchange(m_bIsSeriousAsked, false))
    {
        return Page::SeriousDiary;
    }

    if (!m_bHasStarted && m_bHasPageBefore)
    {
        return Page::Character;
    }

    m_bWasDiary = m_bHasPageBefore ? !m_bWasDiary : m_bBeginsWithDiary;
    m_bHasPageBefore = true;

    return m_bWasDiary ? Page::Diary : Page::Character;
}

void LoadingScreen::Choose(void)
{
    static constexpr int32_t kHundred = 101; // 0 to 100
    static constexpr int32_t kStandsBelow = 30;

    const bool IsWhite = std::exchange(m_IsWhite, {}).value_or(ScreenFade::GetInstance().IsWhite());
    const bool HasSign = !m_bHasStarted || m_bIsForTitle;
    m_ClearColour = IsWhite ? 1.0f : 0.0f;
    m_Progress = 0.0f;
    m_FullSeconds = 0.0f;

    if (!m_Root)
    {
        return;
    }

    m_Page = ChoosePage();
    const bool IsDiary = m_Page != Page::Character;

    ShowLayer(kWhiteLayer, IsWhite);
    ShowLayer(kBlackLayer, !IsWhite);
    ShowLayer(kBookLayers[0], m_Page == Page::Diary);
    ShowLayer(kBookLayers[1], m_Page == Page::SeriousDiary);
    ShowLayer(kCharacterBar, !IsDiary);
    ShowLayer(kBookBar, IsDiary);
    ShowLayer(kSignLayer, !IsDiary && HasSign);
    ShowLayer(kCharacter, !IsDiary && !HasSign);

    m_Root->PlayMarker("open", true);
    ChooseLetters(IsWhite);

    for (const char* pBar : { kCharacterBar, kBookBar })
    {
        if (CompositionNode* const pNode = m_Root->FindComposition(pBar))
        {
            pNode->PlayMarker("show", true);
        }
    }

    if (IsDiary)
    {
        ChooseText();
    }
    else if (HasSign)
    {
        m_Root->FindComposition(kSignLayer)->PlayMarker("show", true);
    }
    else
    {
        m_bStands = GameRandom::Get() % kHundred < kStandsBelow;
        m_MotionSeconds = 0.0f;
        Play(m_bStands ? Motion::Stand : Motion::Stumble);
    }

    m_bHasStarted = true;
}

void LoadingScreen::ChooseText(void)
{
    static constexpr std::string_view kNameTag = "<SNOW_NIER>";
    static constexpr int32_t kMostTries = 33;

    const GameSaveData& Data = GameProgress::GetInstance().GetData();
    std::vector<int32_t> Allowed;

    if (m_bHasStarted)
    {
        for (size_t Bit = 0; Bit < std::size(kStoryTexts); ++Bit)
        {
            if (((Data.m_LoadingMessages >> Bit) & 1) != 0)
            {
                Allowed.push_back(kStoryTexts[Bit]);
            }
        }

        std::vector<int32_t> SnowTexts = { kFirstSnowText };

        for (const auto& [First, Count] : kSnowTexts)
        {
            for (int32_t Index = 0; Index < Count; ++Index)
            {
                SnowTexts.push_back(First + Index * kSnowTextStep);
            }
        }

        for (size_t Bit = 0; Bit < SnowTexts.size(); ++Bit)
        {
            if (((Data.m_SnowLoadingMessages >> Bit) & 1) != 0)
            {
                Allowed.push_back(SnowTexts[Bit]);
            }
        }
    }
    else
    {
        Allowed.assign(std::begin(kEarlyTexts), std::end(kEarlyTexts));
    }

    int32_t Chosen = Allowed.empty() ? kStoryTexts[0] : Allowed.front(); // the first bit is on in every save

    for (int32_t Try = 0; Try < kMostTries && Allowed.size() > 1; ++Try)
    {
        Chosen = Allowed[static_cast<size_t>(GameRandom::Get()) % Allowed.size()];

        if (Chosen != m_LastText)
        {
            break;
        }
    }

    m_LastText = Chosen;
    std::string Text = m_Texts.Get(Chosen);

    for (size_t Tag = Text.find(kNameTag); Tag != std::string::npos; Tag = Text.find(kNameTag))
    {
        Text.replace(Tag, kNameTag.size(), Data.m_PlayerName);
    }

    CompositionNode& Texts = *m_Books[m_Page == Page::Diary ? 0 : 1].m_Texts;
    const UiFont Font = { m_Language, tp::tanda::FindFont(*m_Packs[Pack_Font]), &*m_Packs[Pack_Font] };
    const auto* const pFirst = dynamic_cast<const tp::tanda::TextNode*>(Texts.Find(kLineLayers[0]));

    if (pFirst == nullptr || Font.m_pFont == nullptr)
    {
        return;
    }

    const std::vector<std::string_view> Lines = pFirst->BreakText(Text, *Font.m_pFont, Font.GetLineBreak());

    for (size_t Line = 0; Line < std::size(kLineLayers); ++Line)
    {
        Font.SetText(Texts, kLineLayers[Line], Line < Lines.size() ? std::string(Lines[Line]) : std::string());
    }

    Texts.PlayMarker("open", true);
}

void LoadingScreen::UpdateBar(void)
{
    static constexpr float kMostWhileLoading = 0.95f;
    static constexpr float kStep = 0.01f;
    static constexpr int32_t kOneIn = 10; // frames

    // Nothing moves before the picture is all there. That retail grows it once a frame, however many there are, is as read.
    if (!m_Root->IsAtMarker("open") && m_Phase == Phase::Shown && m_Progress <= kMostWhileLoading &&
        (m_Progress == 0.0f || GameRandom::Get() % kOneIn == 0))
    {
        m_Progress += kStep;
    }

    for (const char* pBar : { kCharacterBar, kBookBar })
    {
        const CompositionNode* const pOuter = m_Root->FindComposition(pBar);

        if (CompositionNode* const pInner = pOuter != nullptr ? pOuter->FindComposition(kBarLayer) : nullptr)
        {
            pInner->SetTimeShare(m_Progress);
        }
    }
}

bool LoadingScreen::IsReadyToClose(float DeltaSeconds)
{
    static constexpr float kLeastDiarySeconds = 5.0f;
    static constexpr float kLettersStay = 0.5f;

    if (m_Page == Page::Character || m_ShownSeconds >= kLeastDiarySeconds)
    {
        return true;
    }

    // All is loaded, and whoever has read enough may go on.
    const bool WasWaiting = m_FullSeconds >= kLettersStay;
    m_FullSeconds += DeltaSeconds;

    if (!WasWaiting && m_FullSeconds >= kLettersStay)
    {
        for (const char* pLayer : { kLetterSet, kCharacterBar, kBookBar })
        {
            if (CompositionNode* const pNode = m_Root->FindComposition(pLayer))
            {
                pNode->PlayMarker("close");
            }
        }
    }

    return InputManager::GetInstance().GetMenuInput().m_bHasAnyButton;
}

void LoadingScreen::End(void)
{
    m_Phase = Phase::Off;
    m_bIsForTitle = false;
    capgras::Log("the loading screen was there for %.1f seconds, %llu pictures", m_ShownSeconds, m_DrawnFrames - m_FirstFrame);
}

void LoadingScreen::Close(void)
{
    m_Phase = Phase::Closes;
    m_Root->PlayMarker("close");

    for (const Book& Closed : m_Books)
    {
        Closed.m_Texts->PlayMarker("close");
    }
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

    if (!m_Root || m_bStands || !m_pCharacter->IsVisible())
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
            m_BlankSeconds = std::exchange(m_NextBlank, 0.0f);
            Choose();
        }
    }

    if (m_Phase == Phase::Shown && m_BlankSeconds > 0.0f)
    {
        m_BlankSeconds -= Frame.m_DeltaSeconds;
        m_ShownSeconds += Frame.m_DeltaSeconds;

        if (m_bIsHideAsked)
        {
            m_bIsHideAsked = false;
            m_BlankSeconds = 0.0f;
            End(); // there was no picture yet that would have to go
        }

        return;
    }

    // It fades in to the end before it goes: the bar has to be full first, and gets its value only then. Whoever waits asks in every frame.
    if (m_Phase == Phase::Fills && IsReadyToClose(Frame.m_DeltaSeconds))
    {
        Close();
    }
    else if (m_bIsHideAsked && m_Phase == Phase::Shown && !m_Root)
    {
        End(); // its files have come too late
    }
    else if (m_bIsHideAsked && m_Phase == Phase::Shown && !m_Root->IsAtMarker("open"))
    {
        m_Phase = Phase::Fills;
        m_Progress = 1.0f;
    }

    m_bIsHideAsked = m_bIsHideAsked && m_Phase == Phase::Shown;

    m_ShownSeconds += Frame.m_DeltaSeconds;

    if (m_Phase == Phase::Off || !m_Root)
    {
        return;
    }

    Move(Frame.m_DeltaSeconds);
    UpdateBar();
    m_Root->UpdateTree(Frame.m_DeltaSeconds);

    for (const Book& Shown : m_Books)
    {
        Shown.m_Texts->UpdateTree(Frame.m_DeltaSeconds);
    }

    if (m_Phase == Phase::Closes && m_Root->IsAtMarker("hide"))
    {
        End();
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

    const bool HasPicture = m_Root != nullptr && m_BlankSeconds <= 0.0f;
    List->Reset();
    tp::gx::GxCentral::GetInstance().RecordInitCommands(*List);

    if (HasPicture)
    {
        m_Renderer.BeginFrame(Frame.m_Index);
        m_Renderer.Add(*m_Root);

        if (m_Page != Page::Character)
        {
            const Book& Open = m_Books[m_Page == Page::Diary ? 0 : 1];
            m_Renderer.Add(*Open.m_Texts, Open.m_Camera);
        }

        m_Renderer.RecordUploads(*List);
    }

    List->ClearTarget(Graphics.GetLinearBackBufferTargets(), Colour);

    if (HasPicture)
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
    m_Books = {};
    m_Root.reset();
    m_Renderer.Finalize();
    tp::tanda::SetCommonPack(nullptr);
    m_Packs = {};
    m_bIsPrepared = false;

    return true;
}
