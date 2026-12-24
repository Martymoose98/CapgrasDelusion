#include "game/ActorKinds.h"

#include <algorithm>
#include <cctype>
#include <iterator>
#include <numbers>

// Out of the list that the program fills when it starts. Cats, dogs, pigs, lizards, mice and fowl have the same one, though not everybody
// has every motion.
static constexpr std::string_view kAnimalMotions[] = {
    "_01_stay^s_01",        "_01_stay^lo_01",       "_01_stay^e_01",        "_01_stay^s_02",         "_01_stay^lo_02",
    "_01_stay^e_02",        "_01_walk^lo_01",       "_01_walk^r^lo_01",     "_01_walk^l^lo_01",      "_01_dash^s_01",
    "_01_dash^lo_01",       "_01_dash^e_01",        "_01_dash^r^lo_01",     "_01_dash^l^lo_01",      "_01_circle^r_01",
    "_01_circle^l_01",      "_01_turn_01",          "_02_sit^s_01",         "_02_sit^lo_01",         "_02_sit^e_01",
    "_02_sleep^s_01",       "_02_sleep^lo_01",      "_02_sleep^e_01",       "_02_standup^s_01",      "_02_standup^lo_01",
    "_02_standup^e_01",     "_02_flap^lo_01",       "_02_flap^lo_01",       "_02_flap^lo_01",        "_02_flap^lo_01",
    "_01_walk^lo_02",       "_02_flap^lo_01",       "_02_sleep^s_01",       "_02_sleep^lo_01",       "_02_sleep^e_01",
    "_01_dash^lo_02",       "_01_stay^lo_03",       "_01_stayrot^l^lo_01",  "_at_attack_01",         "_at_attack_02",
    "_dm_damages^r_01",     "_dm_damages^l_01",     "_dm_damagel^f_01",     "_dm_damagel^f^lo_01",   "_dm_damagel^f^re_01",
    "_dm_damagel^f_02",     "_dm_damagel^f^lo_02",  "_dm_damagel^f^re_02",  "_dm_dashdamagel^f_01",  "_dm_dashdamagel^f_02",
    "_02_sleep^move_01",    "_02_yawn_01",          "_01_stay^lo_02",       "_01_dead^pose_01",
};

// Of sheep and goats.
static constexpr std::string_view kSheepMotions[] = {
    "_01_stay^lo_01",        "_01_stay^lo_02",        "_01_circle^l_01",       "_01_circle^r_01",       "_01_dash^lo_01",
    "_01_dash^e_01",         "_01_walk^lo_01",        "_01_turn_01",           "_01_stayrot^l^lo_01",   "_01_stay^l_01",
    "_01_stay^r_01",         "_at_attack_01",         "_at_attack_02",         "_dm_damages^l_01",      "_dm_damages^r_01",
    "_dm_damage_falldown_r", "_dm_damagel^r^f^lo_01", "_dm_damagel^r^f^re_01", "_dm_damage_falldown_l", "_dm_damagel^l^f^lo_01",
    "_dm_damagel^l^f^re_01", "_dm_dashdamage^l^f_01", "_dm_dashdamage^r^f_01", "_ad_dashdamage_01",     "_ad_neckdamage_01",
};

