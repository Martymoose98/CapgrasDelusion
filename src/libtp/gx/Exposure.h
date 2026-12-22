#pragma once

namespace tp::gx
{

/**
 * @brief How bright a picture is taken, as an exposure value (EV at ISO 100): one more is half as much light on the picture. The functions'
 * names are retail's idea of them, not its words.
 */

/** @brief What light is multiplied by before it goes into a target: the brightest that is not cut off becomes 1. 0x1408933F0 (read). */
float GetExposureNormalizeFactor(float Ev) noexcept;

/** @brief The exposure for a picture of this mean luminance in cd/m2; never less than -1. 0x1408933C0 (read). */
float LuminanceToEv(float Luminance) noexcept;

/** @brief The other way round. 0x140893510 (read). */
float EvToLuminance(float Ev) noexcept;

} // namespace tp::gx
