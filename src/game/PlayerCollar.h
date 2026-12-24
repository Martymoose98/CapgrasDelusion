#pragma once

#include <array>
#include <cstdint>

#include "game/ActorMotion.h"
#include "game/LerpParameter.h"
#include "libtp/mot/Cjf.h"

namespace snow
{

/**
 * @brief The two sides of the first Nier's collar, which stand at his chin and give way to his head. No type information; +0x6E638 of the
 * player, made by 0x1406B0720, turned by 0x1406C1530 (read). The name is ours.
 */
class PlayerCollar
{
public:
    /** @brief How far one side turns, in radians: down, and open. For the left one both are the other way round. */
    struct Turn
    {
        float m_Down = 0.0f; // about its axis z
        float m_Open = 0.0f; // and then about x
    };

    /** @brief For a model that is set. Whoever has no such bones keeps their neck free. In 0x1406CCE20 (read). */
    void SetUp(const ActorMotion& Motion) noexcept;

    /** @brief After the head has been turned. */
    void Update(float Seconds, ActorMotion& Motion) noexcept;

    /**
     * @brief Where the right side goes.
     * @param Above how far its own direction is above that of the face; below 0 when the head looks down over it
     * @param Aside how far the head is turned to the other side
     */
    static Turn GetGoal(float Above, float Aside) noexcept;

private:
    struct Side
    {
        int32_t m_Bone = tp::mot::Cjf::kNoBone;
        float m_Sign = 1.0f;
        lerp_parameter_rad m_Down{ 0.0f, 0.2f, 0.001f, 0.001f };
        lerp_parameter_rad m_Open{ 0.0f, 0.2f, 0.001f, 0.001f };
    };

    int32_t m_Head = tp::mot::Cjf::kNoBone; // +0x04
    std::array<Side, 2> m_Sides;            // +0x08: the left one, then the right one
};

} // namespace snow