const ActorKind* FindActorKind(std::string_view Model) noexcept
{
    static constexpr RunnerSpeeds kLeaderSpeeds = { 1.18f, 4.45f, std::numbers::pi_v<float> / 3.0f, 0.17453293f };
    static constexpr RunnerSpeeds kSmallSpeeds = { 2.5f, 10.0f, std::numbers::pi_v<float> * 235.0f / 180.0f, 0.17453293f };
    static constexpr RunnerSpeeds kOtherSmallSpeeds = { 2.5f, 10.0f, std::numbers::pi_v<float>, 0.17453293f };
    static constexpr RunnerSpeeds kPriestSpeeds = { 2.5f, 5.0f, std::numbers::pi_v<float>, 0.17453293f };
    static constexpr RunnerSpeeds kEagleSpeeds = { 5.0f, 13.5f, std::numbers::pi_v<float> / 6.0f, std::numbers::pi_v<float> / 3.0f };
    static constexpr RunnerSpeeds kGiantSpeeds = { 0.49f, 0.49f, std::numbers::pi_v<float> / 6.0f, 0.17453293f };
    static constexpr RunnerSpeeds kHanselSpeeds = { 1.78f, 6.67f, std::numbers::pi_v<float> / 3.0f, 0.34906585f };
    static constexpr RunnerSpeeds kGretelSpeeds = { 1.78f, 6.67f, std::numbers::pi_v<float> * 2.0f / 3.0f, 0.34906585f };
    static constexpr ActorKind kKinds[] = {
        { "EAGLE010", ActorMan::ClassNumber::Eagle, kEagleSpeeds },
        { "CAT010", ActorMan::ClassNumber::Animal, {}, kAnimalMotions },
        { "DOG010", ActorMan::ClassNumber::Animal, {}, kAnimalMotions },
        { "PIG010", ActorMan::ClassNumber::Animal, {}, kAnimalMotions },
        { "LIZARD010", ActorMan::ClassNumber::Animal, {}, kAnimalMotions },
        { "MOUSE010", ActorMan::ClassNumber::Animal, {}, kAnimalMotions },
        { "SHEEP010", ActorMan::ClassNumber::AnimalHasTwoSequencer, {}, kSheepMotions },
        { "GAG010", ActorMan::ClassNumber::Animal, {}, kSheepMotions, "SHEEP010" }, // goats
        { "MML010", ActorMan::ClassNumber::MachomanLeader, kLeaderSpeeds },
        { "MML011", ActorMan::ClassNumber::MachomanLeader, kLeaderSpeeds },
        { "MML020", ActorMan::ClassNumber::MachomanLeader, kLeaderSpeeds },
        { "SMS010", ActorMan::ClassNumber::SmallmanSword, kSmallSpeeds },
        { "SMS020", ActorMan::ClassNumber::SmallmanSword, kSmallSpeeds },
        { "SMG010", ActorMan::ClassNumber::SmallmanGrapple, kSmallSpeeds },
        { "SMG020", ActorMan::ClassNumber::SmallmanGrapple, kSmallSpeeds },
        { "SMA010", ActorMan::ClassNumber::SmallmanArcher, kSmallSpeeds },
        { "SMA020", ActorMan::ClassNumber::SmallmanArcher, kSmallSpeeds },
        { "SMM010", ActorMan::ClassNumber::SmallmanMagic, kSmallSpeeds },
        { "SMM020", ActorMan::ClassNumber::SmallmanMagic, kSmallSpeeds },
        { "LMM010", ActorMan::ClassNumber::SmallmanSwordOther, kOtherSmallSpeeds },
        { "LMM011", ActorMan::ClassNumber::SmallmanSwordOther, kOtherSmallSpeeds },
        { "LMM012", ActorMan::ClassNumber::SmallmanSwordOther, kOtherSmallSpeeds },
        { "LMM013", ActorMan::ClassNumber::SmallmanSwordOther, kOtherSmallSpeeds },
        { "GMC010", ActorMan::ClassNumber::GiantCycrops, kGiantSpeeds },
        { "FMP010", ActorMan::ClassNumber::Priest, kPriestSpeeds },
        { "HANSEL010", ActorMan::ClassNumber::Hansel, kHanselSpeeds },
        { "GRETEL010", ActorMan::ClassNumber::HanselOther, kHanselSpeeds },
        { "GRETEL020", ActorMan::ClassNumber::Gretel, kGretelSpeeds },
        { "BOX820-MOUNTROBOT", ActorMan::ClassNumber::CrateOfRobots, {} },
        { "BOX820-CASTLEFIELD", ActorMan::ClassNumber::CrateOfCastle, {} },
        { "BOX821-SOUTHUNDERGROUND", ActorMan::ClassNumber::CrateTall, {} },
        { "BOX901-ALL", ActorMan::ClassNumber::CrateSmall, {} },
    };

    const auto IsSame = [Model](const ActorKind& Known)
    {
        return std::equal(Model.begin(), Model.end(), Known.m_Model.begin(), Known.m_Model.end(),
                          [](unsigned char First, unsigned char Second) { return toupper(First) == toupper(Second); });
    };
    const auto Found = std::find_if(std::begin(kKinds), std::end(kKinds), IsSame);

    return Found != std::end(kKinds) ? &*Found : nullptr;
}
