#include "game/AttackKey.h"

#include <cstdio>
#include <iterator>

#include "game/ActorActionBody.h"

namespace snow
{

using Flags = command::RaiseFlag;

template <typename Part, size_t kCount>
static const char* GetWord(const char* const (&Words)[kCount], Part Value) noexcept
{
    const auto Index = static_cast<size_t>(Value);

    return Index < kCount ? Words[Index] : "";
}

bool AttackKey::IsValid(void) const noexcept
{
    return m_Place != Place::None && m_Situation != Situation::None && m_Press != Press::None && m_Kind != Kind::None;
}

std::string AttackKey::GetName(void) const
{
    static constexpr const char* kPlaces[] = { "g", "a" };
    static constexpr const char* kSituations[] = { "def", "dsh", "ddg", "jup", "jdg", "jgd", "wea", "trg" };
    static constexpr const char* kPresses[] = { "trg", "hld", "crg", "spd" };
    static constexpr const char* kKinds[] = { "spd",     "hvy",   "bbullet", "blance", "bhand", "bzslash",
                                              "bglance", "bwall", "bround",  "bdrain", "kspin", "kdash" };
    static constexpr const char* kWeapons[] = { "sws_", "swl_", "spr_" };

    if (!IsValid())
    {
        return {};
    }

    std::string Name = std::string(GetWord(kWeapons, m_Weapon)) + GetWord(kKinds, m_Kind) + "_" + GetWord(kPresses, m_Press);
    char Number[16];

    if (m_Variant >= 0)
    {
        snprintf(Number, sizeof(Number), "%02d", m_Variant);
        Name += Number;
    }

    Name += std::string("_") + GetWord(kSituations, m_Situation);

    if (m_Situation == Situation::Dodge)
    {
        Name += m_DodgeSide == kDodgeForward ? "f" : "b";
    }

    Name += std::string("_") + GetWord(kPlaces, m_Place);

    if (m_Step > 0)
    {
        snprintf(Number, sizeof(Number), "_c%02d", m_Step);
        Name += Number;
    }

    return Name;
}

bool AttackKey::IsKnownTo(const ActorActionBody& Actor) const
{
    return IsValid() && Actor.HasAction((GetName() + "_begin").c_str());
}

bool AttackKey::Resolve(const ActorActionBody& Actor)
{
    const AttackKey& Last = Actor.GetController().m_LastAttack;
    const Flags* const pLinks = Actor.GetFlag(Flags::Flag_AttacksLink);
    const bool LinksAnywhere = pLinks != nullptr && pLinks->m_Value != 0;

    // One step further with the same button and weapon. Another situation is left behind when the action says so.
    if (Last.IsValid() && !Actor.IsComboForbidden() && Last.m_Weapon == m_Weapon && Last.m_Kind == m_Kind && Last.m_Press == m_Press)
    {
        const bool IsSamePlace = Last.m_Place == m_Place;
        const Situation Asked = m_Situation;
        bool IsFound = false;
        m_Step = Last.m_Step + 1;

        if (Last.m_Situation != m_Situation)
        {
            IsFound = pLinks != nullptr && Asked == Situation::Usual && (LinksAnywhere || IsSamePlace) && IsKnownTo(Actor);
        }
        else
        {
            const bool LinksPlaces = Actor.HasFlag(Flags::Flag_PlacesLink);
            IsFound = (LinksPlaces || IsSamePlace) && IsKnownTo(Actor);

            if (!IsFound && pLinks != nullptr && Asked != Situation::Usual && (LinksAnywhere || LinksPlaces || IsSamePlace))
            {
                m_Situation = Situation::Usual;
                IsFound = IsKnownTo(Actor);
                m_Situation = IsFound ? Situation::Usual : Asked;
            }
        }

        m_Step = IsFound ? m_Step : 1;
    }

    // What the actor does not know becomes simpler until it does.
    while (!IsKnownTo(Actor))
    {
        if (m_Variant >= 0)
        {
            m_Variant = kNoVariant;
        }
        else if (m_Situation == Situation::Dodge)
        {
            m_Situation = Situation::Dash;
        }
        else if (m_Situation != Situation::Usual && IsValid())
        {
            m_Situation = Situation::Usual;
            m_Step = 1;
        }
        else
        {
            *this = {};
            return false;
        }
    }

    return true;
}

} // namespace snow
