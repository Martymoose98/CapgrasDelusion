#include "game/RootScriptManager.h"

#include <algorithm>
#include <iterator>
#include <string_view>

#include "capgras/Log.h"
#include "game/AssetManager.h"
#include "game/CScriptMan.h"
#include "game/GameProgress.h"
#include "game/LoadingScreen.h"
#include "game/RadioWindow.h"
#include "game/ScreenFade.h"
#include "game/ScriptCommands.h"
#include "libtp/res/Kpk.h"
#include "libtp/res/ResFile.h"

// ---- both -----------------------------------------------------------------------------------------------------------

void UpperScript::SetCall(const char* pScript, const char* pFunction)
{
    m_Name = pScript;
    m_Function = pFunction;
    m_bIsWanted = true;
    m_bIsRunning = false;
}

void UpperScript::Load(void)
{
    // They outlive the maps.
    m_Pack = AssetManager::GetInstance().Load(AssetManager::Owner::Always, ("snow/script/" + m_Name).c_str());
}

bool UpperScript::Open(void)
{
    m_Machine.Close();

    const auto* const pFile = m_Pack && m_Pack->IsReady()
                                  ? dynamic_cast<const tp::res::ResFile*>(m_Pack->Find(tp::fnd::HashTextPtr((m_Name + ".pak").c_str())))
                                  : nullptr;
    const tp::res::Kpk Parts(pFile != nullptr ? pFile->GetHeader() : std::span<const uint8_t>());
    const int32_t Script = Parts.Find((m_Name + ".lub").c_str());

    if (Script == tp::res::Kpk::kNotFound || !m_Machine.Open())
    {
        capgras::Log("there is no script called %s", m_Name.c_str());
        return false;
    }

    m_Machine.Register(GetFlowCommands());
    m_Machine.Register(GetProgressCommands());
    m_Machine.Register(GetSoundCommands());
    m_Machine.Register(GetTalkCommands());
    m_Machine.Register(GetWorldCommands());
    m_Machine.Register(GetUpperCommands());

    // Two numbers, which nothing that was read sets: with others than 0 `root` would start a trial version.
    ScriptValues Arguments;
    Arguments.Add(0);
    Arguments.Add(0);

    return m_Machine.RunChunk(Parts.GetBytes(Script), m_Name.c_str()) && m_Machine.Begin(m_Function.c_str(), &Arguments);
}

void UpperScript::Start(void) noexcept
{
    m_bIsWanted = false;
    m_bIsRunning = true;
}

void UpperScript::End(void) noexcept
{
    m_bIsRunning = false;
}

void UpperScript::Close(void) noexcept
{
    m_Machine.Close();
    m_Pack.Reset();
    m_bIsWanted = false;
    m_bIsRunning = false;
}

/** @brief Nothing is seen any more: what comes next is not ready. If the picture is covered already it keeps that colour. */
static void CoverPicture(void) noexcept
{
    ScreenFade& Fade = ScreenFade::GetInstance();
    const bool IsCovered = Fade.GetCover() != 0.0f && Fade.HasSettled();

    Fade.HidePicture(IsCovered ? Fade.GetColour() : ScreenFade::Colour::Black, 0.0f);
}

// ---- the way between the title and the game ------------------------------------------------------------------------

void RootScriptManager::Update(void)
{
    GameScriptManager& Game = CScriptMan::GetInstance().GetGame();

    if (m_Step == Step::Runs)
    {
        if (!m_Machine.Resume())
        {
            LoadingScreen::GetInstance().Hide();
            End();
            m_Step = Step::Ended;
            return;
        }

        if (Game.IsRunning())
        {
            Game.Update();
        }

        if (!Game.IsWanted())
        {
            return;
        }

        CoverPicture();
        LoadingScreen::GetInstance().Show();
        Game.Load();
        m_Step = Step::GameAwaited;
    }

    if (m_Step == Step::GameAwaited && !Game.IsLoading())
    {
        Game.Reset();

        // Retail does not look whether it is there; the title is where ours can go on without it.
        if (Game.Open())
        {
            Game.Start();
        }
        else
        {
            Game.Close();
            CScriptMan::GetInstance().SetNextPart(CScriptMan::NextPart::Title);
        }

        m_Step = Step::Runs;
    }
}

// ---- the way from map to map ---------------------------------------------------------------------------------------

void GameScriptManager::Reset(void) noexcept
{
    m_Step = Step::Runs;
}

/** @brief The two towns whose loading screen may begin the diary. In 0x140414AE0 (read). */
static bool IsForTown(std::string_view Phase)
{
    static constexpr std::string_view kTowns[] = { "CENTER_VILLAGE", "SEASIDE_TOWN" };

    return std::any_of(std::begin(kTowns), std::end(kTowns),
                       [Phase](std::string_view Town) { return Phase.find(Town) != std::string_view::npos; });
}

void GameScriptManager::Update(void)
{
    CScriptMan& Scripts = CScriptMan::GetInstance();

    if (m_Step == Step::Runs)
    {
        if (!m_Machine.Resume())
        {
            LoadingScreen::GetInstance().Hide();
            End();
            m_Step = Step::Ended;
            return;
        }

        if (!Scripts.IsPhaseWanted())
        {
            Scripts.UpdatePhase();
            return;
        }

        LoadingScreen::GetInstance().SetFirstPage(IsForTown(GameProgress::GetInstance().GetData().m_Phase));
        LoadingScreen::GetInstance().Show();
        m_Step = Step::RadioAwaited;
    }

    if (m_Step == Step::RadioAwaited && !RadioWindow::GetInstance().IsOpen())
    {
        Scripts.LoadPhase();
        m_Step = Step::PhaseAwaited;
    }

    if (m_Step == Step::PhaseAwaited && !Scripts.IsLoading())
    {
        if (!Scripts.OpenPhase())
        {
            GiveUp();
            return;
        }

        m_Step = Step::Runs;
    }
}

void GameScriptManager::GiveUp(void)
{
    CoverPicture();
    LoadingScreen::GetInstance().Hide();
    capgras::NotBuilt(0x1400CD4D0, "the message that a map is not there (number 2176)");
    CScriptMan::GetInstance().SetNextPart(CScriptMan::NextPart::Title);
    m_Step = Step::Runs; // for the script to see it; retail stands still at line 1047 until the script above ends it
}
