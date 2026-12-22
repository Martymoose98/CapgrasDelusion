#pragma once

#include "wwise/AkTransform.h"

/**
 * @brief The ears: the place that all sounds in space are heard from. After Wwise's class of that name (144 bytes, 0x14097EC50, read); its
 * directions are at +0x3C, its place at +0x78.
 */
class CAkListener
{
public:
    CAkListener(void) = default;
    explicit CAkListener(const AkTransform& Transform) noexcept : m_Transform(Transform) {}

    const AkTransform& GetTransform(void) const noexcept { return m_Transform; }

    /** @brief How far to the right, up and to the front something is. */
    AkVector GetPlace(const AkVector& Position) const noexcept { return m_Transform.ToLocal(Position); }

    /** @brief The distance and the two angles of a place as GetPlace gives it, in degrees: 0x14097F100 and 0x140980E00 (read). */
    static float GetDistance(const AkVector& Place) noexcept { return std::sqrt(AkDot(Place, Place)); }

    /** @brief -180 to 180, to the right as a positive number. Up to 0.3 degrees off, like retail's. */
    static float GetAzimuth(const AkVector& Place) noexcept;

    /** @brief -90 to 90, up to 2 degrees off, like retail's: 1.9 where it should be 0. */
    static float GetElevation(const AkVector& Place) noexcept;

private:
    AkTransform m_Transform;
};
