#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "cgl/collision/CollisionManager.h"
#include "game/CollisionWorld.h"

/**
 * @brief Walls that nobody sees, which scripts put up and take away: boxes, capsules and spheres, in eight groups. In retail a part of
 * CScriptMan (+0x207DB8, its ScriptClusterItem from RTTI); the name is ours.
 */
class ScriptShapes
{
public:
    static constexpr int32_t kGroupCount = 8;

    static ScriptShapes& GetInstance(void);

    /** @brief 0x140427D20, 0x140427E40 and 0x140427F60 (read). */
    void Add(int32_t Group, CollisionGroup What, cgl::collision::ShapeSet Shape);

    /** @brief 0x14041C230 (read). */
    void RemoveGroup(int32_t Group) noexcept;

    /** @brief All of them. 0x14041C260 (read). */
    void Clear(void) noexcept;

private:
    using Id = cgl::collision::CollisionManager::Id;

    struct Item
    {
        Id m_Shapes;
        Id m_Placed;
    };

    std::array<std::vector<Item>, kGroupCount> m_Groups;
};
