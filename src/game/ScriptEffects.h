#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "libtp/effect_lib/CParticleStatus.h"
#include "libtp/math/KMath.h"

/**
 * @brief The effects that a script starts: 256 places for single ones, which it can change and look for, and eight groups. In retail a part
 * of CScriptMan, a ScriptEffectItem (from RTTI) for each; the name is ours.
 */
class ScriptEffects
{
public:
    static constexpr int32_t kSingleCount = 256;
    static constexpr int32_t kGroupCount = 8;

    static ScriptEffects& GetInstance(void);

    /** @brief In a place of its own; the one that was there fades. 0x140428D00 (read). @param Number of the effect */
    void Start(int32_t Place, int32_t Number, const tp::K_MATH::CMatrix& Where);

    /** @brief As one of a group. 0x140428190 (read). */
    void StartInGroup(int32_t Group, int32_t Number, const tp::K_MATH::CMatrix& Where);

    /** @brief The same, but it goes with the camera, for what falls all round. 0x140428380 (read). */
    void StartAtCamera(int32_t Group, int32_t Number);

    /** @brief Those are where the picture is seen from. 0x140428DD0 (read); once the camera of this frame is known. */
    void FollowCamera(void) const noexcept;

    /** @brief They bear nothing more, and what is there fades. 0x14041E900 and 0x14041E810 (read). */
    void Stop(int32_t Place) noexcept;
    void StopGroup(int32_t Group) noexcept;

    /** @brief 0x14041EC70 (read). */
    void SetScale(int32_t Place, float Scale) noexcept;

    /** @brief Where it is; false if it is over. 0x14041E500 (read). */
    bool GetPlace(int32_t Place, tp::K_MATH::CMatrix& Where) const noexcept;

    /** @brief At the end of the map, whose effects all go. */
    void Clear(void) noexcept;

    /** @brief One effect, a little faster or slower than another. 0x1404268F0 (read). */
    static tp::effect_lib::CEffectHandle Make(int32_t Number, const tp::K_MATH::CMatrix& Where);

private:
    /** @brief One of a group: a ScriptEffectItem, or a ScriptEffectItemAtCamera. */
    struct Item
    {
        tp::effect_lib::CEffectHandle m_Effect;
        bool m_bIsAtCamera = false;
    };

    std::array<tp::effect_lib::CEffectHandle, kSingleCount> m_Single; // +0x22AE78
    std::array<std::vector<Item>, kGroupCount> m_Groups;              // +0x1E79B8
};
