#pragma once

#include <cstddef>
#include <cstdint>

#include "game/HitStop.h"
#include "libtp/fnd/RelPtr.h"
#include "libtp/fnd/SharedHandle.h"
#include "libtp/res/ResourcePack.h"

namespace snow
{

/** @brief ui_crisis_param.bxon; the type's name and id are the file's. The fields are read in 0x1404447B0 and 0x140444F30. */
struct UICrisisParam
{
    static constexpr uint32_t kTypeId = 0xF978A53D;

    tp::fnd::RelPtr<char> m_Shake; // of the camera
    tp::fnd::RelPtr<char> m_Pad;
    float m_Unknown08;
    float m_BlurSeconds;
    float m_BlurStrength;
    float m_BlurDecay;
    float m_FirstColor; // what the picture's saturation is multiplied with, at first,
    float m_LaterColor; // and after some time
    float m_SecondsToLater;
    float m_Unknown24[7];
    HitStopSpec m_HitStop; // +0x40
};

static_assert(offsetof(UICrisisParam, m_HitStop) == 64);

/**
 * @brief The picture when the player has little life left: it starts, and loses some of its colours. In retail a part of the widget
 * BattleScCrisisWidget (RTTI), whose own picture round the edges is not built; nor is the pad that shakes.
 */
class CrisisPicture
{
public:
    static CrisisPicture& GetInstance(void);

    void LoadFiles(void);
    void Finalize(void) noexcept;

    /** @brief Whether little life shows at all. _SetCrisisVisible, 0x1406F8780 with 0x1404587B0 (read). +0x89. */
    void SetShown(bool Value) noexcept { m_bIsShown = Value; }

    /** @brief 0x1404447B0 (read). @param LifeShare of the player, 0 to 1 */
    void Update(float Seconds, float LifeShare);

private:
    const UICrisisParam* FindParam(void) const noexcept;

    tp::fnd::SharedHandle<tp::res::ResourcePack> m_Files;
    bool m_bIsShown = true;
    bool m_bIsOn = false;    // +0x81
    float m_Seconds = 0.0f; // +0x84
};

} // namespace snow
