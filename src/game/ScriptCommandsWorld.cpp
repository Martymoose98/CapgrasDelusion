#include "game/ScriptCommands.h"

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <numbers>

#include "capgras/Log.h"
#include "game/BgManager.h"
#include "game/CLightMan.h"
#include "game/CScriptMan.h"
#include "game/PlayableManager.h"
#include "game/ScreenFade.h"
#include "game/SnowEffectMan.h"
#include "game/WindAreaSettingMan.h"

/** @brief Commands about the level, those who are in it, and the picture of it. */

using tp::K_MATH::CMatrix;
using tp::K_MATH::CVector;

static constexpr float kRadiansPerDegree = std::numbers::pi_v<float> / 180.0f;
static constexpr int kForwardColumn = 2;

// ---- the level --------------------------------------------------------------------------------------------------------------------------

/** @brief Parts of the level's meshes, with their collision, by their group's name. 0x14070BB00, 0x14070B9A0, 0x14015A0E0 (read). */
template <bool Shows>
static void ShowParts(ScriptCall& Call)
{
    static constexpr char kGroupName[] = "PARTS_GROUP"; // the number stands behind it
    static constexpr size_t kGroupNameLength = sizeof(kGroupName) - 1;
    static constexpr int32_t kGroupLimit = 1000;
    const char* const pName = Call.GetText(0);

    if (strncmp(pName, kGroupName, kGroupNameLength) == 0)
    {
        BgManager::GetInstance().SetPartGroupShown(static_cast<uint32_t>(atoi(pName + kGroupNameLength) % kGroupLimit), Shows);
    }
}

/** @brief A group of the level's lamps. 0x1406E3A60 and 0x1406E86B0 (read). */
template <bool IsOn>
static void SwitchLights(ScriptCall& Call)
{
    const int32_t Group = Call.GetInt(0);

    if (Group >= 0 && static_cast<size_t>(Group) < CLightMan::kGroupCount)
    {
        CLightMan::GetInstance().SetGroupOn(static_cast<uint8_t>(Group), IsOn);
    }
}

/** @brief A group of the level's effects. 0x140706EF0 and 0x140707140 (read). */
template <bool IsOn>
static void SwitchEffects(ScriptCall& Call)
{
    const uint32_t Group = static_cast<uint32_t>(Call.GetInt(0)); // a negative one is too large, as in retail
    SnowEffectMan& Effects = SnowEffectMan::GetInstance();

    if constexpr (IsOn)
    {
        Effects.StartGroup(Group);
    }
    else
    {
        Effects.StopGroup(Group);
    }
}

/** @brief 0x1406F4B20 (read): the wind of another area, within some seconds. */
static void SetWindArea(ScriptCall& Call)
{
    snow::WindAreaSettingMan::GetInstance().ChangeTo(static_cast<uint32_t>(Call.GetInt(0)), Call.GetFloat(1));
}

// ---- the player -------------------------------------------------------------------------------------------------------------------------

/** @brief One of the three numbers of the player's place; 0 without a player. 0x1406EBBA0 (read) and the two like it. */
template <float tp::K_MATH::CVector::*Axis>
static void GetPlayerPosition(ScriptCall& Call)
{
    const snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer();

    Call.Answer(pPlayer != nullptr ? pPlayer->GetPosition().*Axis : 0.0f);
}

/** @brief Which way the player looks: degrees to the left, 0 without one. 0x1406EBCF0 (read). */
static void GetPlayerRotationY(ScriptCall& Call)
{
    const snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer();

    if (pPlayer == nullptr)
    {
        Call.Answer(0.0f);
        return;
    }

    const CVector Forwards = pPlayer->GetMatrix().GetColumn(kForwardColumn);

    Call.Answer(atan2f(Forwards.m_X, Forwards.m_Z) / kRadiansPerDegree);
}

/** @brief The player at another place, on the floor there. 0x140700000 (read). */
static void SetPlayerPosition(ScriptCall& Call)
{
    if (snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer())
    {
        CMatrix Place = tp::K_MATH::MakeRotationY(Call.GetFloat(3) * kRadiansPerDegree);
        Place.SetColumn(tp::K_MATH::kTranslationColumn, { Call.GetFloat(0), Call.GetFloat(1), Call.GetFloat(2) });
        pPlayer->PlaceAt(Place, true);
    }
}

/** @brief The player at a point of the map's table, as high as that is. 0x140700270 (read). */
static void SetPlayerPositionToPoint(ScriptCall& Call)
{
    snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer();
    CMatrix Place;

    if (pPlayer != nullptr && CScriptMan::GetInstance().FindPoint(Call.GetInt(0), Place))
    {
        pPlayer->PlaceAt(Place, false);
    }
}

