#include "game/ActionCamera.h"

#include "game/ActionCommands.h"
#include "game/CSnowCamera.h"

namespace snow
{

static LerpOption MakeOption(const command::CameraLayer::Way& Way) noexcept
{
    if (Way.m_bByRate == 1)
    {
        return LerpOption::ByRate(Way.m_Rate);
    }

    LerpOption Option = LerpOption::InTime(Way.m_Seconds, Way.m_Curve);
    Option.m_HandOver = Way.m_HandOver;

    return Option;
}

void ActionCamera::Apply(const command::CameraLayer& Command, ActionLayer Layer, const tp::K_MATH::CVector& Value, bool Adds,
                         bool EndsByHand)
{
    using Scope = command::CameraLayer::Scope;

    if (Command.m_Scope != Scope::Action && Command.m_Scope != Scope::State)
    {
        return;
    }

    Work& Which = (Command.m_Scope == Scope::Action ? m_OfAction : m_OfState)[static_cast<size_t>(Layer)];

    if (!Which.m_bHasWayBack || Command.m_bNewWayBack != 0)
    {
        Which.m_bHasWayBack = true;
        Which.m_WayBack = MakeOption(Command.m_Back);
    }

    Which.m_bIsToEnd = true;

    if (Command.m_bStarts != 0)
    {
        CSnowCamera::GetInstance().StartForAction(Layer, Value, Adds, EndsByHand, MakeOption(Command.m_In));
    }
    else
    {
        End(Which, Layer);
    }
}

void ActionCamera::End(Work& Which, ActionLayer Layer) noexcept
{
    if (Which.m_bIsToEnd)
    {
        Which.m_bIsToEnd = false;
        CSnowCamera::GetInstance().EndForAction(Layer, Which.m_WayBack);
    }
}

void ActionCamera::End(Works& All) noexcept
{
    for (size_t Index = 0; Index < All.size(); ++Index)
    {
        End(All[Index], static_cast<ActionLayer>(Index));
    }

    All.fill({});
}

} // namespace snow
