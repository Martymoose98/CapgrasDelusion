#include "game/LevelWorkID.h"

#include <cstring>
#include <iterator>

namespace xp
{

static constexpr const char* kNames[] = {
    "BG_Base",  "BG_Base1",  "BG_Base_Near", "BG_Base_Far", "Efect", "Efect1", "Efect2",    "Efect3", "Efect4", "Efect5",
    "Gimmick",  "Sound",     "Lighting",     "Lighting1",   "Lighting2", "Camera", "Event", "Enemy",  "EnemyHard", "Item",
    "Demo0",    "Demo1",     "Demo2",        "Demo3",       "Debug", "MayaImport", "ObjDisable", "Sound2",
};

static_assert(std::size(kNames) == static_cast<size_t>(LevelWorkID::Max));

const char* GetName(LevelWorkID Work) noexcept
{
    const size_t Index = static_cast<size_t>(Work);

    return Index < std::size(kNames) ? kNames[Index] : nullptr;
}

LevelWorkID FindLevelWorkID(const char* Name) noexcept
{
    for (size_t Index = 0; Index < std::size(kNames); ++Index)
    {
        if (strcmp(kNames[Index], Name) == 0)
        {
            return static_cast<LevelWorkID>(Index);
        }
    }

    return LevelWorkID::Max;
}

} // namespace xp