/** @brief Whether somebody is in a place that the scripts watch. 0x1406ED2F0 (read). -1 is the player. */
static void IsActorInArea(ScriptCall& Call)
{
    static constexpr int32_t kPlayer = -1; // 0x140419730
    const snow::ActorPlayable* const pPlayer = snow::PlayableManager::GetInstance().GetPlayer();

    if (Call.GetInt(0) != kPlayer)
    {
        capgras::NotBuilt(0x14014B700, "actors by the numbers that the scripts give them");
        Call.Answer(0);
        return;
    }

    const bool IsThere = pPlayer != nullptr && ScriptCallbacks::GetInstance().IsInArea(Call.GetInt(1), pPlayer->GetPosition(),
                                                                                       pPlayer->GetPosition());

    Call.Answer(IsThere ? 1 : 0);
}

// ---- the picture ---------------------------------------------------------------------------------------------------------------------

/** @brief The picture comes out of a colour, or goes into it. 0x1406E8F40 and 0x1406E9160 (read), which know three of them. */
template <void (ScreenFade::*Change)(ScreenFade::Colour, float) noexcept>
static void Fade(ScriptCall& Call)
{
    const auto Colour = static_cast<ScreenFade::Colour>(Call.GetInt(1));
    const int32_t Place = Call.GetInt(2);
    ScreenFade::GetInstance().SetPriority(Place == 1   ? ScreenFade::kBelowWindows
                                          : Place == 3 ? ScreenFade::kBetween
                                                       : ScreenFade::kAboveAll);

    switch (Colour)
    {
    case ScreenFade::Colour::Black:
    case ScreenFade::Colour::White:
    case ScreenFade::Colour::OtherWhite:
        (ScreenFade::GetInstance().*Change)(Colour, Call.GetFloat(0));
        break;

    default:
        break;
    }
}

/** @brief The picture comes out of whatever colour covers it. 0x1406E9000 (read). */
static void FadeInAuto(ScriptCall& Call)
{
    ScreenFade& Cover = ScreenFade::GetInstance();

    if (Cover.GetCover() != 0.0f && Cover.HasSettled())
    {
        Cover.ShowPicture(Cover.GetColour(), Call.GetFloat(0));
    }
}

/**
 * @brief Waits until the data for the light between the surfaces is where it belongs. 0x14070C0B0 (read). tp::gi::GiManager takes it in at
 * once here, so there is nothing to wait for.
 */
static bool WaitForSurfaceLight(ScriptCall&)
{
    return false;
}

/** @brief 0x1406E92E0 (read). Something can also cut it short (+0x142), which nothing that is built does. */
static bool WaitForFade(ScriptCall&)
{
    return !ScreenFade::GetInstance().IsDone();
}

static constexpr ScriptCommand kWorldCommands[] = {
    { "_ActivateLightWithGroup", &SwitchLights<true> },
    { "_DeactivateLightWithGroup", &SwitchLights<false> },
    { "_SetActiveArea", &SetWindArea },
    { "_SnowCreateEnvironmentEffect", &SwitchEffects<true> },
    { "_SnowRemoveEnvironmentEffect", &SwitchEffects<false> },
    { "_TerrainPartsInvisible", &ShowParts<false> },
    { "_TerrainPartsVisible", &ShowParts<true> },
    { "_FadeIn", &Fade<&ScreenFade::ShowPicture> },
    { "_FadeInAuto", &FadeInAuto },
    { "_FadeOut", &Fade<&ScreenFade::HidePicture> },
    { "_FadeWait", &WaitForFade },
    { "_WaitGITrans", &WaitForSurfaceLight },

    { "_GetPlayerRotationY", &GetPlayerRotationY },
    { "_IsInScriptAreaUniqueActor", &IsActorInArea },
    { "_SetPlayerPosition", &SetPlayerPosition },
    { "_SetPlayerPositionToPoint", &SetPlayerPositionToPoint },
    { "_GetPlayerPosX", &GetPlayerPosition<&tp::K_MATH::CVector::m_X> },
    { "_GetPlayerPosY", &GetPlayerPosition<&tp::K_MATH::CVector::m_Y> },
    { "_GetPlayerPosZ", &GetPlayerPosition<&tp::K_MATH::CVector::m_Z> },
};

std::span<const ScriptCommand> GetWorldCommands(void) noexcept
{
    return kWorldCommands;
}
