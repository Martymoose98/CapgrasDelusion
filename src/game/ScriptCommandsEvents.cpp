#include "game/ScriptCommands.h"

#include <cctype>
#include <string>

#include "capgras/Log.h"
#include "game/CCaptionText.h"
#include "game/CEventMan.h"
#include "game/CMovieMan.h"
#include "game/LoadingScreen.h"
#include "game/PlayableManager.h"
#include "game/ScreenFade.h"
#include "game/ScriptCallbacks.h"
#include "game/ScriptEventItem.h"
#include "game/ScriptSounds.h"
#include "game/SkipMan.h"

/** @brief Commands about the scenes of the story, which CEventMan plays, and their sounds. */

// ---- the scene --------------------------------------------------------------------------------------------------------------------------

/** @brief 0x1406EDF00 with 0x140419D90 (read). Retail loads on a thread of its own. */
static void LoadEventScene(ScriptCall& Call)
{
    CEventMan::GetInstance().Load(Call.GetText(0));
}

/** @brief 0x14070C260 (read). */
static bool WaitLoadEvent(ScriptCall&)
{
    return CEventMan::GetInstance().IsLoading();
}

/** @brief The same, with the loading screen for as long as it takes if the script wants it. 0x14070C170 (read). */
static bool WaitLoadEventWithScreen(ScriptCall& Call)
{
    LoadingScreen& Screen = LoadingScreen::GetInstance();
    const bool IsLoading = CEventMan::GetInstance().IsLoading();

    if (Call.GetInt(0) != 0 && IsLoading != Screen.IsVisible())
    {
        IsLoading ? Screen.Show() : Screen.Hide();
    }

    return IsLoading;
}

/** @brief 0x1406F9310 (read). A scene without a sound of its own has the number -1 for a name. */
static void SetEventMaName(ScriptCall& Call)
{
    CEventMan::GetInstance().SetSoundName(Call.GetText(0));
}

static void StartScene(ScriptCall& Call, const CEventMan::StartValues& Values)
{
    static constexpr size_t kKeepsBullets = 4;

    if (Call.GetInt(kKeepsBullets) == 0)
    {
        capgras::NotBuilt(0x14014CB10, "a scene that stops everybody in the map");
    }

    if (!ScriptEventItem::GetInstance().Begin(Call.GetInt(0), Call.GetText(1), Values))
    {
        capgras::Log("a script starts a scene while another one runs");
    }
}

/**
 * @brief The cut where it begins, the function of the script that goes on when it is over, the seconds of the camera's way into the scene
 * and out of it, and whether those in the map go on. 0x140707DC0 (read).
 */
static void StartEventScene(ScriptCall& Call)
{
    StartScene(Call, { Call.GetFloat(2), Call.GetFloat(3), true, true });
}

/** @brief What covers the picture at the end stays. 0x140707BB0 (read). */
static void StartEventScene2(ScriptCall& Call)
{
    StartScene(Call, { Call.GetFloat(2), Call.GetFloat(3), false, true });
}

/** @brief Both can be chosen: whether the picture comes back, and whether the light of the map does. 0x140707C90 (read). */
static void StartEventScene3(ScriptCall& Call)
{
    static constexpr size_t kShowsPicture = 5;
    static constexpr size_t kRestoresArea = 6;

    StartScene(Call, { Call.GetFloat(2), Call.GetFloat(3), Call.GetInt(kShowsPicture) != 0, Call.GetInt(kRestoresArea) != 0 });
}

/** @brief 0x1406ED240 (read): a flag that ScriptEventItem sets from the beginning of a scene to the call of the function. */
static void IsInEventScene(ScriptCall& Call)
{
    Call.Answer(ScriptEventItem::GetInstance().IsWaiting() ? 1 : 0);
}

/** @brief 0x1406F6C20 (read). */
static void SetAutoEventSkip(ScriptCall& Call)
{
    SkipMan::GetInstance().SetAllowed(Call.GetInt(0) != 0);
}

