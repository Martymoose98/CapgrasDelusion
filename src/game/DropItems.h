#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "game/CActor.h"
#include "game/ScriptTable.h"
#include "libtp/effect_lib/CEffectMan.h"
#include "libtp/fnd/SharedHandle.h"
#include "libtp/math/KMath.h"
#include "libtp/res/ResourcePack.h"

/**
 * @brief What the dead leave: things on the ground, and animals whose body is what can be used. The object is at 0x1411FB3B0, without type
 * information; the name is ours, after its task's, "dropitem". Not built: weapons and words that are left, and that only so many may lie
 * there.
 */
class DropItems
{
public:
    static DropItems& GetInstance(void);

    /** @brief Asks for the table of what is left by whom, snow/script/__droptable__; it stays until Finalize. */
    void LoadFiles(void);

    /**
     * @brief Somebody leaves something, if the dice want it. 0x1401240D0 with 0x140372C40 (read).
     * @param Row of the table: the number in the enemy's own row
     * @param IsBody whether nothing falls to the ground, and their body has to be used
     * @return whether there is something now
     */
    bool Leave(const CActor& Who, int32_t Row, bool IsBody);

    /** @brief The player has pressed the button at a body: they bend down to it, if they can. 0x140373710 (read). */
    void Use(CActor& Body);

    /** @brief The player has what a body leaves, if there is room for it. 0x140373B10 (read). @return whether they have it */
    bool Take(const CActor::Handle& Body);

    /** @brief One frame: what lies at the feet of the player is theirs, and what nobody wants goes. 0x140373470 (read). */
    void Update(float Seconds);

    /** @brief Ours, for tests: where the next thing lies on the ground that the player could go to. */
    std::optional<tp::K_MATH::CVector> FindOnGround(const tp::K_MATH::CVector& From) const noexcept;

    /** @brief The map is over. 0x140373F70 (read). */
    void Clear(void) noexcept;
    void Finalize(void) noexcept;

    /**
     * @brief The number of an item by chance, or nothing. 0x14041AA30 (read), but for weapons that the player has already.
     * @param Rate the difficulty's: how much more often than the table says
     */
    static std::optional<int32_t> Draw(const ScriptTable& Table, int32_t Row, float Rate);

private:
    struct Thing
    {
        int32_t m_Item = 0;             // +0x04
        int32_t m_Count = 1;            // +0x08
        tp::effect_lib::CEffectHandle m_Glow; // +0x0C
        CActor::Handle m_Body;          // +0x20, if it is one
        tp::K_MATH::CMatrix m_Place;    // +0x30
        float m_Seconds = kForEver;     // +0x70, that are left
    };

    static constexpr float kForEver = -1.0f;

    bool GiveToPlayer(const Thing& What) const;
    static void StopGlow(const Thing& What) noexcept;

    tp::fnd::SharedHandle<tp::res::ResourcePack> m_Files;
    ScriptTable m_Table;
    std::vector<Thing> m_Things;
};
