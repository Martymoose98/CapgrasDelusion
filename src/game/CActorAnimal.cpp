#include "game/CActorAnimal.h"

#include <iterator>

static constexpr int32_t kAnimalChannels = 8;

// 0xA00 bytes, of which the first 0x600 are for functions that go with a motion.
static constexpr size_t kAnimalStackSize = 640;
static constexpr int32_t kAnimalStackStart = 384;

CActorAnimal::CActorAnimal(void) : CActorHasScript(kAnimalChannels, kAnimalStackSize, kAnimalStackStart) {}

std::string_view CActorAnimal::GetMotionName(int32_t Number) const noexcept
{
    // Out of the list that the program fills when it starts (0x140005AA0, measured). Cats, dogs, pigs, lizards, mice and fowl have the
    // same one, though not everybody has every motion.
    static constexpr std::string_view kNames[] = {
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

    return Number >= 0 && static_cast<size_t>(Number) < std::size(kNames) ? kNames[Number] : std::string_view();
}