/** @brief A function of the script that does what is left when the player skips. 0x14070A110 (read). */
static void StartPollingSkip(ScriptCall& Call)
{
    SkipMan::GetInstance().BeginForScript(ScriptCallbacks::MakeRequest(Call.GetText(0)));
}

/** @brief 0x1406E8B50 (read), but for the detail of the picture, which the flight of a camera has raised. */
static void EndPollingSkip(ScriptCall&) { SkipMan::GetInstance().EndForScript(); }

/** @brief 0x1406F89F0 (read). */
static void SetDisableAutoEventSkipText(ScriptCall& Call)
{
    SkipMan::GetInstance().SetRefusalText(Call.GetInt(0));
}

/** @brief 0x1406F9350 (read). */
static void SetEventSkipEnable(ScriptCall& Call)
{
    Call.GetInt(0) != 0 ? SkipMan::GetInstance().Begin() : SkipMan::GetInstance().Reset();
}

/** @brief The player's weapon is in the hand of whoever plays them, or on their back. 0x1407067C0 (read). */
static void SetWeaponPositionInEvent(ScriptCall& Call)
{
    snow::PlayableManager::GetInstance().SetWeaponInHandInScenes(Call.GetInt(0) != 0);
}

/**
 * @brief The picture comes out of the colour that a scene has laid over it, or goes under it: _FadeIn and _FadeOut with the scenes' own cover.
 * Nothing reads the third number. 0x1406E90A0 and 0x1406E9220 (read).
 */
template <void (ScreenFade::*Function)(ScreenFade::Colour, float) noexcept>
static void FadeEvent(ScriptCall& Call)
{
    const auto Colour = static_cast<ScreenFade::Colour>(Call.GetInt(1));
    const bool IsKnown =
        Colour == ScreenFade::Colour::Black || Colour == ScreenFade::Colour::White || Colour == ScreenFade::Colour::OtherWhite;

    if (IsKnown)
    {
        (ScreenFade::GetSceneInstance().*Function)(Colour, Call.GetFloat(0));
    }
}

/** @brief 0x1406E9330 (read). */
static bool WaitForEventFade(ScriptCall&)
{
    return !ScreenFade::GetSceneInstance().IsDone();
}

// ---- a film -----------------------------------------------------------------------------------------------------------------------------

/**
 * @brief One of the game's films by its name, to its end or until the player has seen enough. 0x1406EEEF0 (read). Its second argument says
 * something of the next loading screen (inferred), which is not built.
 */
static bool PlayMovie(ScriptCall& Call)
{
    static constexpr int32_t kLoads = 0x5541; // the numbers of retail's steps
    static constexpr int32_t kPlays = 0x5562;
    static constexpr int32_t kGoes = 0x556F;

    CMovieMan& Movies = CMovieMan::GetInstance();

    if (Call.m_State.m_Step == ScriptState::kStart)
    {
        Movies.Load(Call.GetText(0));
        Call.m_State.m_Step = kLoads;
    }

    if (Call.m_State.m_Step == kLoads)
    {
        if (!Movies.IsReady())
        {
            return true;
        }

        Movies.Play();
        SkipMan::GetInstance().Reset();
        Call.m_State.m_Step = kPlays;
    }

    if (Call.m_State.m_Step == kPlays)
    {
        if (SkipMan::GetInstance().IsWanted())
        {
            Movies.Skip();
        }
        else if (Movies.IsAtEnd())
        {
            Movies.CoverPicture();
        }
        else
        {
            return true;
        }

        SkipMan::GetInstance().Reset();
        Call.m_State.m_Step = kGoes;

        return true; // the cover begins with the next frame
    }

    if (!Movies.IsCovered())
    {
        return true;
    }

    Movies.Stop();

    return false;
}

/** @brief Whether the last film was cut short. 0x1406EDA60 (read in part). */
static void IsMovieSkipped(ScriptCall& Call) { Call.Answer(CMovieMan::GetInstance().IsSkipped() ? 1 : 0); }

// ---- its sound --------------------------------------------------------------------------------------------------------------------------

