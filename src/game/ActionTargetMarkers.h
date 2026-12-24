#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "game/ActionTargets.h"
#include "libtp/effect_lib/CParticleStatus.h"
#include "libtp/math/KMath.h"

/**
 * @brief What hangs over the places where the button does something, from a certain distance on, in another colour as long as it would do
 * it now: effects, two of them for each. In 0x14035D740, 0x14035E1E0, 0x14035E9C0 and 0x14035EFD0 (read); the name is ours, for it all belongs
 * to the object of the places in retail.
 */
class ActionTargetMarkers
{
public:
    /** @brief What _SetActionMarkerColorType chooses: how the colour within reach differs from the usual one. 0x1411A41A0 */
    enum class Colours : uint8_t
    {
        Usual = 0,
        Lighter = 1,
        Darker = 2,
        Count = 3,
    };

    static ActionTargetMarkers& GetInstance(void);

    void SetColours(Colours Which) noexcept { m_Colours = Which; }

    /** @brief Another limit for how large they get, and whether it counts. _SetActionMarkerMaxScale and _SetEnableScriptActionMarkerScale */
    void SetScriptLimit(float Value) noexcept { m_ScriptLimit = Value; }
    void UseScriptLimit(bool Value) noexcept { m_bHasScriptLimit = Value; }

    /** @brief One frame, after the places have moved. @param IsHeld a menu or a talk is there: then nothing is marked */
    void Update(float Seconds, bool IsHeld);

    /** @brief All go at once, at the end of a map. */
    void Clear(void) noexcept;

    /** @brief So large that it can be seen from far away as well. 0x140360A40 (read). */
    static float GetSize(float CameraDistance, float Limit = kUsualLimit) noexcept;
    static constexpr float kUsualLimit = 2.5f; // 0x140AD78B4

    /** @brief What the button does there, by a text of the common file; 0 for nothing. The table at 0x140B822D0. */
    static int32_t GetActionText(int32_t Symbol) noexcept;

private:
    static constexpr size_t kEffects = 2;

    /** @brief The markers of a symbol: usually, and as the camera sees them from above. A row at 0x140B81690. */
    struct Look;

    struct Marker
    {
        int32_t m_Id = ActionTarget::kNoId;
        CActor::Handle m_Actor;
        std::array<uint32_t, kEffects> m_Numbers = {};
        std::array<tp::effect_lib::CEffectHandle, kEffects> m_Effects = {};
        float m_Seconds = 0.0f; // since it came
    };

    static const Look* FindLook(const ActionTarget& Target);
    static tp::K_MATH::CVector FindPlace(const ActionTarget& Target, const tp::K_MATH::CVector& Player);

    /** @brief The one that belongs to a place, a new one if there is none. */
    Marker& FindMarker(const ActionTarget& Target);
    void Show(Marker& Which, const ActionTarget& Target, const Look& How, const tp::K_MATH::CVector& Player, bool IsUsable, float Seconds);

    /** @brief The thing itself glitters while its marker is not there yet. In 0x14035E8A0 (read). */
    void Glitter(Marker& Which, const ActionTarget& Target);
    static void Stop(Marker& Which, bool AtOnce) noexcept;

    /** @brief Another effect takes the place of the one that is there, unless it is the same. @return whether it is a new one */
    static bool Start(Marker& Which, size_t Index, uint32_t Number, const tp::K_MATH::CMatrix& Place);

    std::vector<Marker> m_Markers;
    Colours m_Colours = Colours::Usual;
    float m_ScriptLimit = kUsualLimit; // 0x1411A41A8
    bool m_bHasScriptLimit = false;    // 0x1411A41AC
};
