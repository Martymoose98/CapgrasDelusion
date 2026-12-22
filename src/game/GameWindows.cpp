#include "game/GameWindows.h"

#include <algorithm>
#include <cctype>

#include "capgras/Log.h"
#include "game/CScriptMan.h"
#include "game/RadioWindow.h"
#include "libtp/fwk/ResourceManager.h"
#include "libtp/gx/GxRenderSystem.h"
#include "libtp/tanda/ResFontSdf.h"

using tp::fwk::tanda::RenderProcessDefault;

static constexpr const char* kTalkPackName = "snow/text/talk_all";
static constexpr const char* kTalkersFileName = "talker_name.tnd";

/** @brief The canvas of all compositions. */
static constexpr tp::tanda::Vector2 kCanvas = { 1920.0f, 1080.0f };

GameWindows& GameWindows::GetInstance(void)
{
    static GameWindows s_Instance;

    return s_Instance;
}

// ---- Files -----------------------------------------------------------------------------------------------------------------------

void GameWindows::Load(TextLanguage Language)
{
    m_Font.m_Language = Language;

    const char* const Names[Pack_Count] = { RenderProcessDefault::kShaderPackName, GetFontPackName(Language), kTalkPackName,
                                            RadioTexts::kPackName, WindowRadioWidget::kPackName };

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

    if (!HasAll || !m_Renderer.Initialize(tp::gx::GxRenderSystem::GetInstance().GetDevice(), *m_Packs[Pack_Shaders]))
    {
        capgras::Log("the windows over a map cannot be drawn: a file is missing");
        m_bHasFailed = true;

        return;
    }

    m_Font.m_pFont = tp::tanda::FindFont(*m_Packs[Pack_Font]);
    m_Font.m_pTextures = &*m_Packs[Pack_Font];
    m_Talkers.Load(*m_Packs[Pack_TalkTexts], kTalkersFileName, m_Font.m_Language);
    RadioWindow::GetInstance().SetFiles(*m_Packs[Pack_RadioPicture], *m_Packs[Pack_RadioTexts], m_Font, m_Talkers);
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
    }
}

void GameWindows::Finalize(void)
{
    if (m_bIsReady)
    {
        RadioWindow::GetInstance().Finalize();
        m_Renderer.Finalize();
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
    RadioWindow::GetInstance().Update(DeltaSeconds);
}

void GameWindows::CloseAll(void)
{
    RadioWindow::GetInstance().CloseAll();
}

void GameWindows::Record(tp::rhi::CommandList& Commands, const tp::gx::PictureTarget& Picture, uint64_t Frame)
{
    const tp::tanda::CompositionNode* const pRadio = m_bIsReady ? RadioWindow::GetInstance().GetRoot() : nullptr;

    if (pRadio == nullptr)
    {
        return;
    }

    Commands.BeginEvent(L"GameWindows");
    m_Renderer.BeginFrame(Frame);
    m_Renderer.Add(*pRadio);
    m_Renderer.RecordUploads(Commands);
    Picture.Begin(Commands);
    m_Renderer.Record(Commands, kCanvas);
    Commands.EndRenderPass();
    Commands.EndEvent();
}