/**
 * @brief Retail gets the sound into memory with these, 0x1406F1350 and 0x1406E5C00 (read); ours plays it from the file. The two about the
 * depth of field do nothing in retail either: 0x1406F2090 (read) looks at a value and forgets it.
 */
static void DoNothing(ScriptCall&) {}

/** @brief 0x14070C520 (read). */
static bool IsNotReady(ScriptCall&)
{
    return false;
}

/** @brief Name, one of eight slots, volume and seconds. 0x1406EEE40 (read). */
static void PlayMa(ScriptCall& Call)
{
    if (CEventMan::GetInstance().IsOff())
    {
        return;
    }

    std::string Name = Call.GetText(0);

    for (char& Letter : Name)
    {
        Letter = static_cast<char>(tolower(static_cast<unsigned char>(Letter)));
    }

    const auto Slot = static_cast<size_t>(static_cast<uint32_t>(Call.GetInt(1)));
    ScriptSounds::GetInstance().PlayScene(Name.c_str(), Slot, Call.GetFloat(2), Call.GetFloat(3));
}

/** @brief Pages of a story over the picture: they can be skipped like a scene, and the board has no belts. 0x140701C60 (read). */
static void SetNovelMode(ScriptCall& Call)
{
    ScriptCaptions& Captions = ScriptCaptions::GetInstance();
    EventCaptionBoardWidget& Board = Captions.GetBoard();

    if (Call.GetInt(0) != 0)
    {
        SkipMan::GetInstance().Begin();
        Board.SetBeltsShown(false);
        Board.Open(false);

        return;
    }

    SkipMan::GetInstance().Reset();
    Board.Close(false);
    Captions.ClosePicture();
    Board.SetBeltsShown(true);
}

/** @brief The note about skipping in black, for a white picture. 0x140701CE0 (read). */
static void SetSkipTextBlack(ScriptCall& Call) { ScriptCaptions::GetInstance().GetBoard().SetSkipTextBlack(Call.GetInt(0) != 0); }

static constexpr ScriptCommand kEventCommands[] = {
    { "_WaitLoadEvent2", &WaitLoadEventWithScreen },
    { "_SetSkipManSoundNovelMode", &SetNovelMode },
    { "_SetSkipTextColorBlack", &SetSkipTextBlack },
    { "_ClearMa", &DoNothing },
    { "_EndPollingEventSkip", &EndPollingSkip },
    { "_FadeInEvent", &FadeEvent<&ScreenFade::ShowPicture> },
    { "_FadeOutEvent", &FadeEvent<&ScreenFade::HidePicture> },
    { "_FadeWaitEvent", &WaitForEventFade },
    { "_PlayMovie", &PlayMovie },
    { "_IsSkipMovie", &IsMovieSkipped },
    { "_IsInEventScene", &IsInEventScene },
    { "_LoadEventScene", &LoadEventScene },
    { "_PlayMa", &PlayMa },
    { "_ReadyMa", &DoNothing },
    { "_ResetForceDofCoc", &DoNothing },
    { "_SetAutoEventSkip", &SetAutoEventSkip },
    { "_SetDisableAutoEventSkipText", &SetDisableAutoEventSkipText },
    { "_SetEventMaName", &SetEventMaName },
    { "_SetEventSkipEnable", &SetEventSkipEnable },
    { "_SetForceDofCoc", &DoNothing },
    { "_SetToneMapValue", &DoNothing }, // 0x140702710 (read) takes its four numbers and forgets them
    { "_SetWeaponPositionInEvent", &SetWeaponPositionInEvent },
    { "_StartEventScene", &StartEventScene },
    { "_StartEventScene2", &StartEventScene2 },
    { "_StartEventScene3", &StartEventScene3 },
    { "_StartPollingEventSkip", &StartPollingSkip },
    { "_WaitLoadEvent", &WaitLoadEvent },
    { "_WaitReadyMa", &IsNotReady },
};

std::span<const ScriptCommand> GetEventCommands(void) noexcept
{
    return kEventCommands;
}
